"""Check actual persisted analytic inner/outer supports of native SHS/RHS.

This supplements volume and Sketch checks with the cylinder equations, wall
locations and corner centers. Display triangles do not define the oracle.
"""
import argparse
import hashlib
import importlib.util
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('stock', ROOT/'tools/generate-stock-section-library.py')
stock = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stock)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--cli', type=Path, default=ROOT/'build/cpp-windows-release/command-audit-runtime/zima-cad-cli.exe')
    args = parser.parse_args()
    stage, output = args.stage.resolve(), args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    results = []
    for row in json.loads((stage/'manifest.json').read_text(encoding='utf-8')):
        if row['family'] not in stock.HOLLOW_FAMILIES:
            continue
        source = stage/row['filename']
        digest = hashlib.sha256(source.read_bytes()).hexdigest()
        native = stock.angles.api.Native(args.cli.resolve(), output/'evidence'/source.stem)
        try:
            native.run('open', path=str(source))
            refs = native.run('reference.list', kind='face', owner=row['identities']['feature'])['items']
            b = row.get('b', row.get('a'))
            h = row.get('h', row.get('a'))
            r, t = row['r1'], row['t']
            for side, inset in [('outside', 0), ('inside', t)]:
                selected = [ref for ref in refs if ref['key'].startswith('generated:thin:'+side+':')]
                assert len(selected) == 16, (source.name, side, len(selected))
                cylinders, planes = set(), set()
                for ref in selected:
                    surface = native.run('reference.get', **ref, limit=1)['surface']
                    assert surface is not None
                    axis, origin = surface['axis'], surface['origin']
                    if surface['kind'] == 'cylinder':
                        assert abs(surface['radius_mm']-(r-inset)) < 1e-8
                        assert abs(abs(axis[2])-1) < 1e-10
                        assert abs(abs(origin[0])-(b/2-r)) < 1e-8
                        assert abs(abs(origin[1])-(h/2-r)) < 1e-8
                        assert abs(surface['axial_max_mm']-surface['axial_min_mm']-row['L']/2) < 1e-8
                        cylinders.add(tuple(math.copysign(1, origin[i]) for i in (0, 1)))
                    else:
                        assert surface['kind'] == 'plane'
                        coordinate = next(i for i in (0, 1) if abs(abs(axis[i])-1) < 1e-10)
                        assert abs(abs(origin[coordinate])-((b, h)[coordinate]/2-inset)) < 1e-8
                        planes.add((coordinate, math.copysign(1, origin[coordinate])))
                assert len(cylinders) == 4 and len(planes) == 4
            native.run('close')
        finally:
            native.close()
        assert hashlib.sha256(source.read_bytes()).hexdigest() == digest
        results.append(dict(filename=source.name, source_sha256=digest, analytic_surfaces=32,
            radius_outer=r, radius_inner=r-t, inward_thickness=t, corner_centers=True))
        (output/'verification.json').write_text(json.dumps(results, indent=2)+'\n', encoding='utf-8')
        print('Verified analytic walls '+source.name, flush=True)


if __name__ == '__main__':
    main()
