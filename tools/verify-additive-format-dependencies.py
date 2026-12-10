"""Verify native consumers of a complete additive-format factory stage.

Original assets and the verified stage remain read-only. Drawing regeneration
compares original sources with converted sources using the existing native
reference/annotation checker. This is native integration, not GUI verification.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--native', type=Path, required=True)
    parser.add_argument('--conversion-native', type=Path,
                        help='Retained converter binary when only the consumer audit has changed')
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--jobs', type=int, default=2, choices=(1, 2, 3, 4))
    args = parser.parse_args()
    stage, native, cli = args.stage.resolve(), args.native.resolve(), args.cli.resolve()
    assert stage.is_relative_to(ROOT / 'build/verification')
    report = json.loads((stage / 'report.json').read_text(encoding='utf-8'))
    inventory = json.loads((stage / 'inventory.json').read_text(encoding='utf-8'))
    assert report['complete'] and not report['partial']
    excluded = {item['path'] for item in report.get('excluded_pre_v9_website_assets', [])}
    assets = [item for item in inventory['files'] if item['path'] not in excluded]
    assert len(assets) == report['selected']
    native_hash = sha(args.conversion_native or native)
    consumer_native_hash = sha(native)
    output = stage / 'consumer-verification'
    output.mkdir(exist_ok=True)
    # Keep the dependency tree shallow: the longest factory filename already
    # approaches MAX_PATH in this checkout. Evidence stays in its own folder.
    converted = stage / 'consumer-inputs'
    for item in assets:
        name = item['path']; proof = report['assets'][name]
        assert proof['ok'] and proof['native_sha256'] == native_hash
        assert sha(ROOT / name) == item['sha256'], 'Original changed: ' + name
        assert sha(stage / name) == proof['output_sha256'], 'Verified stage changed: ' + name
        # Preserve relative dependency paths in an isolated tree. Drawing
        # outputs are created by the native checker, never copied over a source.
        if Path(name).suffix != '.drwz':
            target = converted / name
            target.parent.mkdir(parents=True, exist_ok=True)
            if target.exists():
                assert sha(target) == proof['output_sha256']
            else:
                shutil.copyfile(stage / name, target)
    environment = os.environ | {'QT_QPA_PLATFORM': 'offscreen', 'QT_STYLE_OVERRIDE': 'Fusion'}

    def verify(item):
        name = item['path']; row = dict(path=name, ok=False)
        folder = output / 'evidence' / hashlib.sha256(name.encode()).hexdigest()[:20]
        folder.mkdir(parents=True, exist_ok=True)
        started = time.monotonic()
        try:
            if Path(name).suffix == '.drwz':
                proof = folder / 'drawing.json'
                with (folder / 'drawing.log').open('wb') as log:
                    result = subprocess.run([str(native), '--regenerate-exact-surface-drawing',
                        str(ROOT / name), str(converted / name), str(proof)], cwd=ROOT,
                        env=environment, stdout=log, stderr=subprocess.STDOUT, timeout=300)
                assert result.returncode == 0, 'Native Drawing integration failed; see ' + str(folder)
                detail = json.loads(proof.read_text(encoding='utf-8'))
                assert all(detail.get(key) for key in ('native_readback_exact',
                    'authored_history_unchanged', 'calculated_contracts_preserved',
                    'exact_surface_regeneration_repeatable', 'dimension_clearance_source_refresh_matches'))
                # This extension adds no references to existing factory Parts.
                assert detail['additional_measurement_references'] == 0
                row['drawing'] = detail
            source = converted / name
            if source.suffix in {'.frmz', '.tblz', '.symz'}:
                source = folder / 'library.prtz'
                shutil.copyfile(stage / name, source)
            entries = [('open', {'path': str(source)}), ('close', {'discard': True})]
            payload = ''.join(json.dumps(dict(command=command, arguments=values)) + '\n' for command, values in entries)
            result = subprocess.run([str(cli), '--working-directory', str(folder), '--stdin'],
                input=payload.encode(), capture_output=True, cwd=stage, env=environment, timeout=180)
            (folder / 'stdout.jsonl').write_bytes(result.stdout)
            (folder / 'stderr.log').write_bytes(result.stderr)
            rows = [json.loads(line) for line in result.stdout.splitlines() if line.strip()]
            assert result.returncode == 0 and len(rows) == len(entries) and all(value['ok'] for value in rows), 'Native dependency loading failed'
            assert sha(ROOT / name) == item['sha256']
            assert sha(stage / name) == report['assets'][name]['output_sha256']
            row.update(ok=True, native_dependency_load=True)
        except Exception as error:
            row['error'] = str(error)
        row['seconds'] = round(time.monotonic() - started, 6)
        return row

    rows = []
    started = time.monotonic()
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for row in pool.map(verify, assets):
            rows.append(row)
            if not row['ok']:
                print(json.dumps(row), flush=True)
            if len(rows) % 50 == 0:
                print(f'Checked {len(rows)}/{len(assets)} consumers', flush=True)
    for item in assets:
        name = item['path']
        assert sha(ROOT / name) == item['sha256']
        assert sha(stage / name) == report['assets'][name]['output_sha256']
        if Path(name).suffix != '.drwz':
            assert sha(converted / name) == report['assets'][name]['output_sha256'], 'Consumer modified a source'
    result = dict(total=len(rows), passed=sum(row['ok'] for row in rows),
        native_sha256=native_hash, consumer_native_sha256=consumer_native_hash,
        cli_sha256=sha(cli), source_and_stage_unchanged=True,
        seconds=round(time.monotonic() - started, 3), assets=rows)
    (output / 'report.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({key: value for key, value in result.items() if key != 'assets'}), flush=True)
    assert result['total'] == result['passed'], 'Native consumer verification failed'


if __name__ == '__main__':
    main()
