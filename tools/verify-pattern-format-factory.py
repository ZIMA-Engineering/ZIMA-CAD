"""Prepare and verify the explicitly approved Pattern extension offline.

Original assets are read-only unless --install is supplied after every affected
asset passes. The native tool preserves the old cache as a comparison oracle;
the separately regenerated result must match it before installation.
"""
import argparse
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def missing_fields(value):
    if isinstance(value, dict):
        count = 0
        if 'source_ids' in value and isinstance(value.get('pattern'), dict):
            count += sum(k not in value['pattern'] for k in ('excluded_copies', 'path'))
        return count + sum(missing_fields(v) for v in value.values())
    if isinstance(value, list):
        return sum(missing_fields(v) for v in value)
    return 0


def inventory():
    rows = []
    for folder in ('config', 'www/0300-documentation'):
        for path in sorted((ROOT / folder).rglob('*')):
            if path.suffix.lower() not in {'.prtz', '.frmz', '.tblz', '.symz'}:
                continue
            count = 0
            with path.open(encoding='utf-8-sig') as source:
                for line in source:
                    if line.startswith(('param.cpp_history=', 'param.derived_copy=', 'body_history=')):
                        count += missing_fields(json.loads(line.split('=', 1)[1]))
            if count:
                rows.append({'path': path.relative_to(ROOT).as_posix(),
                             'source_sha256': sha(path), 'added_fields': count})
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=Path, default=ROOT / 'build/verification/pattern-factory')
    parser.add_argument('--native', type=Path, default=ROOT / 'build/cpp-windows-release/zima_refresh_start_templates.exe')
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--limit', type=int)
    parser.add_argument('--install', action='store_true')
    args = parser.parse_args()
    stage, native = args.stage.resolve(), args.native.resolve()
    assert stage.is_relative_to(ROOT / 'build/verification'), 'Use a private verification staging directory'
    assert args.jobs > 0
    stage.mkdir(parents=True, exist_ok=True)
    manifest_path = stage / 'inventory.json'
    runtime = sha(native)
    if manifest_path.exists():
        manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
        assert manifest['repository'] == str(ROOT) and manifest['native_sha256'] == runtime
    else:
        manifest = {'repository': str(ROOT), 'native_sha256': runtime, 'assets': inventory()}
        manifest_path.write_text(json.dumps(manifest, indent=2), encoding='utf-8')
    rows = manifest['assets']
    for row in rows:
        source = stage / 'source' / row['path']
        if not source.exists():
            assert sha(ROOT / row['path']) == row['source_sha256']
            source.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(ROOT / row['path'], source)
        assert sha(source) == row['source_sha256']
    print(f'Backed up {len(rows)} affected Pattern assets', flush=True)

    def verify(row):
        name = row['path']
        key = hashlib.sha256(name.encode()).hexdigest()
        receipt = stage / 'reports' / (key + '.receipt.json')
        output = stage / 'verified' / name
        if receipt.exists():
            prior = json.loads(receipt.read_text(encoding='utf-8'))
            if prior['ok'] and output.exists() and sha(output) == prior['output_sha256']:
                return prior
        started = time.monotonic()
        result = {'path': name, 'ok': False}
        try:
            source = stage / 'source' / name
            oracle = stage / 'oracle' / name
            report = stage / 'reports' / (key + '.json')
            prep = stage / 'reports' / (key + '.preparation.json')
            report.parent.mkdir(parents=True, exist_ok=True)
            environment = os.environ | {'QT_QPA_PLATFORM': 'offscreen'}
            if not oracle.exists():
                call = subprocess.run([str(native), '--prepare-pattern-asset-oracle', str(source), str(oracle), str(prep)],
                                      cwd=ROOT, env=environment, capture_output=True, timeout=300)
                assert call.returncode == 0, (call.stdout + call.stderr).decode('utf-8', errors='replace')[-3500:]
            preparation = json.loads(prep.read_text(encoding='utf-8'))
            assert preparation['added_empty_fields'] == row['added_fields']
            call = subprocess.run([str(native), '--regenerate-pattern-asset', str(oracle), str(output), str(report)],
                                  cwd=ROOT, env=environment, capture_output=True, timeout=900)
            (stage / 'reports' / (key + '.log')).write_bytes(call.stdout + call.stderr)
            assert call.returncode == 0, (call.stdout + call.stderr).decode('utf-8', errors='replace')[-3500:]
            evidence = json.loads(report.read_text(encoding='utf-8'))
            for field in ('authored_history_unchanged', 'sketches_unchanged',
                          'persisted_cache_contract_checked', 'calculated_contracts_preserved', 'native_readback_exact'):
                assert evidence[field], field
            assert evidence['format_migration_baseline'] == 'persisted-cache'
            assert sha(source) == row['source_sha256'] and sha(ROOT / name) == row['source_sha256']
            result.update(ok=True, output_sha256=sha(output), evidence=report.relative_to(stage).as_posix())
        except Exception as error:
            result['error'] = str(error)
        result['seconds'] = round(time.monotonic() - started, 3)
        receipt.parent.mkdir(parents=True, exist_ok=True)
        receipt.write_text(json.dumps(result, indent=2), encoding='utf-8')
        print(json.dumps(result), flush=True)
        return result

    selected = rows[:args.limit] if args.limit else rows
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        results = list(pool.map(verify, selected))
    complete = len(results) == len(rows) and all(row['ok'] for row in results)
    (stage / 'verification.json').write_text(json.dumps({'complete': complete, 'assets': results}, indent=2), encoding='utf-8')
    if args.install:
        assert complete, 'Every affected asset must pass before installation'
        for row in rows:
            assert sha(ROOT / row['path']) == row['source_sha256'], 'Working source changed after backup'
        for row in results:
            source = stage / 'verified' / row['path']
            assert sha(source) == row['output_sha256']
            shutil.copy2(source, ROOT / row['path'])
            assert sha(ROOT / row['path']) == row['output_sha256']
        print(f'Installed {len(results)} verified Pattern assets', flush=True)
    assert all(row['ok'] for row in results), 'Pattern factory verification failed'


if __name__ == '__main__':
    main()
