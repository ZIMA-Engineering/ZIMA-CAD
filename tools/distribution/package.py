"""Build and validate native platform candidates from committed Git data.

Run from a Visual Studio developer shell. Python is a build tool only.
This tool never publishes, signs, updates an installation, or deletes versions.
"""
import argparse
from contextlib import contextmanager
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile
import uuid

ROOT = Path(__file__).resolve().parents[2]
MAX_MEMBER = 180  # Includes the ZIMA-CAD/ top-level directory; leaves 79 for destination.
MAX_FILES = 50000
MAX_BYTES = 8 * 1024**3


def guide_pages(repo, commit, names):
    """Read generated pages omitted by git archive from the same immutable tree."""
    if not names:
        return
    if not re.fullmatch('[a-f0-9]{40}', commit) or any(
            not re.fullmatch(r'0300-documentation/[A-Za-z0-9_./-]+/index_[a-z]{2}\.html', n)
            or '..' in Path(n).parts for n in names):
        raise ValueError('Invalid committed guide request')
    with subprocess.Popen(['git', '-C', str(repo), 'cat-file', '--batch'],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as batch:
        for name in names:
            batch.stdin.write(f'{commit}:www/{name}\n'.encode('ascii'))
            batch.stdin.flush()
            header = batch.stdout.readline().split()
            if len(header) != 3 or header[1] != b'blob':
                raise ValueError('Missing committed guide: ' + name)
            data = batch.stdout.read(int(header[2]))
            if batch.stdout.read(1) != b'\n':
                raise ValueError('Truncated committed guide: ' + name)
            yield name, data
        batch.stdin.close()
        if batch.wait():
            raise ValueError('Reading committed guides failed')


def copy_public_site(source, runtime, *, repo=None, commit=None):
    """Ship local guides and examples. Stream the public video catalogue on demand."""
    web = source / 'www'
    manifest = json.loads((web / '_source/outputs.json').read_text(encoding='utf-8'))
    recordings = {name for name in manifest if re.fullmatch(r'0250-videos/media/[a-zA-Z0-9._-]+\.mp4', name)}
    pages = []
    for relative, expected in manifest.items():
        path = Path(relative)
        if path.is_absolute() or '..' in path.parts or path.parts[0] in ('config', '_source'):
            raise ValueError('Invalid public website manifest path')
        original = web / path
        if relative in recordings:
            # Presentation recordings are streamed on demand.
            # The poster, pages, all CAD resources and source files stay local.
            if original.exists() and sha(original) != expected:
                raise ValueError('Stale video recording: ' + relative)
            continue
        if not original.exists() and relative.startswith('0300-documentation/images/'):
            original = source / 'doc/guides/images' / Path(*path.parts[2:])
        if (repo is not None and relative.startswith('0300-documentation/')
                and relative.endswith('.html') and not original.exists()):
            pages.append(relative)
            continue
        if hashlib.sha256(original.read_bytes()).hexdigest() != expected:
            raise ValueError('Stale generated website output: ' + relative)
        target = runtime / 'www' / path
        target.parent.mkdir(parents=True, exist_ok=True)
        if re.fullmatch(r'0250-videos/0000-index/index_[a-z]{2}\.html', relative):
            page = original.read_bytes()
            for recording in sorted(recordings):
                link = b'src="../media/' + Path(recording).name.encode('ascii') + b'"'
                if link not in page:
                    raise ValueError('Missing video link: ' + recording)
                page = page.replace(link, b'src="https://zima-cad.org/' + recording.encode('ascii') + b'"')
            target.write_bytes(page)
        else:
            shutil.copy2(original, target)
    for relative, data in guide_pages(repo, commit, pages):
        if hashlib.sha256(data).hexdigest() != manifest[relative]:
            raise ValueError('Stale committed guide: ' + relative)
        target = runtime / 'www' / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)


def run(args, **kwargs):
    try:
        return subprocess.run([str(a) for a in args], check=True, **kwargs)
    except subprocess.CalledProcessError as error:
        for output in (error.stdout, error.stderr):
            if output: print(output.decode('utf-8', errors='replace') if isinstance(output, bytes) else output, file=sys.stderr)
        raise


def build_storage_helper(source, runtime, *, windows):
    """Build the publisher from the same immutable source as the desktop."""
    module = source / 'storage'
    go = os.environ.get('ZIMA_GO') or shutil.which('go')
    if not go and windows:
        go = ROOT / 'build/storage-tools/go/bin/go.exe'
    if not go or not Path(go).is_file():
        raise ValueError('STORAGE requires Go 1.27 or newer on the build host (ZIMA_GO)')
    env = dict(os.environ, CGO_ENABLED='0', GOWORK='off', GOTOOLCHAIN='local')
    target = runtime / ('zima-storage.exe' if windows else 'bin/zima-storage')
    options = dict(cwd=module, env=env)
    run([go, 'test', '-mod=readonly', './...'], **options)
    run([go, 'build', '-mod=readonly', '-trimpath', '-buildvcs=false',
         '-o', target.resolve(), '.'], **options)
    preview = runtime / ('zima-pdm-preview.exe' if windows else 'bin/zima-pdm-preview')
    run([go, 'build', '-mod=readonly', '-trimpath', '-buildvcs=false',
         '-o', preview.resolve(), './cmd/pdm-lab'], **options)
    licenses = runtime / 'licenses'
    goroot = run([go, 'env', 'GOROOT'], stdout=subprocess.PIPE, **options).stdout.decode().strip()
    shutil.copyfile(Path(goroot) / 'LICENSE', licenses / 'STORAGE-Go.txt')
    deps = run([go, 'list', '-mod=readonly', '-deps', '-f',
                '{{with .Module}}{{if not .Main}}{{.Path}} {{.Dir}}{{end}}{{end}}', '.'],
               stdout=subprocess.PIPE, **options).stdout.decode().splitlines()
    for entry in sorted(set(filter(None, deps))):
        name, folder = entry.split(' ', 1)
        # A Go module cache is read-only. Do not copy that attribute into staging.
        shutil.copyfile(Path(folder) / 'LICENSE', licenses / ('STORAGE-' + name.replace('/', '-') + '.txt'))


def git(repo, *args):
    return run(['git', '-C', repo, *args], stdout=subprocess.PIPE).stdout


def sheet_branch_gate(ctest, build, stage, env):
    tests = json.loads(run([ctest, '--test-dir', build, '-L', '^sheet-branch$',
        '--show-only=json-v1'], stdout=subprocess.PIPE).stdout)['tests']
    names = {test['name'] for test in tests}
    required = {'zima_cpp_sheet_branch_' + case for case in (
        'separated', 'point-contact', 'edge-contact', 'face-contact', 'overlap', 'contained', 'common-parent', 'line-bend', 'gui')}
    required.update(('zima_cpp_sheet_exchange_tests', 'zima_cpp_sheet_transition_command_tests',
                     'zima_cpp_bend_end_constraints_contract', 'zima_cpp_sheet_boundary_skeleton_contract',
                     'zima_cpp_sheet_transform_tests', 'zima_cpp_sheet_transform_ui_contract',
                     'zima_cpp_bend_downstream_material_contract', 'zima_cpp_bend_downstream_material_ui_contract'))
    missing = required - names
    if missing:
        raise ValueError('Mandatory sheet branch tests are missing: ' + ', '.join(sorted(missing)))
    log = stage / 'sheet-branch-tests.log'
    try:
        result = run([ctest, '--test-dir', build, '-L', '^sheet-branch$',
            '--output-on-failure', '--no-tests=error'], env=env,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    except subprocess.CalledProcessError as error:
        log.write_bytes(error.stdout or b'')
        raise
    log.write_bytes(result.stdout)
    return dict(result='passed', tests=sorted(names), log_sha256=sha(log))


def msvc_include_prefix(output):
    text = output.decode('utf-8')
    match = re.search(r'^([^\r\n]+?:[ \t]+)(?=[A-Za-z]:[\\/])', text, re.M)
    if not match:
        raise ValueError('Cannot identify MSVC /showIncludes prefix from the compiler probe')
    return match[1]


def probe_msvc_include_prefix(stage):
    probe = stage / 'include-probe'
    probe.mkdir(exist_ok=True)
    (probe / 'prefix.hpp').write_text('\n', encoding='utf-8')
    (probe / 'prefix.cpp').write_text('#include "prefix.hpp"\nint probe;\n', encoding='utf-8')
    result = run(['cl.exe', '/nologo', '/showIncludes', '/c', '/utf-8',
                  '/Fo' + str(probe / 'prefix.obj'), probe / 'prefix.cpp'],
                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    prefix = msvc_include_prefix(result.stdout)
    print('Verified MSVC include prefix:', prefix, flush=True)
    return prefix


def stage_factory_file(source, destination):
    """Share read-only Part bytes within one disposable archive assembly."""
    # Both names are below the same temporary root, never the checkout.
    # ZIP records still carry independent bytes. In particular config.ini
    # must be a private copy because prepare_factory_config edits it.
    if Path(source).suffix.lower() == '.prtz' and not Path(destination).exists():
        try:
            os.link(source, destination)
            return destination
        except OSError:
            pass  # Filesystems without hard links use the regular copy.
    return shutil.copy2(source, destination)


def prepare_factory_config(runtime):
    """Set portable release defaults without modifying source or user config."""
    config = runtime / 'config/config.ini'
    contents = config.read_text(encoding='utf-8')
    lines = contents.splitlines(keepends=True)
    section = ''
    working_directory_replaced = 0
    for index, line in enumerate(lines):
        text = line.strip()
        if text.startswith('[') and text.endswith(']'):
            section = text[1:-1]
        elif section == 'Paths' and re.match(r'^WorkingDirectory\s*=', text):
            lines[index] = 'WorkingDirectory=~\n'
            working_directory_replaced += 1
        elif section == 'Application' and re.match(r'^Language\s*=', text):
            lines[index] = 'Language=en\n'
        elif section == 'FileManager' and re.match(r'^(Identities|Sources|BackupTargets)\s*=', text):
            # The committed configuration also ships in the source archive.
            # Refuse personal publishers rather than sanitizing only the runtime.
            key, raw = text.split('=', 1)
            raw = raw.strip()
            if raw.startswith('"'):
                raw = json.loads(raw)  # QSettings quotes JSON arrays containing commas.
            if key.strip() == 'Identities' and raw and json.loads(raw):
                raise ValueError('Personal STORAGE identities in factory configuration')
            if key.strip() == 'BackupTargets' and raw and json.loads(raw):
                raise ValueError('Personal backup targets in factory configuration')
            if key.strip() == 'Sources' and raw and any(
                    source.get('storage') or source.get('identity') for source in json.loads(raw)):
                raise ValueError('STORAGE pairing in factory configuration')
        elif section == 'AI' and re.match(
                r'^CodexExecutable(?:Windows|Linux)\s*=', text):
            # A development checkout may remember its local Codex executable.
            # A portable runtime must discover or receive its own executable;
            # never publish an absolute build-host account path as a default.
            key = line.split('=', 1)[0].rstrip()
            lines[index] = key + '=\n'
    if working_directory_replaced != 1:
        raise ValueError('Expected exactly one factory Paths/WorkingDirectory')
    config.write_text(''.join(lines), encoding='utf-8')


def version_id(value):
    if not re.fullmatch(r'[0-9]{10}', value) or value[8:] == '00':
        raise ValueError('Build ID must be YYYYMMDDNN, sequence 01-99')
    datetime.datetime.strptime(value[:8], '%Y%m%d')
    return value


def safe_name(name):
    if not name or len(name.encode('utf-16-le')) // 2 > MAX_MEMBER or '\\' in name:
        raise ValueError('Archive member exceeds the path budget or is unsafe: ' + name)
    for part in name.split('/'):
        if not part or part in ('.', '..') or part.endswith(('.', ' ')) or re.search(r'[\x00-\x1f:<>"|?*]', part):
            raise ValueError('Unsafe archive member: ' + name)
        if re.fullmatch(r'(con|prn|aux|nul|com[1-9¹²³]|lpt[1-9¹²³])(?:\..*)?', part, re.I):
            raise ValueError('Reserved Windows file name: ' + name)
    parts = name.casefold().split('/')
    for index, part in enumerate(parts):
        if part != 'config':
            continue
        tail = parts[index + 1:]
        if tail[:1] == ['www'] or (tail[:1] in (['windows'], ['linux']) and tail[1:2] == ['www']):
            raise ValueError('Private browser user data must not be published: ' + name)
    return name


def sha(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def write_json(path, value):
    Path(path).write_bytes(canonical(value))


def canonical(value):
    def order(v):
        if isinstance(v, dict):
            return {k: order(v[k]) for k in sorted(v, key=lambda s: s.encode('utf-16-be'))}
        if isinstance(v, list): return [order(x) for x in v]
        return v
    return (json.dumps(order(value), ensure_ascii=False, separators=(',', ':')) + '\n').encode('utf-8')


def inventory(folder):
    files, names = {}, {}
    for path in sorted(folder.rglob('*')):
        if path.is_symlink() or (hasattr(path, 'is_junction') and path.is_junction()):
            raise ValueError('Links are not allowed in a Windows candidate: ' + str(path))
        name = path.relative_to(folder).as_posix()
        safe_name('ZIMA-CAD/' + name)
        key = name.casefold()
        if key in names:
            raise ValueError('Case-colliding paths: ' + name)
        names[key] = True
        if path.is_file():
            with path.open('rb') as stream:
                executable = name.endswith('.sh') or stream.read(4).startswith((b'#!', b'\x7fELF'))
            files[name] = {'size': path.stat().st_size, 'sha256': sha(path), 'executable': executable}
    if len(files) > MAX_FILES or sum(f['size'] for f in files.values()) > MAX_BYTES:
        raise ValueError('Candidate exceeds extraction limits')
    return files


def export_source(repo, commit, destination):
    """Git objects only; untracked/modified files and submodule worktrees are never copied."""
    destination.mkdir(parents=True, exist_ok=True)
    arguments = ['git', '-C', str(repo), 'archive', '--format=tar', commit]
    with subprocess.Popen(arguments, stdout=subprocess.PIPE) as process:
        try:
            archive = tarfile.open(fileobj=process.stdout, mode='r|')
            with archive:
                for member in archive:
                    name = safe_name('ZIMA-CAD/source/0000000001/' + member.name.rstrip('/'))
                    target = destination / member.name
                    if member.isdir():
                        target.mkdir(parents=True, exist_ok=True)
                    elif member.isfile():
                        target.parent.mkdir(parents=True, exist_ok=True)
                        with target.open('xb') as output, archive.extractfile(member) as source:
                            shutil.copyfileobj(source, output)
                        target.chmod(member.mode & 0o777)
                    else:
                        raise ValueError('Unsupported committed source entry: ' + name)
            # Drain TAR padding as well: waiting with a full pipe can deadlock.
            while process.stdout.read(1024 * 1024):
                pass
            if process.wait():
                raise subprocess.CalledProcessError(process.returncode, arguments)
        except BaseException:
            if process.poll() is None:
                process.terminate()
            process.wait()
            raise
    for record in git(repo, 'ls-tree', '-rz', commit).split(b'\0'):
        if not record:
            continue
        metadata, name = record.split(b'\t', 1)
        mode, kind, revision = metadata.split()
        if mode == b'160000':
            child = Path(repo) / name.decode('utf-8')
            if not child.is_dir():
                raise ValueError('Initialize the recorded submodule before packaging: ' + str(child))
            export_source(child, revision.decode(), destination / name.decode('utf-8'))


def refresh_source(repo, previous, commit, source, stage):
    """Reuse compilation only after verifying the old source, then export the new commit.

    Unchanged file timestamps survive; changed files always come from Git objects.
    Unknown/modified files cause failure before any source is replaced or removed.
    """
    with tempfile.TemporaryDirectory(prefix='verify-source-', dir=stage) as temporary:
        expected = Path(temporary) / 'old'
        export_source(repo, previous, expected)
        if inventory(source) != inventory(expected):
            raise ValueError('Existing staging source differs from its recorded Git commit')
    # The old inventory is no longer needed. Release that disposable copy before
    # exporting the next commit; large factory libraries must not require both
    # complete temporary source trees at once. Keep the staged source untouched
    # until the incoming export succeeds.
    with tempfile.TemporaryDirectory(prefix='refresh-source-', dir=stage) as temporary:
        current = Path(temporary) / 'new'
        export_source(repo, commit, current)
        incoming = {p.relative_to(current): p for p in current.rglob('*') if p.is_file()}
        for path in list(source.rglob('*')):
            if path.is_file() and path.relative_to(source) not in incoming:
                if source.resolve() not in path.resolve().parents:
                    raise ValueError('Source cleanup escapes staging')
                path.unlink()
        for relative, path in incoming.items():
            target = source / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            if not target.exists() or sha(target) != sha(path):
                shutil.copy2(path, target)


def deploy_dependencies(runtime, installed, redist, dumpbin, qt_sdk=None):
    # WebEngine's subprocess and data are runtime requirements, independent of
    # the DLL import closure. Use only the selected SDK's committed dependency set.
    helper = (qt_sdk / 'bin/QtWebEngineProcess.exe') if qt_sdk else installed / 'tools/Qt6/bin/QtWebEngineProcess.exe'
    resources = (qt_sdk / 'resources') if qt_sdk else installed / 'share/Qt6/resources'
    locales = (qt_sdk / 'translations/qtwebengine_locales') if qt_sdk else installed / 'translations/qtwebengine_locales'
    if not qt_sdk and not locales.is_dir():
        locales = installed / 'share/Qt6/translations/qtwebengine_locales'
    if not helper.is_file() or not resources.is_dir() or not locales.is_dir():
        raise ValueError('Incomplete Qt WebEngine SDK: helper, resources and locales are required')
    shutil.copy2(helper, runtime / helper.name)
    shutil.copytree(resources, runtime / 'resources/qt/resources', dirs_exist_ok=True,
                    ignore=shutil.ignore_patterns('*.debug.pak', '*.debug.bin'))
    shutil.copytree(locales, runtime / 'translations/qtwebengine_locales', dirs_exist_ok=True)
    plugins = (qt_sdk / 'plugins') if qt_sdk else installed / 'Qt6/plugins'
    for group, names in {'platforms': ['qwindows.dll', 'qoffscreen.dll'],
                         'imageformats': ['qjpeg.dll', 'qsvg.dll'],
                         'multimedia': ['ffmpegmediaplugin.dll'],
                         'styles': ['qmodernwindowsstyle.dll'],
                         'tls': ['qschannelbackend.dll']}.items():
        (runtime / 'plugins' / group).mkdir(parents=True)
        for name in names:
            shutil.copy2(plugins / group / name, runtime / 'plugins' / group / name)
    candidates = {}
    for folder in (installed / 'bin', redist):
        for path in folder.glob('*.dll'):
            candidates[path.name.casefold()] = path
    if qt_sdk:
        for path in (qt_sdk / 'bin').glob('*.dll'):
            key = path.name.casefold()
            if not key.startswith(('vcruntime', 'msvcp', 'concrt')):
                candidates[key] = path
    for path in redist.glob('*.dll'):
        shutil.copy2(path, runtime / path.name)
    for path in runtime.glob('*.dll'):
        candidates.setdefault(path.name.casefold(), path)
    system = Path(os.environ['SystemRoot']) / 'System32'
    pending = list(runtime.rglob('*.exe')) + list(runtime.rglob('*.dll'))
    visited = set()
    while pending:
        binary = pending.pop()
        if binary in visited:
            continue
        visited.add(binary)
        result = run([dumpbin, '/nologo', '/dependents', binary], stdout=subprocess.PIPE)
        for name in re.findall(r'^\s+([A-Za-z0-9_.-]+\.dll)\s*$', result.stdout.decode(errors='replace'), re.M | re.I):
            key = name.casefold()
            if key.startswith(('api-ms-', 'ext-ms-')):
                continue
            if key in candidates:
                if qt_sdk and key.startswith('qt6') and candidates[key].parent != qt_sdk / 'bin':
                    raise ValueError('Qt dependency escapes selected SDK: ' + name)
                target = runtime / candidates[key].name
                if not target.exists():
                    shutil.copy2(candidates[key], target)
                    pending.append(target)
            elif key.startswith(('vcruntime', 'msvcp', 'concrt')) or not (system / name).is_file():
                raise ValueError('Unresolved native dependency: ' + name)
    (runtime / 'qt.conf').write_text(
        '[Paths]\nPrefix=.\nPlugins=plugins\nLibraryExecutables=.\n'
        'Data=resources/qt\nTranslations=translations\n', encoding='utf-8')


def clean_environment(runtime):
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(('QT_', 'QML', 'CSF_', 'ZIMA_VERIFY', 'ZIMA_UPDATE', 'ZIMA_INSTALL'))}
    if os.name != 'nt':
        for key in ('LD_LIBRARY_PATH', 'LD_PRELOAD'):
            env.pop(key, None)
        env['PATH'] = '/usr/bin:/bin'
        env['LD_LIBRARY_PATH'] = str(runtime / 'lib')
        env['QT_PLUGIN_PATH'] = str(runtime / 'plugins')
        for variable, directory in {'CSF_ShadersDirectory': 'Shaders', 'CSF_XSMessage': 'XSMessage',
                                    'CSF_SHMessage': 'SHMessage', 'CSF_XSTEPDefaults': 'XSTEPResource',
                                    'CSF_STEPDefaults': 'XSTEPResource', 'CSF_IGESDefaults': 'XSTEPResource',
                                    'CSF_PluginDefaults': 'StdResource', 'CSF_StandardDefaults': 'StdResource',
                                    'CSF_XCAFDefaults': 'StdResource', 'CSF_XmlOcafResource': 'XmlOcafResource'}.items():
            env[variable] = str(runtime / 'resources/occt' / directory)
        return env
    windows = Path(os.environ['SystemRoot'])
    env['PATH'] = os.pathsep.join(map(str, (runtime, windows / 'System32', windows)))
    return env


def native_factory_assets(runtime):
    """Discover all native factory documents, including future library assets."""
    extensions = {'.prtz', '.asmz', '.drwz', '.tblz', '.frmz', '.symz', '.toolz'}
    return sorted(path for path in (runtime / 'config').rglob('*')
                  if path.is_file() and path.suffix.lower() in extensions)


def verify_solidworks_reader(runtime, env):
    # Test the deployed binary with the clean runtime DLL search path.
    for notice in ('OpenSWX.txt', 'pugixml.txt'):
        if not (runtime / 'licenses' / notice).stat().st_size:
            raise ValueError('Empty converter license: ' + notice)
    check = run([runtime / 'swx2step.exe', '--help'], cwd=runtime, env=env,
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=15)
    if b'Usage: swx2step' not in check.stderr + check.stdout:
        raise ValueError('Unexpected SolidWorks converter in Windows runtime')


def smoke(root, version, gui=True):
    linux = os.name != 'nt'
    runtime = root / ('linux' if linux else 'windows') / version
    binary = runtime / 'bin' if linux else runtime
    suffix = '' if linux else '.exe'
    launcher = root / ('ZIMA-CAD.sh' if linux else 'ZIMA-CAD.exe')
    env = clean_environment(runtime)
    if not linux:
        verify_solidworks_reader(runtime, env)
    project = root / 'Projects' / 'package-smoke'
    project.mkdir(parents=True)
    selected = run([launcher, '-Check'], stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=15).stdout
    if Path(selected.decode('utf-8').strip()) != binary / ('zima-cad-cpp' + suffix):
        raise ValueError('Launcher selected an unexpected executable')
    launched = run([launcher, '-CLI', '--', '--build-info'], cwd=project, env=env,
                   stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
    if json.loads(launched.stdout)['version'] != version:
        raise ValueError('Launcher did not preserve the CLI protocol output')
    launched = run([launcher, '-CLI', '--', '--working-directory', project, '--stdin'],
                   cwd=project, env=env, input=b'documents\n', stdout=subprocess.PIPE,
                   stderr=subprocess.PIPE, timeout=30)
    if not json.loads(launched.stdout)['ok']:
        raise ValueError('Launcher did not preserve the CLI input/output pipes')
    user_config = root / 'config/config.ini'
    user_config.write_text('[UserData]\nPreserve=package-smoke\n', encoding='utf-8')
    config_before = user_config.read_bytes()
    for executable in ('zima-cad-cpp' + suffix, 'zima-cad-cli' + suffix):
        value = json.loads(run([binary / executable, '--build-info'], cwd=project, env=env,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30).stdout)
        if value['version'] != version or value['product'] != 'ZIMA-CAD':
            raise ValueError('Executable build identity mismatch')
    def commands(items, cwd=project):
        args = [binary / ('zima-cad-cli' + suffix), '--working-directory', project]
        for command in items:
            args += ['--command', json.dumps(command) if isinstance(command, dict) else command]
        output = run(args, cwd=cwd, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=120)
        records = [json.loads(line) for line in output.stdout.splitlines()]
        if len(records) != len(items) or not all(r.get('ok') for r in records):
            raise ValueError('CLI smoke command failed')
        return records
    # Use the packaged executable's native reader, rather than assuming that a
    # changed extension/version marker makes an old library compatible. This
    # gate checks loading; feature-specific insertion acceptance remains required.
    factory_assets = native_factory_assets(runtime)
    for asset in factory_assets:
        reader_path = asset
        if asset.suffix.lower() in {'.frmz', '.tblz', '.symz'}:
            # These library extensions are native Part documents; the CLI
            # dispatches by document extension. Read a byte-identical copy
            # through the ordinary Part reader without modifying the factory.
            reader_path = project / 'FACTORY-LIBRARY-CHECK.prtz'
            shutil.copyfile(asset, reader_path)
        commands([{'command': 'open', 'arguments': {'path': str(reader_path)}}])
    records = commands(['new part PACKAGE-SMOKE', {'command': 'sketch.create',
        'arguments': {'name': 'Package profile', 'plane': 'XY'}}, 'save'])
    sketch = records[1]['data']['sketch']
    corners = [(-5, -10), (5, -10), (5, 10), (-5, 10)]
    profile = [{'command': 'sketch.segment.create', 'arguments': {
        'sketch': sketch, 'first': corners[i], 'second': corners[(i + 1) % 4],
        'snap_mm': 0.000001}} for i in range(4)]
    records = commands(['open PACKAGE-SMOKE.prtz', *profile,
        {'command': 'feature.create', 'arguments': {'sketch': sketch,
            'parameters': {'symmetric': True, 'sides': [
                {'operation': 'extrude', 'length': 15, 'extrusion_extent': 'length',
                 'angle_degrees': 90, 'rotation_extent': 'angle', 'draft_angle_degrees': 0, 'targets': []},
                {'operation': 'none', 'length': 50, 'extrusion_extent': 'length',
                 'angle_degrees': 90, 'rotation_extent': 'angle', 'draft_angle_degrees': 0, 'targets': []}]}}}, 'save'])
    owner = records[-2]['data']['container']
    result = commands(['open PACKAGE-SMOKE.prtz', {'command': 'measurement.evaluate', 'arguments': {
        'references': [{'kind': 'object', 'owner': owner}]}}])
    if abs(result[1]['data']['values'][0]['volume']['value'] - 6000) > 1e-6:
        raise ValueError('Saved/reopened Part has an incorrect volume')
    drawing = commands(['new drawing PACKAGE-DRAWING', 'drawing.sheet.list', 'save'])
    sheet = drawing[1]['data']['items'][0]['sheet']
    commands(['open PACKAGE-DRAWING.drwz',
              {'command': 'export.pdf', 'arguments': {'path': 'smoke.pdf'}},
              {'command': 'export.image', 'arguments': {'path': 'smoke.jpg', 'sheet': sheet, 'dpi': 30}}])
    if not (project / 'smoke.pdf').read_bytes().startswith(b'%PDF-') or not (project / 'smoke.jpg').read_bytes().startswith(b'\xff\xd8'):
        raise ValueError('PDF/JPEG export failed')
    # A blank sheet does not prove that the portable CLI can find its font.
    # A real factory reference must render identically with and without a
    # repository/source working directory. The former broken lookup produced
    # missing glyphs only in the ordinary project directory.
    reference = next((asset for asset in factory_assets if asset.suffix.lower() == '.drwz'), None)
    if reference is None:
        raise ValueError('Missing factory Drawing for portable font acceptance')
    opening = {'command': 'open', 'arguments': {'path': str(reference)}}
    reference_sheet = commands([opening, 'drawing.sheet.list'])[-1]['data']['items'][0]['sheet']
    for name, directory in [('font-project.jpg', project), ('font-source.jpg', root / 'source' / version)]:
        commands([opening, {'command': 'export.image', 'arguments': {
            'path': name, 'sheet': reference_sheet, 'dpi': 60, 'overwrite': True}}], cwd=directory)
    if sha(project / 'font-project.jpg') != sha(project / 'font-source.jpg'):
        raise ValueError('Factory Drawing text rendering depends on the source working directory')
    if gui:
        if linux:
            if os.environ.get('XDG_SESSION_TYPE') != 'wayland':
                raise ValueError('Linux desktop acceptance requires a Wayland session')
            env['QT_QPA_PLATFORM'] = 'wayland'
        env['ZIMA_VERIFY_PACKAGE_ONLY'] = '1'
        run([binary / ('zima-cad-cpp' + suffix), '--working-directory', project, '--verify-startup'],
            cwd=project, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=600)
        if not linux and (runtime / 'gmsh.dll').is_file():
            fem_environment = dict(env)
            fem_environment.pop('ZIMA_VERIFY_PACKAGE_ONLY')
            fem_environment['ZIMA_VERIFY_FEM_BODY_ONLY'] = '1'
            fem_project = project / 'fem'
            fem_project.mkdir()
            run([binary / 'zima-cad-cpp.exe', '--working-directory', fem_project, '--verify-startup'],
                cwd=fem_project, env=fem_environment, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=300)
    if user_config.read_bytes() != config_before:
        raise ValueError('Startup/smoke replaced shared user configuration')
    for name, record in json.loads((root / 'checksums.json').read_text(encoding='utf-8')).items():
        if sha(root / name) != record['sha256']:
            raise ValueError('Smoke modified a packaged source/runtime file: ' + name)
    return {'factory_font_cwd_check': {'drawing': reference.relative_to(runtime).as_posix(),
            'sha256': sha(project / 'font-project.jpg'), 'result': 'passed'}, 'native_factory_assets': [
        {'path': path.relative_to(runtime).as_posix(), 'sha256': sha(path), 'load': 'passed'}
        for path in factory_assets]}


def validate_archive(archive, destination=None):
    with zipfile.ZipFile(archive) as zipped:
        members = zipped.infolist()
        if len(members) > MAX_FILES or sum(m.file_size for m in members) > MAX_BYTES:
            raise ValueError('ZIP exceeds extraction limits')
        names = set()
        for member in members:
            safe_name(member.filename)
            if not member.filename.startswith('ZIMA-CAD/') or member.is_dir() or ((member.external_attr >> 16) & 0o170000) not in (0, 0o100000):
                raise ValueError('Unexpected ZIP entry type or root')
            key = member.filename.casefold()
            if key in names:
                raise ValueError('Duplicate/case-colliding ZIP entry')
            names.add(key)
        for name in names:
            parts = name.split('/')
            if any('/'.join(parts[:i]) in names for i in range(1, len(parts))):
                raise ValueError('ZIP file/directory path collision')
        if zipped.testzip():
            raise ValueError('ZIP CRC verification failed')
        if zipped.getinfo('ZIMA-CAD/checksums.json').file_size > 32 * 1024**2:
            raise ValueError('ZIP inventory is too large')
        checksums = json.loads(zipped.read('ZIMA-CAD/checksums.json'))
        if set(checksums) != {m.filename.removeprefix('ZIMA-CAD/') for m in members} - {'checksums.json'}:
            raise ValueError('ZIP inventory mismatch')
        for name, record in checksums.items():
            with zipped.open('ZIMA-CAD/' + name) as data:
                digest = hashlib.file_digest(data, 'sha256').hexdigest()
            if zipped.getinfo('ZIMA-CAD/' + name).file_size != record['size'] or digest != record['sha256']:
                raise ValueError('ZIP SHA-256 mismatch: ' + name)
        if destination is not None:
            if destination.exists():
                raise ValueError('Extraction requires a new directory')
            if any(len(str(destination / m.filename).encode('utf-16-le')) // 2 > 259 for m in members):
                raise ValueError('Choose a shorter extraction directory; full paths exceed 259 characters')
            destination.mkdir(parents=True)
            for member in members:
                target = destination / member.filename
                target.parent.mkdir(parents=True, exist_ok=True)
                with zipped.open(member) as source, target.open('xb') as output:
                    shutil.copyfileobj(source, output)
                if os.name != 'nt':
                    record = checksums.get(member.filename.removeprefix('ZIMA-CAD/'), {})
                    target.chmod(0o755 if record.get('executable') else 0o644)
    return sha(archive)


def deploy_libredwg(inputs, source, runtime):
    """Only extract the console converter and its two non-system dependencies."""
    inputs = inputs.resolve()
    manifest = source / 'tools/dependencies/libredwg-windows.json'
    records = json.loads(manifest.read_text(encoding='utf-8'))
    for name, record in records.items():
        if sha(inputs / name) != record['sha256']:
            raise ValueError('LibreDWG dependency hash mismatch: ' + name)
    tools = runtime / 'tools/libredwg'
    tools.mkdir(parents=True)
    binary = 'libredwg-0.15-win64.zip'
    with zipfile.ZipFile(inputs / binary) as archive:
        for name in ('dwg2dxf.exe', 'libredwg-0.dll', 'libiconv-2.dll'):
            (tools / name).write_bytes(archive.read(name))
    notices = runtime / 'licenses/libredwg'
    notices.mkdir(parents=True)
    shutil.copy2(manifest, notices / manifest.name)
    for name in records:
        if name != binary:
            shutil.copy2(inputs / name, notices / name)
    for package, extension, license_file in [('libredwg-0.15', '.tar.xz', 'COPYING'),
                                              ('libiconv-1.18', '.tar.gz', 'COPYING.LIB')]:
        with tarfile.open(notices / (package + extension)) as archive:
            with archive.extractfile(package + '/' + license_file) as text:
                (notices / (package + '.txt')).write_bytes(text.read())


def package(args):
    if os.name != 'nt':
        raise ValueError('Build Windows candidates on Windows; Linux has its own handoff')
    commit = git(ROOT, 'rev-parse', args.commit + '^{commit}').decode().strip()
    if args.release and git(ROOT, 'status', '--porcelain'):
        raise ValueError('Release input must be clean, including untracked files')
    version = version_id(git(ROOT, 'show', commit + ':VERSION').decode().strip())
    if args.release and git(ROOT, 'rev-parse', 'ZIMA-CAD-' + version + '^{commit}').decode().strip() != commit:
        raise ValueError('Release tag must identify the packaged commit')
    stage = args.stage.resolve()
    if len(str(stage)) > 60 or (stage.exists() and not args.reuse_build):
        raise ValueError('Use a new short staging directory (at most 60 characters)')
    source = stage / 's'
    if args.reuse_build:
        if not source.is_dir() or not (stage / 'b/CMakeCache.txt').is_file():
            raise ValueError('Reuse requires the source and build of a previous candidate attempt')
        cache = (stage / 'b/CMakeCache.txt').read_text(encoding='utf-8')
        previous = re.search(r'^ZIMA_SOURCE_COMMIT:[^=]+=([0-9a-f]{40})$', cache, re.M)
        home = re.search(r'^CMAKE_HOME_DIRECTORY:[^=]+=(.+)$', cache, re.M)
        if not previous or not home or Path(home[1]).resolve() != (source / 'cpp').resolve():
            raise ValueError('Cached build does not belong to this source staging directory')
        refresh_source(ROOT, previous[1], commit, source, stage)
    else:
        stage.mkdir(parents=True)
        export_source(ROOT, commit, source)
    build = stage / 'b'
    compiler_prefix = probe_msvc_include_prefix(stage)
    qt_options = ['-DZIMA_QT_SDK_ROOT=' + str(args.qt_sdk.resolve())] if args.qt_sdk else []
    if bool(args.gmsh_sdk) != bool(args.gmsh_source):
        raise ValueError('Supply the verified Gmsh SDK and its corresponding source together')
    gmsh_options = ['-DZIMA_ENABLE_FEM_MESHER=OFF']
    if args.gmsh_sdk:
        gmsh_record = json.loads((source / 'doc/verification/20261230-fem-mesher.json').read_text(encoding='utf-8'))
        gmsh_source = args.gmsh_source.resolve()
        if sha(gmsh_source) != gmsh_record['source_sha256']:
            raise ValueError('Gmsh source does not match the verified source archive')
        gmsh_sdk = args.gmsh_sdk.resolve()
        gmsh_dll = gmsh_sdk / 'build/gmsh.dll'
        if sha(gmsh_dll) != gmsh_record['gmsh_dll_sha256']:
            raise ValueError('Gmsh runtime does not match the verified OCCT 8.0.2 build')
        gmsh_options = ['-DZIMA_ENABLE_FEM_MESHER=ON',
            '-DZIMA_GMSH_RUNTIME=' + str(gmsh_dll),
            '-DZIMA_GMSH_LIBRARY=' + str(gmsh_sdk / 'build/gmsh.dll.lib'),
            '-DZIMA_GMSH_INCLUDE_DIR=' + str(gmsh_sdk / 'gmsh-4.15.2-source/api')]
    run([args.cmake, '-S', source / 'cpp', '-B', build, '-G', 'Ninja',
         '-DCMAKE_BUILD_TYPE=Release', '-DZIMA_BUILD_TESTS=ON', '-DZIMA_SOURCE_COMMIT=' + commit,
         '-DZIMA_MSVC_SHOWINCLUDES_PREFIX=' + compiler_prefix,
         '-DCMAKE_TOOLCHAIN_FILE=' + str(args.toolchain.resolve()),
         '-DVCPKG_MANIFEST_INSTALL=OFF',
         '-DVCPKG_INSTALLED_DIR=' + str(args.installed.resolve().parent), '-DVCPKG_TARGET_TRIPLET=x64-windows',
         *qt_options, *gmsh_options])
    run([args.cmake, '--build', build, '--target', 'zima-cad-cpp', 'zima-cad-cli', 'zima-cad-launcher', 'zima-cad-update',
         'zima_cpp_sheet_branch_tests', 'zima_cpp_sheet_exchange_tests', 'zima_cpp_sheet_transform_tests',
         'zima_cpp_sheet_transition_command_tests', 'zima_cpp_bend_command_tests',
         'zima_cpp_brep_edge_tests', 'zima_cpp_occt_planar_edge_fillet_tests',
         'zima_cpp_occt_planar_edge_chamfer_tests', 'zima_cpp_edge_treatment_command_tests',
         'zima_cpp_planar_spline_treatment_tests',
         '--parallel', str(args.jobs)])
    ctest = Path(args.cmake).with_name('ctest.exe')
    # Execute the committed tests against the same freshly built native code.
    # A failure stops packaging before a candidate archive is created.
    branch_acceptance = sheet_branch_gate(ctest, build, stage, clean_environment(build))
    for test in ('brep_edge', 'occt_planar_edge_fillet', 'occt_planar_edge_chamfer',
                 'edge_treatment_command', 'planar_spline_treatment'):
        run([ctest, '--test-dir', build, '-R', '^zima_cpp_' + test + '_tests$',
             '--no-tests=error', '--output-on-failure'], env=clean_environment(build))
    if args.gmsh_sdk:
        run([args.cmake, '--build', build, '--target', 'zima_cpp_fem_shaft_tests', '--parallel', str(args.jobs)])
        run([ctest, '--test-dir', build, '-R', '^zima_cpp_fem_(body_ui_contract|shaft_ui_contract|shaft_tests)$', '--output-on-failure'],
            env=clean_environment(build))
    run([ctest, '--test-dir', build, '-R', '^zima_cpp_sketch_toolbar_ui_contract$', '--output-on-failure'],
        env=clean_environment(build))
    run([args.cmake, '--build', build, '--target', 'zima_cpp_mech_spline_tests', '--parallel', str(args.jobs)])
    run([ctest, '--test-dir', build, '-R', '^zima_cpp_mech_spline_(tests|ui_contract)$', '--output-on-failure'],
        env=clean_environment(build))
    run([args.cmake, '--build', build, '--target', 'zima_cpp_mech_gear_geometry_tests', '--parallel', str(args.jobs)])
    run([ctest, '--test-dir', build, '-R', '^zima_cpp_mech_gear_(geometry_tests|compound_tests|ui_contract)$', '--output-on-failure', '--no-tests=error'],
        env=clean_environment(build))

    def assemble(root):
        runtime = root / 'windows' / version
        runtime.mkdir(parents=True)
        # Native acceptance tests can create browser profiles and other disposable
        # files below their staging source. Runtime assets must come from Git too.
        committed_source = root / 'source' / version
        export_source(ROOT, commit, committed_source)
        for exe in ('zima-cad-cpp.exe', 'zima-cad-cli.exe', 'zima-cad-update.exe', 'swx2step.exe'):
            shutil.copy2(build / exe, runtime / exe)
        if args.gmsh_sdk:
            shutil.copy2(gmsh_dll, runtime / gmsh_dll.name)
        shutil.copy2(build / 'ZIMA-CAD.exe', root / 'ZIMA-CAD.exe')
        shutil.copy2(source / 'tools/distribution/launcher-linux.sh', root / 'ZIMA-CAD.sh')
        deploy_dependencies(runtime, args.installed, args.redist, args.dumpbin, args.qt_sdk)
        for name in ('config', 'resources'):
            shutil.copytree(committed_source / name, runtime / name, dirs_exist_ok=True,
                            copy_function=stage_factory_file,
                            ignore=shutil.ignore_patterns('.gitkeep', '*.ini.[0-9]*', '*.frmz.[0-9]*', '*.tblz.[0-9]*'))
        # Keep each demonstration together with its relative native dependencies.
        for name in ('Spot-lap', 'Mitred-frame', 'Hollow-tee', 'HEA-table'):
            folder = Path('examples/fem') / name
            shutil.copytree(committed_source / folder, runtime / folder)
        copy_public_site(committed_source, runtime, repo=ROOT, commit=commit)
        prepare_factory_config(runtime)
        shutil.copytree(args.installed / 'share/opencascade/resources', runtime / 'resources/occt')
        licenses = runtime / 'licenses'; licenses.mkdir()
        build_storage_helper(committed_source, runtime, windows=True)
        import backup_tools
        backup_tools.install(runtime, licenses, ROOT / 'build/backup-tools', windows=True)
        shutil.copy2(source / 'LICENSE', root / 'LICENSE')
        shutil.copy2(source / 'LICENSE', licenses / 'ZIMA-CAD.txt')
        shutil.copy2(source / 'cpp/third_party/qtkeychain/COPYING', licenses / 'qtkeychain.txt')
        reader = committed_source / 'cpp/third_party/openswx'
        shutil.copy2(reader / 'LICENSE', licenses / 'OpenSWX.txt')
        shutil.copy2(reader / 'pugixml/LICENSE.md', licenses / 'pugixml.txt')
        shutil.copy2(source / 'cpp/third_party/simdjson/LICENSE', licenses / 'simdjson.txt')
        shutil.copy2(source / 'cpp/third_party/simdjson/LICENSE-MIT', licenses / 'simdjson-MIT.txt')
        shutil.copy2(source / 'cpp/third_party/qdxf/LICENSE', licenses / 'ZIMA-libqdxf-libdxfrw.txt')
        if args.libredwg:
            deploy_libredwg(args.libredwg, committed_source, runtime)
        if args.gmsh_sdk:
            shutil.copy2(gmsh_sdk / 'gmsh-4.15.2-source/LICENSE.txt', licenses / 'Gmsh.txt')
            write_json(licenses / 'gmsh-provenance.json', gmsh_record)
            corresponding_source = licenses / 'gmsh-source'
            corresponding_source.mkdir()
            shutil.copy2(gmsh_source, corresponding_source / 'gmsh-4.15.2-source.tgz')
        for notice in (args.installed / 'share').glob('*/copyright'):
            shutil.copy2(notice, licenses / (notice.parent.name + '.txt'))
        if args.qt_sdk:
            sdk_record = json.loads((args.qt_sdk / 'zima-sdk.json').read_text(encoding='utf-8'))
            if sdk_record['version'] != '6.11.0':
                raise ValueError('Official Qt SDK does not match the dependency pin')
            shutil.copytree(args.qt_sdk / 'sbom', licenses / 'qt-sdk-sbom')
            write_json(licenses / 'qt-sdk.json', sdk_record)
            (licenses / 'qt-sdk-source.txt').write_text(
                'Unmodified official Qt 6.11.0 MSVC binaries. License and copyright inventories are in qt-sdk-sbom/.\n'
                'Corresponding source: https://download.qt.io/archive/qt/6.11/6.11.0/submodules/\n', encoding='utf-8')
        if not list(licenses.glob('qt*.txt')) or not (licenses / 'opencascade.txt').exists():
            raise ValueError('Missing Qt/OCCT license notices')
        metadata = json.loads(run([runtime / 'zima-cad-cli.exe', '--build-info'], stdout=subprocess.PIPE).stdout)
        if metadata['commit'] != commit or metadata['version'] != version or metadata['source_modified']:
            raise ValueError('Built executable/source identity mismatch')
        metadata.update(origin='release-candidate' if args.release else 'committed-candidate', signed=False)
        write_json(runtime / 'version.json', metadata)
        (runtime / 'build.ini').write_text(f'[build]\nproduct=ZIMA-CAD\nversion={version}\nplatform=windows-x64\n', encoding='utf-8')
        (root / 'launcher.ini').write_text(f'[launcher]\nwindows={version}\nwindows_custom=false\nlinux=\nlinux_custom=false\n', encoding='utf-8')
        write_json(root / 'installation.json', {'product': 'ZIMA-CAD', 'protocol': 1, 'id': str(uuid.uuid4())})
        # User config and project directories are created on first launch. Updates
        # must never extract a supplied user config over an existing installation.
        write_json(root / 'checksums.json', inventory(root))

    build_candidate(stage, args.output, version, commit, 'windows', branch_acceptance, assemble)


@contextmanager
def temporary_package(archive, stage=None):
    """Own only this extraction, including any test projects created inside it."""
    with tempfile.TemporaryDirectory(prefix='t-', dir=stage) as scratch:
        extracted = Path(scratch) / 'ZC č'
        digest = validate_archive(archive, extracted)
        yield extracted / 'ZIMA-CAD', digest


def build_candidate(stage, output, version, commit, platform, branch_acceptance, assemble, extra_smoke=None):
    output = output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    archive = output / ('ZIMA-CAD-' + version + '.zip')
    report = archive.with_suffix('.validation.json')
    if archive.exists() or report.exists():
        raise ValueError('Archive or validation report already exists, use a new build ID or output directory')
    with tempfile.TemporaryDirectory(prefix='p-', dir=stage) as scratch:
        candidate = Path(scratch) / 'candidate.zip'
        # Release the assembly before extracting the same bytes for testing.
        with tempfile.TemporaryDirectory(prefix='a-', dir=stage) as assembly:
            root = Path(assembly) / 'ZIMA-CAD'
            assemble(root)
            with zipfile.ZipFile(candidate, 'x', zipfile.ZIP_DEFLATED, compresslevel=6) as zipped:
                for path in sorted(root.rglob('*')):
                    if path.is_file():
                        zipped.write(path, 'ZIMA-CAD/' + path.relative_to(root).as_posix())
        with temporary_package(candidate, stage) as (tested, digest):
            smoke_result = smoke(tested, version)
            if extra_smoke is not None:
                smoke_result.update(extra_smoke(tested))
        with archive.open('xb') as target, candidate.open('rb') as stream:
            shutil.copyfileobj(stream, target)
        if sha(archive) != digest:
            raise ValueError('Final archive copy differs')
        write_json(report, {'archive': archive.name, 'sha256': digest,
            'commit': commit, 'version': version, 'signed': False,
            'windows_smoke': 'passed' if platform == 'windows' else 'not-run',
            'linux_smoke': 'passed' if platform == 'linux' else 'not-run',
            'sheet_branch_tests': branch_acceptance, **smoke_result})
    print('Validated candidate:', archive)


def main():
    parser = argparse.ArgumentParser(__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    build = commands.add_parser('windows')
    build.add_argument('--commit', default='HEAD')
    build.add_argument('--stage', type=Path, required=True)
    build.add_argument('--output', type=Path, required=True)
    build.add_argument('--installed', type=Path, required=True, help='vcpkg x64-windows installed directory')
    build.add_argument('--qt-sdk', type=Path, help='Complete verified official Qt 6.11.0 MSVC SDK; all Qt modules must use this kit')
    build.add_argument('--gmsh-sdk', type=Path, help='Verified Gmsh 4.15.2 SDK against the packaged OCCT build')
    build.add_argument('--libredwg', type=Path, help='Directory with pinned LibreDWG helper, sources and notices')
    build.add_argument('--gmsh-source', type=Path, help='Pinned original archive corresponding to that Gmsh build')
    build.add_argument('--toolchain', type=Path, required=True)
    build.add_argument('--redist', type=Path, required=True, help='Microsoft.VC*.CRT redistributable directory')
    build.add_argument('--cmake', default='cmake')
    build.add_argument('--dumpbin', default='dumpbin')
    build.add_argument('--jobs', type=int, default=4)
    build.add_argument('--release', action='store_true', help='Require a clean checkout and matching tag; still unsigned/unpublished')
    build.add_argument('--reuse-build', action='store_true', help='Verify previous source against Git, export the selected commit and reuse unchanged compilation')
    validate = commands.add_parser('validate')
    validate.add_argument('archive', type=Path)
    args = parser.parse_args()
    if args.command == 'windows': package(args)
    else: print(validate_archive(args.archive))


if __name__ == '__main__':
    main()
