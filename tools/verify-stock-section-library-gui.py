"""Exercise native stock Sketch mouse edits on isolated copies, serially."""
import argparse
import hashlib
import importlib.util
import json
import math
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def sha256(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--models', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--gui', type=Path, default=ROOT/'build/cpp-windows-release/zima-cad-cpp.exe')
    parser.add_argument('--families', nargs='+', help='Optional family subset from the supplied manifest')
    args = parser.parse_args()
    models, output, gui = args.models.resolve(), args.output.resolve(), args.gui.resolve()
    if not output.is_relative_to(ROOT/'build') or output.exists():
        parser.error('Output must be a new directory under the repository build directory')
    manifest = models/'manifest.json'
    rows = json.loads(manifest.read_text(encoding='utf-8'))
    if args.families:
        missing = set(args.families) - {row['family'] for row in rows}
        if missing:
            parser.error('Families missing from the manifest: '+', '.join(sorted(missing)))
        rows = [row for row in rows if row['family'] in args.families]
    if not rows:
        parser.error('The manifest contains no requested models')
    # Validate the fixture targets independently of the Sketch solver. Screen
    # distance must not turn a legal small edit into overlapping corner trims.
    spec = importlib.util.spec_from_file_location('stock', ROOT/'tools/generate-stock-section-library.py')
    stock = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(stock)
    targets = 0
    for row in rows:
        points, radii = stock.section_geometry(row['family'], row)
        for index, point in enumerate(points):
            if math.hypot(*point) < 1e-8:
                continue
            for sign in (1, -1):
                changed = points.copy()
                changed[index] = (point[0]+(sign*.1 if abs(point[0])>1e-8 else 0),
                                  point[1]+(sign*.07 if abs(point[1])>1e-8 else 0))
                stock.section_integrals(changed, radii)
                targets += 1
    output.mkdir(parents=True)
    provenance = {
        'gui': str(gui), 'gui_sha256': sha256(gui),
        'manifest': str(manifest), 'manifest_sha256': sha256(manifest),
        'verifier_sha256': sha256(Path(__file__)),
        'scenario_sha256': sha256(ROOT/'cpp/app/stock_section_ui_verification.inc'),
        'independent_valid_drag_targets': targets,
    }
    (output/'execution.json').write_text(json.dumps(provenance, indent=2)+'\n', encoding='utf-8')
    receipts = []
    for row in rows:
        source = (models/row['filename']).resolve()
        assert source.parent == models and source.suffix == '.prtz', source
        digest = sha256(source)
        directory = output/source.stem
        directory.mkdir()
        env = dict(os.environ, QT_QPA_PLATFORM='windows', QT_STYLE_OVERRIDE='Fusion',
                   QTWEBENGINE_CHROMIUM_FLAGS='--disable-gpu --disable-gpu-compositing --no-sandbox',
                   ZIMA_VERIFY_STOCK_SECTION_FILE=str(source))
        with (directory/'run.log').open('wb') as log:
            try:
                result = subprocess.run([str(gui), '--verify-startup', '--working-directory='+str(directory)],
                                        cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=300)
                exit_code = result.returncode
            except subprocess.TimeoutExpired:
                exit_code = 124
                log.write(b'\nStock GUI verification exceeded its 300-second timeout.\n')
        assert sha256(source) == digest, 'The verification changed its source: '+str(source)
        receipt = dict(file=source.name, exit_code=exit_code, source_sha256=digest)
        receipts.append(receipt)
        (output/'results.json').write_text(json.dumps(receipts, indent=2)+'\n', encoding='utf-8')
        print(source.name, exit_code, flush=True)
        if exit_code:
            raise SystemExit(exit_code)


if __name__ == '__main__':
    main()
