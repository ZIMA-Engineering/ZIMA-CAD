#!/usr/bin/env python3
"""Build a relocatable macOS app and companion source archive from a Git commit."""

import argparse
import json
import os
from pathlib import Path, PurePosixPath
import platform
import re
import shutil
import stat
import subprocess
import tarfile
import tempfile
import zipfile

from package import (MAX_BYTES, MAX_FILES, ROOT, export_source, git,
                     prepare_factory_config, run, safe_name, sha, version_id)

APP_NAME = 'ZIMA-CAD.app'
MACHO_MAGIC = {bytes.fromhex(value) for value in (
    'feedface', 'feedfacf', 'cefaedfe', 'cffaedfe', 'cafebabe', 'cafebabf')}
SYSTEM_PATHS = ('/System/Library/', '/usr/lib/')
LOAD_COMMANDS = {
    'LC_LOAD_DYLIB', 'LC_LOAD_WEAK_DYLIB', 'LC_REEXPORT_DYLIB',
    'LC_LOAD_UPWARD_DYLIB', 'LC_LAZY_LOAD_DYLIB', 'LC_RPATH',
}
PLUGIN_GROUPS = ('platforms', 'imageformats', 'iconengines', 'multimedia', 'printsupport', 'tls')


def brew_prefix(formula):
    return Path(run(['brew', '--prefix', formula], capture_output=True, text=True).stdout.strip())


def native_commands(app):
    for path in app.rglob('*'):
        if path.is_symlink():
            if not path.resolve(strict=True).is_relative_to(app):
                raise ValueError(f'Bundle link escapes the application: {path}')
            continue
        if not path.is_file():
            continue
        with path.open('rb') as binary:
            if binary.read(4) not in MACHO_MAGIC:
                continue
        output = run(['otool', '-arch', platform.machine(), '-l', path],
                     capture_output=True, text=True).stdout
        commands = re.findall(r'^\s*cmd (LC_\w+)\n\s*cmdsize \d+\n'
                              r'\s*(?:name|path) (.+?) \(offset \d+\)', output, re.M)
        loads = [(command, value) for command, value in commands if command in LOAD_COMMANDS]
        if not loads:
            raise ValueError(f'Cannot inspect the native slice of {path}')
        yield path, loads


def deploy_bundle(app, cli, occt):
    qtbase = brew_prefix('qtbase')
    qt_plugins = Path(run([qtbase / 'bin/qtpaths', '--query', 'QT_INSTALL_PLUGINS'],
                          capture_output=True, text=True).stdout.strip())
    plugins = []
    for group in PLUGIN_GROUPS:
        for plugin in sorted((qt_plugins / group).glob('*.dylib')):
            target = app / 'Contents/PlugIns' / group / plugin.name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(plugin, target)
            plugins.append(target)
    if not any(plugin.name == 'libqcocoa.dylib' for plugin in plugins):
        raise ValueError('Qt Cocoa platform plugin is missing')
    run([qtbase / 'bin/macdeployqt', app, f'-libpath={occt}/lib',
         '-no-plugins', '-no-strip', '-no-codesign',
         *(f'-executable={binary}' for binary in (cli, *plugins))])
    (app / 'Contents/Resources/qt.conf').write_text('[Paths]\nPlugins=PlugIns\n',
                                                   encoding='utf-8')

    # Homebrew's Qt modules have a mix of absolute and runpath-relative
    # dependencies. The nested WebEngine app has its own executable directory.
    # Resolve each deployed reference from its loader so both apps find it.
    frameworks = app / 'Contents/Frameworks'
    for binary, commands in native_commands(app):
        edits = []
        for command, value in commands:
            if value.startswith(SYSTEM_PATHS):
                continue
            if command == 'LC_RPATH':
                edits.extend(('-delete_rpath', value))
                continue
            components = PurePosixPath(value).parts
            framework = next((index for index, name in enumerate(components)
                              if name.endswith('.framework')), len(components) - 1)
            bundled = frameworks.joinpath(*components[framework:])
            if not bundled.is_file() or not bundled.resolve().is_relative_to(app):
                raise ValueError(f'Dependency was not deployed: {binary}: {value}')
            reference = '@loader_path/' + os.path.relpath(bundled, binary.parent)
            if reference != value:
                edits.extend(('-change', value, reference))
        if edits:
            binary.chmod(binary.stat().st_mode | stat.S_IWUSR)
            run(['install_name_tool', *edits, binary], capture_output=True)
    run(['codesign', '--force', '--deep', '--sign', '-', app])


def verify_bundle(app):
    """Audit the extracted bundle, including plugins and Qt WebEngine's helper."""
    app = app.resolve()
    binaries = dict(native_commands(app))
    helper = (app / 'Contents/Frameworks/QtWebEngineCore.framework/Versions/Current/Helpers/'
              'QtWebEngineProcess.app/Contents/MacOS/QtWebEngineProcess').resolve(strict=True)
    if helper not in binaries:
        raise ValueError('Qt WebEngine helper is missing its native executable')
    for binary, commands in binaries.items():
        for command, value in commands:
            if value.startswith(SYSTEM_PATHS):
                continue
            if command == 'LC_RPATH' or not value.startswith('@loader_path/'):
                raise ValueError(f'Unexpected loader path in {binary}: {value}')
            target = (binary.parent / value.removeprefix('@loader_path/')).resolve()
            if target not in binaries or not target.is_relative_to(app):
                raise ValueError(f'Unresolved bundled dependency: {binary}: {value}')

    run(['codesign', '--verify', '--deep', '--strict', app])


def verify_zip(archive):
    with zipfile.ZipFile(archive) as zipped:
        members = zipped.infolist()
        if len(members) > MAX_FILES or sum(member.file_size for member in members) > MAX_BYTES:
            raise ValueError('ZIP exceeds extraction limits')
        seen = set()
        for member in members:
            name = safe_name(member.filename.rstrip('/'))
            if PurePosixPath(name).parts[0] != APP_NAME or name.casefold() in seen:
                raise ValueError(f'Unexpected or duplicated ZIP entry: {name}')
            seen.add(name.casefold())
            if stat.S_ISLNK(member.external_attr >> 16):
                target = os.path.normpath(os.path.join(os.path.dirname(name), zipped.read(member).decode()))
                if not target.startswith(APP_NAME + '/'):
                    raise ValueError(f'ZIP link escapes the application: {name}')
        if zipped.testzip():
            raise ValueError('ZIP failed its CRC check')


def smoke(app, work, commit, version, previous_part):
    work.mkdir()
    home = work / 'home'
    home.mkdir()
    env = {key: value for key, value in os.environ.items()
           if not key.startswith(('DYLD_', 'QT_', 'QTWEBENGINE_', 'QML', 'CSF_', 'ZIMA_VERIFY'))}
    env.update(PATH='/usr/bin:/bin:/usr/sbin:/sbin', HOME=str(home), CFFIXED_USER_HOME=str(home))
    (work / 'config.ini').write_text('[Browser]\nHomePage=\n', encoding='utf-8')
    binaries = app / 'Contents/MacOS'
    for name in ('ZIMA-CAD', 'zima-cad-cli'):
        output = run([binaries / name, '--build-info'], cwd=work, env=env,
                     capture_output=True, text=True, timeout=30)
        info = json.loads(output.stdout)
        if (info['commit'], info['version'], info['platform'], info['occt'], info['source_modified']) != (
                commit, version, f'macos-{platform.machine()}', '8.0.1', False):
            raise ValueError(f'Unexpected build identity: {info}')
    def commands(*items):
        args = [binaries / 'zima-cad-cli', '--working-directory', work]
        for item in items:
            args.extend(('--command', item))
        output = run(args, cwd=work, env=env, capture_output=True, text=True, timeout=60)
        records = [json.loads(line) for line in output.stdout.splitlines()]
        if len(records) != len(items) or not all(record['ok'] for record in records):
            raise ValueError(f'CLI smoke failed: {output.stdout}')

    commands('new part MACOS-PACKAGE-CHECK', 'save', 'open MACOS-PACKAGE-CHECK.prtz')
    shutil.copy2(previous_part, work)
    commands(f'open "{previous_part.name}"')
    env.update(QT_QPA_PLATFORM='cocoa', ZIMA_VERIFY_PACKAGE_ONLY='1')
    run([binaries / 'ZIMA-CAD', '--working-directory', work, '--verify-startup'],
        cwd=work, env=env, timeout=180)
    commands('open GUI-PACKAGE-SMOKE.prtz', 'export.step smoke.step')
    if not (work / 'smoke.step').read_bytes().startswith(b'ISO-10303-21;'):
        raise ValueError('Packaged STEP export did not produce a STEP file')


def package(commit, destination):
    commit = git(ROOT, 'rev-parse', '--verify', f'{commit}^{{commit}}').decode().strip()
    version = version_id(git(ROOT, 'show', f'{commit}:VERSION').decode().strip())
    arch = platform.machine()
    name = f'ZIMA-CAD-{version}-macos-{arch}'
    files = (f'{name}.zip', f'{name}-source.tar.gz', f'{name}-SHA256SUMS.txt')
    destination.mkdir(parents=True, exist_ok=True)
    if any((destination / filename).exists() for filename in files):
        raise ValueError(f'Release files already exist in {destination}')

    with tempfile.TemporaryDirectory(prefix='zima-macos-') as temporary:
        stage = Path(temporary)
        source, build = stage / 'source', stage / 'build'
        archive, sources, sums = (stage / filename for filename in files)
        export_source(ROOT, commit, source)
        with tarfile.open(sources, 'w:gz') as tar:
            tar.add(source, arcname=f'ZIMA-CAD-{version}')
        run([source / 'tools/build-macos.sh', f'-DZIMA_SOURCE_COMMIT={commit}'],
            env=dict(os.environ, ZIMA_MACOS_BUILD_DIR=str(build), ZIMA_BUILD_TESTS='OFF'))
        app = build / APP_NAME
        resources = app / 'Contents/Resources'
        shutil.copytree(source / 'config', resources / 'config')
        prepare_factory_config(resources)
        notices = resources / 'licenses'
        notices.mkdir()
        shutil.copy2(source / 'LICENSE', notices / 'ZIMA-CAD.txt')
        occt = brew_prefix('zima-occt')
        shutil.copytree(occt / 'share/opencascade/resources', resources / 'occt')
        for filename in ('LICENSE_LGPL_21.txt', 'OCCT_LGPL_EXCEPTION.txt'):
            shutil.copy2(occt / 'share/zima-occt' / filename, notices)
        for module in ('qtbase', 'qtdeclarative', 'qtmultimedia', 'qtpositioning', 'qtsvg',
                       'qtwebchannel', 'qtwebengine'):
            prefix = brew_prefix(module)
            for notice in (prefix / 'share/qt/sbom').glob('*.spdx'):
                shutil.copy2(notice, notices)
        chromium = brew_prefix('qtwebengine') / 'LICENSE.Chromium'
        if chromium.is_file():
            shutil.copy2(chromium, notices)
        cli = app / 'Contents/MacOS/zima-cad-cli'
        shutil.copy2(build / cli.name, cli)
        deploy_bundle(app.resolve(), cli.resolve(), occt)

        run(['ditto', '-c', '-k', '--norsrc', '--keepParent', app, archive])
        verify_zip(archive)
        extracted = stage / 'Relocated app'
        run(['ditto', '-x', '-k', archive, extracted])
        verify_bundle(extracted / APP_NAME)
        previous_part = source / 'cpp/tests/fixtures/native-v9/HHB-ISO4014-M12x060.prtz'
        smoke(extracted / APP_NAME, stage / 'Smoke work', commit, version, previous_part)
        sums.write_text(''.join(f'{sha(path)}  {path.name}\n' for path in (archive, sources)),
                        encoding='utf-8')
        for path in (archive, sources, sums):
            shutil.move(path, destination / path.name)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--commit', default='HEAD')
    parser.add_argument('--output', type=Path, default=ROOT / '.dist-output/macos')
    arguments = parser.parse_args()
    package(arguments.commit, arguments.output.resolve())
