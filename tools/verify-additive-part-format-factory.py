"""Regenerate an additive Part-format extension into a separate factory stage.

Only committed factory and website example documents are inventoried. Immutable
test fixtures, private libraries and user projects are excluded. The stage is
never installed by this script. Saved geometry is the comparison baseline;
legacy orientation/topology migrations are deliberately disabled.
"""
import argparse
import configparser
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import json
from pathlib import Path
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]
ROOTS = ('config/', 'www/0300-documentation/')
KINDS = {'.prtz', '.frmz', '.tblz', '.symz', '.asmz', '.drwz'}


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--native', type=Path, required=True)
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--jobs', type=int, default=2, choices=range(1, 5))
    parser.add_argument('--only', action='append')
    parser.add_argument('--exclude-pre-v9-website', action='store_true',
                        help='Record unsupported pre-v9 website examples separately; never exclude factory config assets')
    args = parser.parse_args()
    native, stage = args.native.resolve(), args.stage.resolve()
    if not stage.is_relative_to(ROOT / 'build' / 'verification'):
        raise ValueError('Stage must be inside build/verification')
    stage.mkdir(parents=True, exist_ok=True)
    inventory_path, report_path = stage / 'inventory.json', stage / 'report.json'
    if inventory_path.exists():
        inventory = json.loads(inventory_path.read_text(encoding='utf-8'))
    else:
        commit = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT).decode().strip()
        names = subprocess.check_output(['git', 'ls-tree', '-r', '-z', '--name-only', commit,
                                         'config', 'www/0300-documentation'], cwd=ROOT).decode().split('\0')
        files = []
        for name in names:
            path = ROOT / name
            if path.suffix not in KINDS:
                continue
            # The immutable Git object is the recovery source. Reject any local
            # user modification instead of replacing it during a later install.
            digest = sha(path)
            published = subprocess.check_output(['git', 'show', commit + ':' + name], cwd=ROOT)
            recovery = 'git-blob'
            if hashlib.sha256(published).hexdigest() != digest:
                # Some native INI assets are checked out with CRLF on Windows;
                # freshly authored files can still equal the original LF blob.
                published = subprocess.check_output(['git', 'cat-file', '--filters',
                                                      commit + ':' + name], cwd=ROOT)
                recovery = 'git-checkout-filters'
                if hashlib.sha256(published).hexdigest() != digest:
                    raise ValueError('Factory file differs from its committed recovery source: ' + name)
            files.append(dict(path=name, sha256=digest, bytes=path.stat().st_size,
                              recovery=recovery))
        inventory = dict(source_commit=commit, files=files)
        inventory_path.write_text(json.dumps(inventory, indent=2) + '\n', encoding='utf-8')
    report = json.loads(report_path.read_text(encoding='utf-8')) if report_path.exists() else {
        'inventory_sha256': sha(inventory_path), 'assets': {}, 'installed': False}
    if report['inventory_sha256'] != sha(inventory_path):
        raise ValueError('Inventory changed')
    runtime_hash = sha(native)
    selected = [item for item in inventory['files'] if not args.only or item['path'] in args.only]
    if not selected or (args.only and len(selected) != len(args.only)):
        raise ValueError('Requested assets are missing')
    if args.exclude_pre_v9_website:
        excluded = []
        for item in selected:
            if not item['path'].startswith('www/') or Path(item['path']).suffix != '.prtz':
                continue
            data = configparser.ConfigParser(interpolation=None, strict=False)
            data.read(ROOT / item['path'], encoding='utf-8-sig')
            version = int(data['Document']['format_version'])
            if version < 59:
                excluded.append(dict(**item, format_version=version,
                    reason='Unsupported pre-version-9 website document; no conversion or overwrite authorized'))
        names = {item['path'] for item in excluded}
        selected = [item for item in selected if item['path'] not in names]
        report['excluded_pre_v9_website_assets'] = excluded
        print(f'Recorded {len(excluded)} unsupported pre-v9 website examples; {len(selected)} supported assets selected', flush=True)
    selected.sort(key=lambda item: (not item['path'].startswith('config/templates/'), item['path']))

    def convert(item):
        relative = Path(item['path'])
        source, output = (ROOT / relative).resolve(), stage / relative
        if relative.is_absolute() or '..' in relative.parts or not output.is_relative_to(stage):
            raise ValueError('Invalid factory relative path: ' + item['path'])
        # Concurrent workers can create the same ancestor. Canonicalize only
        # after its directory exists, then retain the resolved-path guard.
        output.parent.mkdir(parents=True, exist_ok=True)
        output = output.resolve()
        if (not item['path'].startswith(ROOTS) or not source.is_relative_to(ROOT)
                or not output.is_relative_to(stage) or source.suffix not in KINDS):
            raise ValueError(f'Path escapes the factory inventory: {item["path"]}; source={source}; output={output}; stage={stage}')
        if sha(source) != item['sha256']:
            raise ValueError('Factory source changed: ' + item['path'])
        previous = report['assets'].get(item['path'])
        if previous and previous.get('ok') and previous['native_sha256'] == runtime_hash:
            if sha(output) != previous['output_sha256']:
                raise ValueError('Verified output changed: ' + item['path'])
            return item['path'], previous
        if output.exists():
            raise ValueError('Unverified output exists; choose a fresh stage: ' + str(output))
        output.parent.mkdir(parents=True, exist_ok=True)
        evidence = stage / 'evidence' / (item['path'] + '.json')
        evidence.parent.mkdir(parents=True, exist_ok=True)
        log_path = evidence.with_suffix('.log')
        row = dict(source_sha256=item['sha256'], native_sha256=runtime_hash, ok=False)
        began = time.monotonic()
        try:
            part = relative.suffix not in {'.asmz', '.drwz'}
            flag = '--regenerate-additive-format-asset' if part else '--rewrite-native-asset'
            with log_path.open('wb') as log:
                result = subprocess.run([str(native), flag, str(source), str(output), str(evidence)],
                                        cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, timeout=900)
            if result.returncode:
                raise RuntimeError('Native conversion exited ' + str(result.returncode))
            proof = json.loads(evidence.read_text(encoding='utf-8'))
            required = ['native_readback_exact']
            if part:
                required += ['authored_history_unchanged', 'authored_structure_unchanged',
                             'sketches_unchanged', 'calculated_contracts_preserved',
                             'persisted_cache_contract_checked', 'additive_format_extension']
            if not all(proof.get(key) for key in required) or proof.get('errors'):
                raise ValueError('Required native proof is missing or failed')
            if sha(source) != item['sha256']:
                raise ValueError('Native conversion modified its source')
            row.update(proof)
            row.update(ok=True, output_sha256=sha(output), output_bytes=output.stat().st_size)
            if not part:
                row['dependent_gui_verification_pending'] = True
        except Exception as error:
            row.update(error=str(error), log=str(log_path))
        row['seconds'] = round(time.monotonic() - began, 6)
        return item['path'], row

    started = time.monotonic()
    with ThreadPoolExecutor(max_workers=args.jobs) as executor:
        futures = {executor.submit(convert, item): item for item in selected}
        for index, future in enumerate(as_completed(futures), 1):
            name, row = future.result()
            report['assets'][name] = row
            temporary = report_path.with_suffix('.tmp')
            temporary.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
            temporary.replace(report_path)
            if not row['ok']:
                print(json.dumps(dict(failed=name, **row)), flush=True)
                for pending in futures:
                    pending.cancel()
                raise SystemExit(1)
            if index % 25 == 0 or index == len(selected):
                print(f'Verified {index}/{len(selected)} assets in {time.monotonic()-started:.1f} s', flush=True)
    report['complete'] = all(report['assets'].get(item['path'], {}).get('ok') for item in selected)
    report['selected'] = len(selected)
    report['partial'] = bool(args.only)
    report_path.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(dict(selected=len(selected), installed=False, stage=str(stage))), flush=True)


if __name__ == '__main__':
    main()
