"""Convert the approved native factory inventory into a separate verified stage.

Part assets use native recalculation and comparison against their saved geometry.
Drawing preparation converts embedded documents; native save/readback is checked
here, while regenerated views and dimension references require the separate
factory Drawing gate. This script never installs assets or edits user projects.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]
ASSET_ROOTS = ('config', 'cpp/tests/fixtures', 'www/0300-documentation')


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--native', type=Path, required=True)
    parser.add_argument('--inventory', type=Path, required=True)
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--kind', choices=('parts', 'drawings', 'all'), default='all')
    parser.add_argument('--only', action='append')
    args = parser.parse_args()
    native, stage = args.native.resolve(), args.stage.resolve()
    if not stage.is_relative_to(ROOT / 'build' / 'verification'):
        raise ValueError('The conversion stage must be inside build/verification')
    inventory = json.loads(args.inventory.read_text(encoding='utf-8'))
    files = inventory['files']
    if len({item['path'] for item in files}) != len(files):
        raise ValueError('Duplicate factory inventory paths')
    selected = [item for item in files if
                (args.kind == 'all' or (Path(item['path']).suffix == '.drwz') ==
                 (args.kind == 'drawings')) and
                (not args.only or item['path'] in args.only)]
    if not selected or (args.only and len(selected) != len(args.only)):
        raise ValueError('Requested assets are missing from the inventory')
    selected.sort(key=lambda item: (not item['path'].startswith('config/templates/'),
                                   '/01-FORM/' not in item['path'], item['path']))
    runtime_hash = sha(native)
    stage.mkdir(parents=True, exist_ok=True)
    report_path = stage / 'conversion-report.json'
    report = json.loads(report_path.read_text(encoding='utf-8')) if report_path.exists() else {
        'inventory_sha256': sha(args.inventory), 'assets': {}}
    if report['inventory_sha256'] != sha(args.inventory):
        raise ValueError('Conversion inventory changed since the stage was created')

    def publish():
        temporary = report_path.with_suffix('.tmp')
        temporary.write_text(json.dumps(report, indent=2), encoding='utf-8')
        temporary.replace(report_path)

    verified_backups = set()
    started = time.monotonic()
    completed = 0
    for item in selected:
        relative = Path(item['path'])
        source, output = (ROOT / relative).resolve(), (stage / relative).resolve()
        if not any(source.is_relative_to(ROOT / name) and output.is_relative_to(stage / name)
                   for name in ASSET_ROOTS):
            raise ValueError('An inventory path escapes the approved repository asset roots')
        if sha(source) != item['sha256']:
            raise ValueError('Factory source changed: ' + item['path'])
        backup = Path(item['backup'])
        if backup not in verified_backups:
            if sha(backup) != item['sha256']:
                raise ValueError('Recovery backup is invalid: ' + item['path'])
            verified_backups.add(backup)
        previous = report['assets'].get(item['path'])
        if previous and previous.get('ok') and previous['native_sha256'] == runtime_hash:
            if not output.is_file() or sha(output) != previous['output_sha256']:
                raise ValueError('Verified stage output changed: ' + item['path'])
            completed += 1
            continue
        # Failed attempts are retained for diagnosis. A caller chooses a new
        # stage after correcting the native conversion implementation.
        if output.exists():
            raise ValueError('Unverified output already exists: ' + str(output))
        output.parent.mkdir(parents=True, exist_ok=True)
        evidence = stage / 'evidence' / relative
        evidence.parent.mkdir(parents=True, exist_ok=True)
        native_report = evidence.with_suffix(evidence.suffix + '.json')
        log_path = evidence.with_suffix(evidence.suffix + '.log')
        row = {'source_sha256': item['sha256'], 'native_sha256': runtime_hash,
               'ok': False, 'native_readback_exact': False}
        began = time.monotonic()
        try:
            commands = []
            if relative.suffix == '.drwz':
                prepared = stage / 'prepared' / relative
                if prepared.exists():
                    # Preserve an interrupted preparation for diagnosis and
                    # restart from the unchanged inventoried source.
                    prepared = stage / ('prepared-retry-' + str(time.time_ns())) / relative
                commands.append([str(native), '--prepare-exact-surface-verification-document',
                                 str(source), str(prepared), str(native_report)])
                commands.append([str(native), '--rewrite-native-asset', str(prepared),
                                 str(output), str(native_report)])
                row['drawing_regeneration_pending'] = True
            else:
                commands.append([str(native), '--upgrade-angular-native-asset',
                                 str(source), str(output), str(native_report)])
            with log_path.open('wb') as log:
                for command in commands:
                    result = subprocess.run(command, cwd=ROOT, stdout=log,
                                            stderr=subprocess.STDOUT, timeout=600)
                    if result.returncode:
                        raise RuntimeError('Native conversion exited ' + str(result.returncode))
            proof = json.loads(native_report.read_text(encoding='utf-8'))
            if not proof.get('native_readback_exact'):
                raise ValueError('Native readback proof is missing')
            if sha(source) != item['sha256']:
                raise ValueError('Native conversion modified its source')
            row.update(proof)
            row.update(ok=True, output_sha256=sha(output), output_bytes=output.stat().st_size)
        except Exception as error:
            row['error'] = str(error)
            row['log'] = str(log_path)
        row['seconds'] = round(time.monotonic() - began, 6)
        report['assets'][item['path']] = row
        publish()
        if not row['ok']:
            print(json.dumps({'failed': item['path'], **row}), flush=True)
            raise SystemExit(1)
        completed += 1
        if completed % 25 == 0 or completed == len(selected):
            print(f'Verified {completed}/{len(selected)} assets in {time.monotonic()-started:.1f} s', flush=True)
    print(json.dumps({'selected': len(selected), 'verified': completed,
                      'stage': str(stage), 'installed': False}), flush=True)


if __name__ == '__main__':
    main()
