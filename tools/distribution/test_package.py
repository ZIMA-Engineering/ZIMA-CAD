"""Source provenance and archive rejection tests; no signing credentials needed."""
import hashlib
import json
import os
from pathlib import Path
import tempfile
import subprocess
import shutil
import unittest
from unittest.mock import patch
import zipfile
import package


class FactoryStagingTests(unittest.TestCase):
    def test_portable_guides_use_committed_pages_and_original_screenshots(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            repo = root / 'repo'
            subprocess.run(['git', 'init', '-q', str(repo)], check=True)
            page = '0300-documentation/feature/0000-index/index_he.html'
            image = '0300-documentation/images/he/feature.png'
            original = repo / 'www' / page
            original.parent.mkdir(parents=True)
            original.write_bytes(b'published guide')
            subprocess.run(['git', 'add', '.'], cwd=repo, check=True)
            subprocess.run(['git', '-c', 'user.email=test@example.invalid', '-c', 'user.name=Test',
                            'commit', '-qm', 'guide fixture'], cwd=repo, check=True)
            commit = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=repo).decode().strip()
            original.write_bytes(b'uncommitted edit')
            source = root / 'source'
            shot = source / 'doc/guides/images/he/feature.png'
            shot.parent.mkdir(parents=True)
            shot.write_bytes(b'capture')
            manifest = source / 'www/_source/outputs.json'
            manifest.parent.mkdir(parents=True)
            hashes = {page: hashlib.sha256(b'published guide').hexdigest(),
                      image: hashlib.sha256(shot.read_bytes()).hexdigest()}
            manifest.write_text(json.dumps(hashes), encoding='utf-8')
            runtime = root / 'runtime'
            package.copy_public_site(source, runtime, repo=repo, commit=commit)
            self.assertEqual((runtime / 'www' / page).read_bytes(), b'published guide')
            self.assertEqual((runtime / 'www' / image).read_bytes(), shot.read_bytes())
            hashes[page] = '0' * 64
            manifest.write_text(json.dumps(hashes), encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'Stale committed guide'):
                package.copy_public_site(source, runtime, repo=repo, commit=commit)

    def test_temporary_part_links_and_private_settings(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source, runtime = root / 'source', root / 'runtime'
            source.mkdir()
            (source / 'part.prtz').write_bytes(b'body')
            (source / 'config.ini').write_bytes(b'original')
            shutil.copytree(source, runtime, copy_function=package.stage_factory_file)
            (runtime / 'config.ini').write_bytes(b'private')
            self.assertEqual((source / 'config.ini').read_bytes(), b'original')
            with patch.object(package.os, 'link', side_effect=OSError) as link:
                package.stage_factory_file(source / 'part.prtz', runtime / 'copy.prtz')
                link.assert_called_once()
            self.assertFalse((runtime / 'copy.prtz').samefile(source / 'part.prtz'))
            with zipfile.ZipFile(root / 'test.zip', 'w') as archive:
                for path in (source, runtime):
                    archive.write(path / 'part.prtz', path.name + '/part.prtz')
            shutil.rmtree(source)
            with zipfile.ZipFile(root / 'test.zip') as archive:
                for name in ('source', 'runtime'):
                    self.assertEqual(archive.read(name + '/part.prtz'), b'body')
            self.assertEqual((runtime / 'copy.prtz').read_bytes(), b'body')


class SolidWorksReaderTests(unittest.TestCase):
    def test_verify_deployed_reader(self):
        with tempfile.TemporaryDirectory() as tmp:
            runtime = Path(tmp)
            notices = runtime / 'licenses'
            notices.mkdir()
            env = {'PATH': str(runtime)}
            with patch.object(package, 'run') as invoke:
                with self.assertRaises(FileNotFoundError):
                    package.verify_solidworks_reader(runtime, env)
                (notices / 'OpenSWX.txt').write_text('MIT')
                (notices / 'pugixml.txt').touch()
                with self.assertRaises(ValueError):
                    package.verify_solidworks_reader(runtime, env)
                invoke.assert_not_called()
                (notices / 'pugixml.txt').write_text('MIT')
                invoke.return_value = subprocess.CompletedProcess([], 0, b'', b'Bad usage')
                with self.assertRaises(ValueError):
                    package.verify_solidworks_reader(runtime, env)
                invoke.return_value = subprocess.CompletedProcess([], 0, b'', b'Usage: swx2step [options]')
                package.verify_solidworks_reader(runtime, env)
                self.assertEqual(invoke.call_args.args[0], [runtime / 'swx2step.exe', '--help'])
                self.assertEqual(invoke.call_args.kwargs['env'], env)


class PortableWebsiteTests(unittest.TestCase):
    def test_only_catalogue_recordings_are_remote(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            web = root / 'www'
            runtime = root / 'app'
            page = '0250-videos/0000-index/index_cs.html'
            video = '0250-videos/media/cam.mp4'
            poster = '0250-videos/media/cam.poster.webp'
            gallery = '0200-gallery/images/demo.mp4'
            local = {page: b'<video preload="none" src="../media/cam.mp4" poster="../media/cam.poster.webp">',
                     poster: b'preview', gallery: b'offline'}
            for name, data in local.items():
                target = web / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(data)
            manifest = {k: hashlib.sha256(v).hexdigest() for k, v in {**local, video: b'cam'}.items()}
            (web / '_source').mkdir()
            (web / '_source/outputs.json').write_text(json.dumps(manifest), encoding='utf-8')
            package.copy_public_site(root, runtime)
            self.assertEqual((web / page).read_bytes(), local[page])
            self.assertIn(b'preload="none" src="https://zima-cad.org/0250-videos/media/cam.mp4"',
                          (runtime / 'www' / page).read_bytes())
            self.assertFalse((runtime / 'www' / video).exists())
            for name in (poster, gallery):
                self.assertEqual((runtime / 'www' / name).read_bytes(), local[name])
            (web / video).write_bytes(b'wrong')
            with self.assertRaises(ValueError):
                package.copy_public_site(root, runtime)
            (web / video).write_bytes(b'cam')
            (web / poster).write_bytes(b'changed')
            with self.assertRaises(ValueError):
                package.copy_public_site(root, runtime)


class CandidateCleanupTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.stage = Path(temp.name) / 'stage'
        self.output = Path(temp.name) / 'output'
        self.archive = self.output / 'ZIMA-CAD-2026121803.zip'
        self.report = self.archive.with_suffix('.validation.json')
        for folder in ('b', 's', 'p-previous', 't-other', 'Projects'):
            path = self.stage / folder
            path.mkdir(parents=True)
            (path / 'keep').write_bytes(b'preserve')
        self.before = package.inventory(self.stage)

    def tearDown(self):
        self.assertEqual(package.inventory(self.stage), self.before)

    def assemble(self, root):
        self.assembly = root
        root.mkdir()
        (root / 'LICENSE').write_bytes(b'fixture')
        package.write_json(root / 'checksums.json', package.inventory(root))

    def build(self, platform='windows', extra=None):
        package.build_candidate(self.stage, self.output, '2026121803', 'a'*40, platform,
                                {'tested': True}, self.assemble, extra)

    def test_scoped_copies_and_reusable_archive(self):
        def smoke(root, version):
            self.assertFalse(self.assembly.exists())
            self.assertEqual((root / 'LICENSE').read_bytes(), b'fixture')
            (root / 'Projects').mkdir()
            return {}

        with patch.object(package, 'smoke', side_effect=smoke):
            self.build('linux', lambda root: {'fem_ui': (root / 'Projects').exists()})
        report = json.loads(self.report.read_bytes())
        self.assertTrue(report['fem_ui'])
        self.assertEqual((report['linux_smoke'], report['windows_smoke']), ('passed', 'not-run'))
        with package.temporary_package(self.archive, self.stage) as (root, digest):
            self.assertEqual(report['sha256'], digest)
            self.assertFalse((root / 'Projects').exists())
        self.assertFalse(root.exists())
        with self.assertRaisesRegex(ValueError, 'already exists'):
            self.build()
        self.assertEqual(package.sha(self.archive), digest)
        self.assertEqual(json.loads(self.report.read_bytes()), report)

    def test_failed_checks_leave_no_test_installations(self):
        def partial_extract(archive, destination):
            destination.mkdir()
            (destination / 'partial').touch()
            raise OSError('disk full')

        with patch.object(package, 'validate_archive', side_effect=partial_extract):
            with self.assertRaisesRegex(OSError, 'disk full'):
                self.build()
        with patch.object(package, 'smoke', side_effect=ValueError('bad smoke')):
            with self.assertRaisesRegex(ValueError, 'bad smoke'):
                self.build()
        self.assertFalse(self.archive.exists() or self.report.exists())


class PackageTests(unittest.TestCase):
    def test_sheet_branch_release_gate_rejects_missing_and_failed_cases(self):
        names = ['zima_cpp_sheet_branch_' + case for case in (
            'separated', 'point-contact', 'edge-contact', 'face-contact', 'overlap', 'contained', 'common-parent', 'line-bend', 'gui')]
        names += ['zima_cpp_sheet_exchange_tests', 'zima_cpp_sheet_transition_command_tests',
                  'zima_cpp_bend_end_constraints_contract', 'zima_cpp_sheet_boundary_skeleton_contract',
                  'zima_cpp_sheet_transform_tests', 'zima_cpp_sheet_transform_ui_contract',
                  'zima_cpp_bend_downstream_material_contract', 'zima_cpp_bend_downstream_material_ui_contract']
        with tempfile.TemporaryDirectory() as temp:
            stage = Path(temp)
            for registered in ([], names[:-1]):
                inventory = subprocess.CompletedProcess([], 0,
                    json.dumps({'tests': [{'name': name} for name in registered]}).encode())
                with patch.object(package, 'run', return_value=inventory) as execute:
                    with self.assertRaisesRegex(ValueError, 'Mandatory sheet branch tests are missing'):
                        package.sheet_branch_gate('ctest', stage, stage, {})
                    self.assertEqual(execute.call_count, 1)
            inventory = subprocess.CompletedProcess([], 0,
                json.dumps({'tests': [{'name': name} for name in names]}).encode())
            failure = subprocess.CalledProcessError(8, ['ctest'], output=b'overlap regression failed')
            with patch.object(package, 'run', side_effect=[inventory, failure]):
                with self.assertRaises(subprocess.CalledProcessError):
                    package.sheet_branch_gate('ctest', stage, stage, {})
                self.assertEqual((stage / 'sheet-branch-tests.log').read_bytes(), failure.stdout)
            success = subprocess.CompletedProcess([], 0, b'all mandatory cases passed')
            with patch.object(package, 'run', side_effect=[inventory, success]):
                accepted = package.sheet_branch_gate('ctest', stage, stage, {})
                self.assertEqual(accepted['tests'], sorted(names))
                self.assertEqual(accepted['log_sha256'], package.sha(stage / 'sheet-branch-tests.log'))

    def test_msvc_include_prefix_preserves_utf8(self):
        for prefix in ('Note: including file: ', 'Poznámka: Včetně souboru: '):
            stream=('prefix.cpp\n'+prefix+'C:\\probe\\prefix.hpp\n').encode('utf-8')
            self.assertEqual(package.msvc_include_prefix(stream),prefix)
        with self.assertRaises(ValueError):package.msvc_include_prefix(b'no include output')

    def test_webengine_closure_uses_one_sdk_and_includes_helper(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp); sdk=root/'sdk'; installed=root/'installed'; redist=root/'crt'
            redist.mkdir(); (installed/'bin').mkdir(parents=True)
            (installed/'bin/Qt6Core.dll').write_bytes(b'foreign-kit')
            files=['bin/QtWebEngineProcess.exe','bin/Qt6Core.dll','bin/Qt6WebEngineCore.dll',
                   'bin/Qt6Multimedia.dll','bin/avcodec-61.dll','bin/avutil-59.dll',
                   'resources/qtwebengine_resources.pak','resources/qtwebengine_resources.debug.pak',
                   'translations/qtwebengine_locales/en-US.pak',
                   'plugins/platforms/qwindows.dll','plugins/platforms/qoffscreen.dll',
                   'plugins/imageformats/qjpeg.dll','plugins/imageformats/qsvg.dll',
                   'plugins/multimedia/ffmpegmediaplugin.dll',
                   'plugins/styles/qmodernwindowsstyle.dll','plugins/tls/qschannelbackend.dll']
            for name in files:
                path=sdk/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(b'selected-kit')
            inspected=[]
            def imports(arguments, **kwargs):
                binary=Path(arguments[-1]);inspected.append(binary.name)
                dependencies={'QtWebEngineProcess.exe':'Qt6WebEngineCore.dll','Qt6WebEngineCore.dll':'Qt6Core.dll',
                              'ffmpegmediaplugin.dll':'Qt6Multimedia.dll\n    avcodec-61.dll',
                              'Qt6Multimedia.dll':'Qt6Core.dll','avcodec-61.dll':'avutil-59.dll'}
                return subprocess.CompletedProcess(arguments,0,('    '+dependencies.get(binary.name,'')+'\n').encode())
            with patch.dict(os.environ,{'SystemRoot':str(root/'windows')}),patch.object(package,'run',side_effect=imports):
                runtime=root/'runtime';runtime.mkdir()
                package.deploy_dependencies(runtime,installed,redist,'dumpbin',sdk)
                self.assertIn('QtWebEngineProcess.exe',inspected)
                self.assertEqual((runtime/'Qt6Core.dll').read_bytes(),b'selected-kit')
                for library in ('Qt6Multimedia.dll','avcodec-61.dll','avutil-59.dll'):
                    self.assertIn(library,inspected)
                    self.assertEqual((runtime/library).read_bytes(),b'selected-kit')
                self.assertTrue((runtime/'resources/qt/resources/qtwebengine_resources.pak').is_file())
                self.assertFalse((runtime/'resources/qt/resources/qtwebengine_resources.debug.pak').exists())
                (sdk/'bin/Qt6Core.dll').unlink()
                rejected=root/'rejected';rejected.mkdir()
                with self.assertRaisesRegex(ValueError,'escapes selected SDK'):
                    package.deploy_dependencies(rejected,installed,redist,'dumpbin',sdk)

    def test_native_factory_assets_include_future_libraries_and_exclude_backups(self):
        with tempfile.TemporaryDirectory() as temp:
            runtime = Path(temp)
            expected = ('config/templates/START_PART_mm.prtz',
                        'config/lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM/CornerGusset90.prtz',
                        'config/lib/future/NEW-FEATURE.PRTZ',
                        'config/symbols/example.symz', 'config/formats/example.tblz',
                        'config/lib/01-ZIMA-CAD/03-CAM/Tools/Milling/example.toolz')
            for name in (*expected, 'config/lib/private.prtz.1', 'config/readme.txt'):
                path = runtime / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text('fixture', encoding='utf-8')
            self.assertEqual({p.relative_to(runtime).as_posix() for p in package.native_factory_assets(runtime)},
                             set(expected))

    @unittest.skipUnless(os.name == 'nt', 'Windows environment contract')
    def test_clean_environment(self):
        runtime = Path('C:/candidate/windows/2026091501')
        environment = package.clean_environment(runtime)
        self.assertEqual(environment['PATH'].split(os.pathsep)[0], str(runtime))
        self.assertIn(str(Path(os.environ['SystemRoot']) / 'System32'), environment['PATH'])
        self.assertFalse(any(k.upper().startswith(('QT_', 'QML', 'CSF_')) for k in environment))

    def test_factory_settings_remove_build_host_paths(self):
        with tempfile.TemporaryDirectory() as temp:
            runtime = Path(temp)
            (runtime / 'config').mkdir()
            config = runtime / 'config/config.ini'
            config.write_text(
                '[Application]\nLanguage=cs\n'
                '[AI]\n'
                'CodexExecutableWindows=C:/Users/builder/AppData/Local/OpenAI/Codex/codex.exe\n'
                'CodexExecutableLinux=/home/builder/.local/bin/codex\n'
                'Model=\n'
                '[Paths]\nTemplates=templates\nWorkingDirectory=C:/build/private\n'
                '[Other]\nWorkingDirectory=keep\n', encoding='utf-8')
            package.prepare_factory_config(runtime)
            self.assertEqual(config.read_text(encoding='utf-8'),
                '[Application]\nLanguage=en\n'
                '[AI]\nCodexExecutableWindows=\nCodexExecutableLinux=\nModel=\n'
                '[Paths]\nTemplates=templates\nWorkingDirectory=~\n'
                '[Other]\nWorkingDirectory=keep\n')

    def test_factory_settings_reject_storage_pairings(self):
        with tempfile.TemporaryDirectory() as temp:
            runtime = Path(temp)
            (runtime / 'config').mkdir()
            config = runtime / 'config/config.ini'
            for key, entry in [('Identities', {'id': 'private'}),
                               ('Sources', {'id': 'src', 'identity': 'private'}),
                               ('Sources', {'id': 'src', 'storage': True})]:
                encoded = json.dumps(json.dumps([entry]))
                config.write_text('[Paths]\nWorkingDirectory=~\n[FileManager]\n'
                                  + key + '=' + encoded + '\n', encoding='utf-8')
                with self.assertRaisesRegex(ValueError, 'STORAGE'):
                    package.prepare_factory_config(runtime)

    def test_factory_settings_reject_backup_targets(self):
        with tempfile.TemporaryDirectory() as temp:
            runtime = Path(temp)
            (runtime / 'config').mkdir()
            config = runtime / 'config/config.ini'
            encoded = json.dumps(json.dumps([{'name': 'private', 'type': 'disk'}]))
            config.write_text('[Paths]\nWorkingDirectory=~\n[FileManager]\nBackupTargets=' + encoded + '\n',
                              encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'Personal backup targets'):
                package.prepare_factory_config(runtime)

    def test_build_ids(self):
        self.assertEqual(package.version_id('2024022901'), '2024022901')
        for value in ('2026022901', '2026091500', '../2026091501', '20260915', '2026130101'):
            with self.subTest(value=value), self.assertRaises(ValueError): package.version_id(value)

    def test_unsafe_names(self):
        for value in ('/abs', '../file', 'folder/../file', 'C:/file', 'a\\b', 'a/NUL.txt',
                      'con', 'x/COM¹', 'x/a.', 'x/a ', 'a' * (package.MAX_MEMBER + 1)):
            with self.subTest(value=value), self.assertRaises(ValueError): package.safe_name(value)

    def test_export_uses_committed_bytes(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); repo = root / 'repo'; repo.mkdir()
            package.git(repo, 'init', '-q')
            package.git(repo, 'config', 'user.name', 'Packaging test')
            package.git(repo, 'config', 'user.email', 'test@example.invalid')
            (repo / 'tracked.txt').write_text('committed', encoding='utf-8')
            payload = bytes(range(256)) * 8193
            (repo / 'payload.bin').write_bytes(payload)
            resources = ('config/localization/ru.qt.json', 'config/formats/ZE-TITLE-BLOCK.tblz',
                         'config/formats/ZIMA-Engineering.svg', 'config/materials/01_steels/structural/S235JR.matz')
            for name in resources:
                target = repo / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_text('committed resource', encoding='utf-8')
            package.git(repo, 'add', 'tracked.txt', 'payload.bin', 'config'); package.git(repo, 'commit', '-qm', 'fixture')
            (repo / 'tracked.txt').write_text('dirty', encoding='utf-8')
            (repo / 'private.txt').write_text('not source', encoding='utf-8')
            with patch.object(package.tempfile, 'TemporaryFile', side_effect=AssertionError('Export must stream without a temporary TAR')):
                package.export_source(repo, 'HEAD', root / 'export')
            self.assertEqual((root / 'export/tracked.txt').read_text(), 'committed')
            self.assertEqual((root / 'export/payload.bin').read_bytes(), payload)
            self.assertFalse((root / 'export/private.txt').exists())
            for name in resources:
                self.assertEqual((root / 'export' / name).read_text(), 'committed resource')

    def test_archive_hash_and_extraction(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); content = root / 'content'; content.mkdir()
            (content / 'file.txt').write_text('verified', encoding='utf-8')
            checksums = package.inventory(content); archive = root / 'good.zip'
            with zipfile.ZipFile(archive, 'w') as zipped:
                zipped.write(content / 'file.txt', 'ZIMA-CAD/file.txt')
                zipped.writestr('ZIMA-CAD/checksums.json', json.dumps(checksums))
            package.validate_archive(archive, root / 'extracted')
            self.assertEqual((root / 'extracted/ZIMA-CAD/file.txt').read_text(), 'verified')
            with self.assertRaises(ValueError): package.validate_archive(archive, root / 'extracted')
            for bad_name, bad_bytes in [('ZIMA-CAD/file.txt', b'changed'), ('ZIMA-CAD/../escape.txt', b'x')]:
                bad = root / 'bad.zip'
                with zipfile.ZipFile(bad, 'w') as zipped:
                    zipped.writestr(bad_name, bad_bytes)
                    zipped.writestr('ZIMA-CAD/checksums.json', json.dumps(checksums))
                with self.assertRaises(ValueError): package.validate_archive(bad)

    @unittest.skipIf(os.name == 'nt', 'Unix permissions contract')
    def test_linux_executable_modes_and_environment(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); content = root / 'content'; content.mkdir()
            launcher = content / 'ZIMA-CAD.sh'
            launcher.write_text('#!/bin/sh\nexit 0\n')
            launcher.chmod(0o755)
            (content / 'data.txt').write_text('read only data')
            archive = root / 'linux.zip'
            with zipfile.ZipFile(archive, 'w') as zipped:
                for path in content.iterdir(): zipped.write(path, 'ZIMA-CAD/' + path.name)
                zipped.writestr('ZIMA-CAD/checksums.json', package.canonical(package.inventory(content)))
            package.validate_archive(archive, root / 'extract')
            self.assertEqual((root / 'extract/ZIMA-CAD/ZIMA-CAD.sh').stat().st_mode & 0o777, 0o755)
            self.assertEqual((root / 'extract/ZIMA-CAD/data.txt').stat().st_mode & 0o777, 0o644)
            environment = package.clean_environment(root / 'runtime')
            self.assertEqual(environment['PATH'], '/usr/bin:/bin')
            self.assertEqual(environment['LD_LIBRARY_PATH'], str(root / 'runtime/lib'))
            self.assertNotIn('LD_PRELOAD', environment)

    @unittest.skipIf(os.name == 'nt', 'Linux shell launcher')
    def test_linux_recovery_preserves_cli_output_and_user_data(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp) / 'installation with spaces'; root.mkdir()
            version = '2026091701'; runtime = root / 'linux' / version
            (runtime / 'bin').mkdir(parents=True)
            (runtime / 'build.ini').write_text(f'[build]\nproduct=ZIMA-CAD\nversion={version}\n')
            (root / 'launcher.ini').write_text(f'[launcher]\nlinux={version}\nlinux_custom=false\n')
            (root / 'release-info').mkdir()
            (root / 'release-info' / f'linux-x86_64-{version}.json').write_text('{}')
            launcher = root / 'ZIMA-CAD.sh'
            shutil.copy2(package.ROOT / 'tools/distribution/launcher-linux.sh', launcher)
            launcher.chmod(0o755)
            helper = runtime / 'bin/zima-cad-update'
            helper.write_text("#!/bin/sh\necho '{\"status\":\"recovered\"}'\n")
            helper.chmod(0o755)
            cli = runtime / 'bin/zima-cad-cli'
            cli.write_text('#!/bin/sh\ncat\n'); cli.chmod(0o755)
            (root / 'config').mkdir(); settings = root / 'config/config.ini'
            settings.write_text('[User]\nKeep=true\n')
            reply = subprocess.run([launcher, '-CLI', '--'], input=b'command\n', capture_output=True, check=True)
            self.assertEqual(reply.stdout, b'command\n')
            self.assertEqual(settings.read_text(), '[User]\nKeep=true\n')
            helper.write_text('#!/bin/sh\necho recovery-failed\nexit 1\n')
            reply = subprocess.run([launcher, '-CLI', '--'], input=b'command\n', capture_output=True)
            self.assertNotEqual(reply.returncode, 0)
            self.assertEqual(reply.stdout, b'')
            self.assertIn(b'recovery-failed', reply.stderr)

    def test_reuse_build_preserves_source_and_rejects_changes(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp); repo = root / 'repo'; repo.mkdir()
            package.git(repo, 'init', '-q'); package.git(repo, 'config', 'user.name', 'Packaging test')
            package.git(repo, 'config', 'user.email', 'test@example.invalid')
            for name in ('change.txt', 'stable.txt'): (repo / name).write_text('old', encoding='utf-8')
            package.git(repo, 'add', '.'); package.git(repo, 'commit', '-qm', 'old')
            previous = package.git(repo, 'rev-parse', 'HEAD').decode().strip()
            source = root / 'source'; package.export_source(repo, previous, source)
            stamp = (source / 'stable.txt').stat().st_mtime_ns
            (repo / 'change.txt').write_text('new', encoding='utf-8')
            package.git(repo, 'add', '.'); package.git(repo, 'commit', '-qm', 'new')
            current = package.git(repo, 'rev-parse', 'HEAD').decode().strip()
            export = package.export_source
            temporary_exports = []
            def export_one_at_a_time(repo, revision, destination):
                self.assertFalse(any(path.exists() for path in temporary_exports),
                                 'Only one temporary source export may occupy disk')
                temporary_exports.append(destination)
                export(repo, revision, destination)
            def fail_incoming(repo, revision, destination):
                if revision == current:
                    raise OSError('Simulated full disk')
                export_one_at_a_time(repo, revision, destination)
            before = package.inventory(source)
            with patch.object(package, 'export_source', side_effect=fail_incoming):
                with self.assertRaisesRegex(OSError, 'full disk'):
                    package.refresh_source(repo, previous, current, source, root)
            self.assertEqual(package.inventory(source), before)
            with patch.object(package, 'export_source', side_effect=export_one_at_a_time):
                package.refresh_source(repo, previous, current, source, root)
            self.assertFalse(any(path.exists() for path in temporary_exports))
            self.assertEqual((source / 'change.txt').read_text(), 'new')
            self.assertEqual((source / 'stable.txt').stat().st_mtime_ns, stamp)
            (source / 'unknown.txt').write_text('preserve', encoding='utf-8')
            with self.assertRaises(ValueError): package.refresh_source(repo, current, current, source, root)
            self.assertEqual((source / 'unknown.txt').read_text(), 'preserve')

    def test_private_browser_data_rejected_in_source_runtime_and_zip(self):
        for prefix in ('ZIMA-CAD', 'ZIMA-CAD/windows/2026101209', 'ZIMA-CAD/source/2026101209'):
            for private in ('config/www/profile/Cookies', 'config/WWW/credentials.ini',
                            'config/windows/www/cache/data', 'config/linux/www/bookmarks.json'):
                with self.assertRaisesRegex(ValueError, 'Private browser user data'):
                    package.safe_name(prefix + '/' + private)
        package.safe_name('ZIMA-CAD/source/2026101209/cpp/browser/credentials.cpp')
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);private=root/'config/www/profile';private.mkdir(parents=True)
            (private/'Cookies').write_bytes(b'synthetic-private-fixture')
            with self.assertRaisesRegex(ValueError, 'Private browser user data'):
                package.inventory(root)
            archive=root/'private.zip'
            with zipfile.ZipFile(archive, 'w') as zipped:
                zipped.writestr('ZIMA-CAD/config/www/credentials.ini', 'synthetic-private-fixture')
            with self.assertRaisesRegex(ValueError, 'Private browser user data'):
                package.validate_archive(archive)

    def test_tracked_private_browser_data_blocks_source_export(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);repo=root/'repo';repo.mkdir()
            package.git(repo,'init','-q');package.git(repo,'config','user.name','Packaging test')
            package.git(repo,'config','user.email','test@example.invalid')
            private=repo/'config/www';private.mkdir(parents=True)
            (private/'credentials.ini').write_text('synthetic-private-fixture',encoding='utf-8')
            package.git(repo,'add','.');package.git(repo,'commit','-qm','private fixture')
            with self.assertRaisesRegex(ValueError,'Private browser user data'):
                package.export_source(repo,'HEAD',root/'source')

    def test_case_collision(self):
        with tempfile.TemporaryDirectory() as temp:
            archive = Path(temp) / 'duplicate.zip'
            with zipfile.ZipFile(archive, 'w') as zipped:
                zipped.writestr('ZIMA-CAD/A.txt', 'a'); zipped.writestr('ZIMA-CAD/a.txt', 'b')
            with self.assertRaises(ValueError): package.validate_archive(archive)

if __name__ == '__main__': unittest.main()
