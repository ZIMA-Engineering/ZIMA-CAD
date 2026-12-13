"""Render each catalogue pin with the native Drawing exporter before installation."""
import argparse
import hashlib
import math
from pathlib import Path
import runpy
import struct

pins = runpy.run_path(str(Path(__file__).with_name('generate-pin-library.py')))
ROOT = pins['ROOT']


def thumbnail(native, path, output, diameter, length):
    digest = hashlib.sha256(path.read_bytes()).digest()
    # Keep an end visible and limit foreshortening for short parts.
    tilt = math.asin(min(.88, 3 * diameter / length))
    angle = math.radians(26)
    c, s, t, u = math.cos(angle), math.sin(angle), math.cos(tilt), math.sin(tilt)
    horizontal, vertical, depth = [c*t, s, c*u], [s*t, -c, s*u], [u, 0, -t]
    scale = min(90/(diameter + length*c*u), 65/(diameter + length*s*u))
    run = native.run
    source = next(item['id'] for item in run('open', path=str(path)) if item['active'])
    run('new', type='drawing', name='pin-thumbnail')
    sheet = run('drawing.sheet.list')['items'][0]
    cx, cy = sheet['width_mm']/2, sheet['height_mm']/2
    run('drawing.view.create', sheet=sheet['sheet'], source=source,
        camera={'horizontal': horizontal, 'vertical': vertical, 'depth': depth},
        x_mm=cx+length*c*u*scale/2, y_mm=cy-length*s*u*scale/2,
        scale=scale, display_style='shaded_with_edges')
    output.parent.mkdir(parents=True, exist_ok=True)
    run('export.image', path=str(output), sheet=sheet['sheet'], dpi=81.28, overwrite=True,
        crop_mm=[cx-50, cy-37.5, 100, 75])
    run('close', discard=True)
    run('close')
    image = output.read_bytes()
    assert image[:8] == b'\x89PNG\r\n\x1a\n' and struct.unpack('>II', image[16:24]) == (320, 240), output
    assert hashlib.sha256(path.read_bytes()).digest() == digest, path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--cli', type=Path, default=ROOT/'build/cpp-windows-release/command-audit-runtime/zima-cad-cli.exe')
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--family', type=int, choices=pins['ISO'])
    parser.add_argument('--sample', action='store_true')
    args = parser.parse_args()
    stage = args.stage.resolve()
    if stage.is_relative_to(ROOT/'config') or not __debug__:
        raise ValueError('Use staged Parts with Python assertions enabled')
    native = pins['Native'](args.cli.resolve(), stage/'renders'/str(args.family or 'all'),
        settings_extra='\n[Paths]\nTemplates='+(ROOT/'config/templates').as_posix()+'\n')
    try:
        for i, folder, d, length, values in pins['variants']():
            iso = pins['ISO'][i]
            if args.family and args.family != iso:
                continue
            if args.sample and not (d == 8 and length == (60 if i == 5 else 32)):
                continue
            path = stage/folder/f"{pins['CODES'][i]}-ISO{iso}-D{d:g}x{length:g}.prtz"
            width = max(r*2 for r, z in pins['profile'](i, d, length, values)[0])
            thumbnail(native, path, path.parent/'0000-index/thumbnails'/(path.name+'.png'), width, length)
    finally:
        native.close()


if __name__ == '__main__':
    main()
