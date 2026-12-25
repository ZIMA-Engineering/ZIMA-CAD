"""Author EN 10056 equal angles from the reviewed native constrained profile.

Use the existing L50 library model as the reproducible seed after initial
authoring. All changes use native commands; the seed remains untouched.
Rounded section properties are checked against independent area integrals.
"""
import argparse
import hashlib
import importlib.util
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIBRARY = ROOT/'config/lib/02-ENGINEERING-TABLES/15-SEMI-FINISHED/09-ANGLES/01-EQUAL-L'
spec = importlib.util.spec_from_file_location('native_authoring', ROOT/'tools/generate-fastener-library.py')
api = importlib.util.module_from_spec(spec)
spec.loader.exec_module(api)
SKETCH = '01a247d6689572bda71c88e9c4612d8a'
FEATURE = '01a247d6689572bda71c88e9c4612d8b'
LANGUAGES = ('cs', 'en', 'de', 'fr', 'ru')
LABELS = {
    'a': ('Šířka ramene a [mm]', 'Leg width a [mm]', 'Schenkelbreite a [mm]', 'Largeur de l’aile a [mm]', 'Ширина полки a [mm]'),
    't': ('Tloušťka t [mm]', 'Thickness t [mm]', 'Dicke t [mm]', 'Épaisseur t [mm]', 'Толщина t [mm]'),
    'r1': ('Vnitřní poloměr r1 [mm]', 'Root radius r1 [mm]', 'Innenradius r1 [mm]', 'Rayon intérieur r1 [mm]', 'Внутренний радиус r1 [mm]'),
    'r2': ('Poloměr konce ramene r2 [mm]', 'Toe radius r2 [mm]', 'Kantenradius r2 [mm]', 'Rayon du bord r2 [mm]', 'Радиус края полки r2 [mm]'),
    'L': ('Celková délka L [mm]', 'Overall length L [mm]', 'Gesamtlänge L [mm]',
          'Longueur totale L [mm]', 'Общая длина L [мм]', 'Długość całkowita L [mm]', 'Lunghezza totale L [mm]'),
}
RELATIONS = '\n'.join((
    'material = material.name',
    'd1 = a', 'd2 = t', 'd3 = r1', 'r2 = r1 / 2', 'd4 = r2', 'L = d16 + d17',
    'stock = "L " & a & "x" & a & "x" & t & " - " & L', 'mass = model.mass', ''))


def section(a, t, r1, r2):
    corner = 1-math.pi/4
    area = t*(2*a-t)+corner*(r1*r1-2*r2*r2)
    moment = (t*a*a+a*t*t-t*t*t)/2
    moment += corner*r1*r1*(t+r1)-r1**3/6
    moment -= corner*r2*r2*(a+t-2*r2)+r2**3/3
    return area, moment/area


def parameters(native, values):
    rows = native.run('document.parameters.get')['parameters']
    for key, value in values.items():
        row = next((p for p in rows if p['key'] == key), None)
        if key == 'L' and row is not None:
            row['labels'] = dict(zip((*LANGUAGES, 'pl', 'it'), LABELS[key]))
            continue
        if row is None:
            row = dict(key=key)
            rows.append(row)
        row.update(labels=dict(zip((*LANGUAGES, 'pl', 'it'), LABELS[key])), values={'': format(value, '.12g')})
    native.run('document.parameters.set', parameters=rows)


def verify(native, values):
    a, t, r1, length = (values[k] for k in ('a', 't', 'r1', 'L'))
    area, centroid = section(a, t, r1, r1/2)
    status = native.run('sketch.solve_status', sketch=SKETCH)
    assert status['remaining_degrees_of_freedom'] == 0 and status['maximum_residual'] < 1e-8, status
    assert not native.run('history.list')['calculation_errors']
    feature = native.run('feature.get', container=FEATURE)
    assert feature['parameters']['centroid_centerline']
    physical = native.run('document.relations.get')
    assert float(physical['parameters']['L']) == length and physical['parameters']['material'] == 'S235'
    volume = physical['model_values']['model.volume']
    mass = physical['model_values']['model.mass']
    assert math.isclose(volume, area*length, rel_tol=1e-10, abs_tol=1e-5), physical
    assert math.isclose(mass, area*length*7850e-9, rel_tol=1e-10, abs_tol=1e-10), physical
    assert physical['parameters']['stock'] == f'L {a:g}x{a:g}x{t:g} - {length:g}', physical
    axes = native.run('reference.list', kind='axis', owner=FEATURE)['items']
    assert len(axes) == 2 and all('centroid:' in axis['key'] for axis in axes), axes
    for axis in axes:
        measured = native.run('reference.get', **axis)
        assert all(abs(measured['point'][i]-centroid) < 1e-8 for i in (0, 1)), measured
        assert abs(abs(measured['direction'][2])-1) < 1e-10, measured
    return dict(area_mm2=area, centroid_mm=centroid, volume_mm3=volume, mass_kg=mass, axes=axes)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seed', type=Path, default=LIBRARY/'EA-EN10056-1-050x050x005-L200.prtz')
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--cli', type=Path, default=ROOT/'build/cpp-windows-release/command-audit-runtime/zima-cad-cli.exe')
    parser.add_argument('--limit', type=int)
    args = parser.parse_args()
    seed, stage = args.seed.resolve(), args.stage.resolve()
    digest = hashlib.sha256(seed.read_bytes()).hexdigest()
    rows = json.loads((ROOT/'tools/data/equal-angle-sections.json').read_text(encoding='utf-8'))['sections']
    results = []
    for row in rows[:args.limit]:
        values = {k: row[k] for k in ('a', 't', 'r1')}
        values.update(r2=row['r1']/2, L=200)
        name = f"EA-EN10056-1-{row['a']:03g}x{row['a']:03g}x{row['t']:03g}-L200.prtz"
        path = stage/name
        assert not path.exists(), path
        native = api.Native(args.cli.resolve(), stage/'evidence'/path.stem)
        try:
            native.run('open', path=str(seed))
            native.run('save_as', path=str(path))
            native.run('close', discard=True)
            native.run('open', path=str(path))
            feature = native.run('feature.get', container=FEATURE)
            for kind, identity, label in (
                ('part-body', feature['body'], 'Equal angle'),
                ('part-container', FEATURE, 'Extrusion'),
                ('part-sketch', SKETCH, 'Angle section')):
                native.run('tree.rename', kind=kind, object=identity, name=label)
            sides = feature['parameters']['sides']
            for side in sides:
                side.update(operation='extrude', length=values['L']/2)
            native.run('feature.set', container=FEATURE, parameters=dict(
                sides=sides, centroid_centerline=True, automatic_name='Extrusion'))
            native.run('document.material.set', properties=[dict(key='MATERIAL_NAME', value='S235'), dict(
                key='MASS_DENSITY', value='0.00000785', unit='kg/mm^3',
                descriptions=dict(cs='Hustota', en='Mass density', de='Dichte',
                                  fr='Masse volumique', ru='Плотность'))])
            rows = native.run('document.parameters.get')['parameters']
            for parameter in rows:
                if parameter['key'] == 'material': parameter['values'] = {'': 'S235'}
                elif parameter['key'] == 'standard': parameter['values'] = {'': 'EN 10056-1'}
                elif parameter['key'] == 'name': parameter['values'] = dict(zip(LANGUAGES,
                    ('Rovnoramenný úhelník', 'Equal angle', 'Gleichschenkliger Winkel',
                     'Cornière égale', 'Равнополочный уголок')))
            native.run('document.parameters.set', parameters=rows)
            parameters(native, values)
            native.run('document.relations.set', relations=RELATIONS)
            native.run('regenerate')
            result = verify(native, values)
            native.run('save')
            native.run('close')
            native.run('open', path=str(path))
            native.run('regenerate')
            assert verify(native, values) == result
            native.run('save')
            native.run('close')
        finally:
            native.close()
        assert hashlib.sha256(seed.read_bytes()).hexdigest() == digest
        results.append(dict(filename=name, **row, **result, sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
        print('Verified '+name, flush=True)
    (stage/'manifest.json').write_text(json.dumps(results, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')


if __name__ == '__main__':
    main()
