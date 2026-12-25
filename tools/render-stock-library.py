"""Render stock thumbnails from saved native geometry without changing source Parts."""
import argparse
import configparser
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import struct
import time

ROOT = Path(__file__).resolve().parents[1]
LIBRARY = ROOT / 'config/lib/02-ENGINEERING-TABLES/15-SEMI-FINISHED'
spec = importlib.util.spec_from_file_location('stock_geometry', ROOT / 'tools/generate-stock-section-library.py')
stock = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stock)


def thumbnail(native, path, output):
    original = path.read_bytes()
    digest = hashlib.sha256(original).hexdigest()
    native_data = configparser.RawConfigParser()
    native_data.read_string(original.decode('utf-8-sig'))
    values = json.loads(native_data['UserParameterValues']['data'])
    row = {key: float(item['']) for key, item in values.items()
           if '' in item and key in ('a', 'b', 'h', 's', 't', 'r', 'r1', 'r2', 'L')}
    family = path.name.split('-')[0]
    if family == 'EA':
        a = row['a']
        points = [(0, 0), (a, 0), (a, a), (0, a)]
    elif family == 'UPN':
        # Camera bounds depend only on the saved external dimensions, not on
        # the catalogue-only flange-slope selector used while authoring.
        b, h = row['b'], row['h'] / 2
        points = [(0, -h), (b, -h), (b, h), (0, h)]
    else:
        points, _ = stock.section_geometry(family, row)
    span = max(max(p[i] for p in points) - min(p[i] for p in points) for i in (0, 1))
    # Show the true full-length model close to its end view. Only the camera
    # changes: neither length nor geometry is shortened to make a thumbnail.
    tilt = math.asin(min(.6, .7 * span / row['L']))
    a = math.radians(20)
    h = [math.cos(a), -math.sin(a), 0]
    v = [math.sin(a) * math.cos(tilt), math.cos(a) * math.cos(tilt), math.sin(tilt)]
    d = [-math.sin(a) * math.sin(tilt), -math.cos(a) * math.sin(tilt), math.cos(tilt)]
    projected = [(h[0]*x+h[1]*y, v[0]*x+v[1]*y+v[2]*z) for x, y in points for z in (-row['L']/2, row['L']/2)]
    xmin, xmax = min(p[0] for p in projected), max(p[0] for p in projected)
    ymin, ymax = min(p[1] for p in projected), max(p[1] for p in projected)
    scale = min(90/(xmax-xmin), 65/(ymax-ymin))
    source = next(item['id'] for item in native.run('open', path=str(path)) if item['active'])
    native.run('new', type='drawing', name='stock-thumbnail')
    sheet = native.run('drawing.sheet.list')['items'][0]
    width, height = sheet['width_mm'], sheet['height_mm']
    native.run('drawing.view.create', sheet=sheet['sheet'], source=source,
        camera={'horizontal': h, 'vertical': v, 'depth': d},
        x_mm=width/2+(xmin+xmax)*scale/2, y_mm=height/2-(ymin+ymax)*scale/2,
        scale=scale, display_style='shaded_with_edges')
    output.parent.mkdir(parents=True, exist_ok=True)
    native.run('export.image', path=str(output), sheet=sheet['sheet'], dpi=81.28,
        crop_mm=[width/2-50, height/2-37.5, 100, 75])
    native.run('close', discard=True)
    native.run('close')
    image = output.read_bytes()
    assert image[:8] == b'\x89PNG\r\n\x1a\n' and struct.unpack('>II', image[16:24]) == (320, 240), output
    assert path.read_bytes() == original, 'Thumbnail rendering changed native source: ' + str(path)
    return {'source_sha256': digest, 'image_sha256': hashlib.sha256(image).hexdigest()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, default=ROOT/'build/cpp-windows-release/command-audit-runtime/zima-cad-cli.exe')
    parser.add_argument('--evidence', type=Path, required=True)
    parser.add_argument('--family')
    parser.add_argument('--limit', type=int)
    args = parser.parse_args()
    args.evidence = args.evidence.resolve()
    args.evidence.mkdir(parents=True, exist_ok=True)
    receipt = args.evidence/'manifest.json'
    entries = json.loads(receipt.read_text()) if receipt.exists() else {}
    models = sorted(p for p in LIBRARY.rglob('*.prtz') if not args.family or p.name.startswith(args.family+'-'))[:args.limit]
    assert models, 'No matching stock models'
    for path in models:
        key = path.relative_to(LIBRARY).as_posix()
        output = path.parent/'0000-index/thumbnails'/(path.name+'.png')
        if key in entries and output.exists() and entries[key]['source_sha256'] == hashlib.sha256(path.read_bytes()).hexdigest() and entries[key]['image_sha256'] == hashlib.sha256(output.read_bytes()).hexdigest():
            continue
        assert not output.exists(), 'Unverified thumbnail already exists: ' + str(output)
        started = time.monotonic()
        native = stock.angles.api.Native(args.cli.resolve(), args.evidence/path.stem,
            settings_extra='\n[Paths]\nTemplates='+(ROOT/'config/templates').as_posix()+'\n')
        try:
            entries[key] = thumbnail(native, path, output)
        finally:
            native.close()
        entries[key]['elapsed_seconds'] = round(time.monotonic()-started, 3)
        receipt.write_text(json.dumps(entries, indent=2)+'\n')
        print(f'Rendered {path.name} ({entries[key]["elapsed_seconds"]} s)', flush=True)
    print(f'{len(models)} selected stock thumbnails verified')


if __name__ == '__main__':
    main()
