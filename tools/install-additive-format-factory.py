"""Install a fully verified additive-format stage without touching private files.

Read-only unless --install is supplied. Every source has an immutable Git
recovery entry in the conversion inventory. Native conversion, dependency
loading and actual New Part/Assembly GUI creation must pass before installation.
Command-specific library GUI checks remain a separate pre-commit/release gate.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
KINDS = {'.prtz', '.asmz', '.drwz', '.frmz', '.tblz', '.symz'}


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def read(path):
    return json.loads(path.read_text(encoding='utf-8'))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--native', type=Path, required=True)
    parser.add_argument('--consumer-native', type=Path,
                        help='Consumer checker, if different from the retained converter')
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--gui', type=Path, required=True)
    parser.add_argument('--templates-result', type=Path, required=True)
    parser.add_argument('--install', action='store_true')
    args = parser.parse_args()
    stage = args.stage.resolve()
    assert stage.is_relative_to(ROOT / 'build/verification')
    inventory = read(stage / 'inventory.json')
    conversion = read(stage / 'report.json')
    consumers = read(stage / 'consumer-verification/report.json')
    template_runs = read(args.templates_result)
    assert len(template_runs) == 1
    templates = template_runs[0]
    assert conversion['inventory_sha256'] == sha(stage / 'inventory.json')
    assert conversion['complete'] and not conversion['partial']
    native_hash, cli_hash, gui_hash = sha(args.native), sha(args.cli), sha(args.gui)
    assert consumers['native_sha256'] == native_hash and consumers['cli_sha256'] == cli_hash
    consumer_native_hash = sha(args.consumer_native or args.native)
    assert consumers['consumer_native_sha256'] == consumer_native_hash
    assert consumers['source_and_stage_unchanged']
    assert templates['exit_code'] == 0 and templates['isolated_desktop']
    assert templates['executable_sha256'] == gui_hash
    assert templates['verification_flags'].get('ZIMA_VERIFY_RELATION_TEMPLATES_ONLY') == '1'
    assert Path(templates['factory_directory']).resolve() == stage / 'config'
    for name, digest in templates['template_hashes'].items():
        target = (stage / 'config' / name).resolve()
        assert target.is_relative_to(stage / 'config/templates') and sha(target) == digest
    for name in ('START_PART_mm.prtz', 'START_ASSEMBLY_mm.asmz'):
        assert any(Path(key).name == name for key in templates['template_hashes'])

    excluded = {item['path'] for item in conversion.get('excluded_pre_v9_website_assets', [])}
    assert len(excluded) == len(conversion.get('excluded_pre_v9_website_assets', []))
    originals = {item['path']: item for item in inventory['files']}
    assert len(originals) == len(inventory['files']) and excluded <= originals.keys()
    selected = originals.keys() - excluded
    assert selected == conversion['assets'].keys()
    consumer_rows = {row['path']: row for row in consumers['assets']}
    assert selected == consumer_rows.keys() and len(consumer_rows) == len(consumers['assets'])
    assert consumers['total'] == consumers['passed'] == conversion['selected'] == len(selected)
    rows = []
    for name, original in originals.items():
        relative = Path(name)
        source, target = (stage / relative).resolve(), (ROOT / relative).resolve()
        assert not relative.is_absolute() and '..' not in relative.parts
        assert name.startswith(('config/', 'www/0300-documentation/')) and relative.suffix in KINDS
        assert source.is_relative_to(stage) and target.is_relative_to(ROOT)
        assert sha(target) == original['sha256'], 'Working source changed: ' + name
        if name in excluded:
            assert name.startswith('www/') and relative.suffix == '.prtz'
            continue
        proof, consumer = conversion['assets'][name], consumer_rows[name]
        assert proof['ok'] and proof['native_sha256'] == native_hash
        assert proof['source_sha256'] == original['sha256'] and sha(source) == proof['output_sha256']
        assert consumer['ok'] and consumer['native_dependency_load']
        rows.append(dict(path=name, source_sha256=original['sha256'], output_sha256=proof['output_sha256']))
    receipt = dict(source_commit=inventory['source_commit'], native_sha256=native_hash,
        consumer_native_sha256=consumer_native_hash,
        cli_sha256=cli_hash, gui_sha256=gui_hash, inventory_sha256=sha(stage / 'inventory.json'),
        conversion_report_sha256=sha(stage / 'report.json'),
        consumer_report_sha256=sha(stage / 'consumer-verification/report.json'),
        template_result_sha256=sha(args.templates_result), excluded=sorted(excluded), assets=rows)
    if not args.install:
        print(json.dumps(dict(validated=len(rows), excluded=len(excluded), installed=False)))
        return
    intent = stage / 'installation-intent.json'
    assert not intent.exists(), 'Installation already started; inspect its receipt and working hashes first'
    intent.write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    for row in rows:
        source, target = stage / row['path'], ROOT / row['path']
        assert sha(target) == row['source_sha256'], 'Working source changed during installation'
        temporary = target.with_name('.' + target.name + '.additive-format.tmp')
        assert not temporary.exists()
        shutil.copyfile(source, temporary)
        assert sha(temporary) == row['output_sha256']
        temporary.replace(target)
    for row in rows:
        assert sha(ROOT / row['path']) == row['output_sha256']
    for name in excluded:
        assert sha(ROOT / name) == originals[name]['sha256']
    receipt['installed'] = True
    (stage / 'installation.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(dict(installed=len(rows), excluded=len(excluded), git_staged=False)))


if __name__ == '__main__':
    main()
