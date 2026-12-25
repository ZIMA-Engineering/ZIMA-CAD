"""Author constrained stock sections with native commands and exact area checks.

Candidates remain outside the factory library until their edit matrix and GUI
checks have passed. Catalogue dimensions describe nominal section geometry.
"""
import argparse
import configparser
import hashlib
import importlib.util
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('angle_authoring', ROOT/'tools/generate-equal-angle-library.py')
angles = importlib.util.module_from_spec(spec)
spec.loader.exec_module(angles)
LANGUAGES = angles.LANGUAGES
LABELS = dict(angles.LABELS, **{
    'h': ('Výška h [mm]', 'Height h [mm]', 'Höhe h [mm]', 'Hauteur h [mm]', 'Высота h [mm]'),
    'b': ('Šířka b [mm]', 'Width b [mm]', 'Breite b [mm]', 'Largeur b [mm]', 'Ширина b [mm]'),
    's': ('Tloušťka stojiny s [mm]', 'Web thickness s [mm]', 'Stegdicke s [mm]', 'Épaisseur de l’âme s [mm]', 'Толщина стенки s [mm]'),
    'r': ('Vnitřní poloměr r [mm]', 'Root radius r [mm]', 'Innenradius r [mm]', 'Rayon intérieur r [mm]', 'Внутренний радиус r [mm]'),
})

FAMILY_PARAMETERS = {
    **{f: ('h', 'b', 's', 't', 'r1', 'L') for f in ('IPE', 'HEA', 'HEB', 'HEM', 'UPE')},
    **{f: ('h', 'b', 's', 't', 'r1', 'r2', 'L') for f in ('IPN', 'UPN')},
    'T': ('h', 'b', 's', 'r', 'r1', 'r2', 'L'),
    'UA': ('a', 'b', 't', 'r1', 'r2', 'L'),
    'SHS': ('a', 't', 'r1', 'L'),
    'RHS': ('h', 'b', 't', 'r1', 'L'),
}
HOLLOW_FAMILIES = ('SHS', 'RHS')


def coordinates(family, parameters=None):
    if family in HOLLOW_FAMILIES:
        h, b = ('a', 'a') if family == 'SHS' else ('h', 'b')
        return [('-'+b+'/2', '-'+h+'/2'), (b+'/2', '-'+h+'/2'),
                (b+'/2', h+'/2'), ('-'+b+'/2', h+'/2')], {i: 'r1' for i in range(4)}
    if family in ('IPE', 'HEA', 'HEB', 'HEM'):
        points = [('-b/2', '-h/2'), ('b/2', '-h/2'), ('b/2', '-h/2+t'),
                  ('s/2', '-h/2+t'), ('s/2', 'h/2-t'), ('b/2', 'h/2-t'),
                  ('b/2', 'h/2'), ('-b/2', 'h/2'), ('-b/2', 'h/2-t'),
                  ('-s/2', 'h/2-t'), ('-s/2', '-h/2+t'), ('-b/2', '-h/2+t')]
        return points, {i: 'r1' for i in (3, 4, 9, 10)}
    if family == 'UPE':
        return [('0', '-h/2'), ('b', '-h/2'), ('b', '-h/2+t'),
                ('s', '-h/2+t'), ('s', 'h/2-t'), ('b', 'h/2-t'),
                ('b', 'h/2'), ('0', 'h/2')], {3: 'r1', 4: 'r1'}
    if family == 'IPN':
        # EN 10365: 14% inner flange slope, thickness at |x|=b/4.
        tip, root = 't-0.14*b/4', 't+0.14*(b/4-s/2)'
        points = [('-b/2', '-h/2'), ('b/2', '-h/2'), ('b/2', '-h/2+'+tip),
                  ('s/2', '-h/2+'+root), ('s/2', 'h/2-('+root+')'),
                  ('b/2', 'h/2-('+tip+')'), ('b/2', 'h/2'), ('-b/2', 'h/2'),
                  ('-b/2', 'h/2-('+tip+')'), ('-s/2', 'h/2-('+root+')'),
                  ('-s/2', '-h/2+'+root), ('-b/2', '-h/2+'+tip)]
        return points, {**{i: 'r1' for i in (3, 4, 9, 10)}, **{i: 'r2' for i in (2, 5, 8, 11)}}
    if family == 'UPN':
        # EN 10365: thickness is measured b1 from the free flange edge.
        # Above h=300 both the slope and the measurement station change.
        large = parameters['flange_slope'] == 0.05
        slope, station = ('0.05', '(b+s)/2') if large else ('0.08', 'b/2')
        tip, root = 't-'+slope+'*(b-'+station+')', 't+'+slope+'*('+station+'-s)'
        return [('0', '-h/2'), ('b', '-h/2'), ('b', '-h/2+'+tip),
                ('s', '-h/2+'+root), ('s', 'h/2-('+root+')'),
                ('b', 'h/2-('+tip+')'), ('b', 'h/2'), ('0', 'h/2')], {2: 'r2', 3: 'r1', 4: 'r1', 5: 'r2'}
    if family == 'T':
        # Ferona EN 10055 diagram: 2% flange/web slopes; t=s at b/4
        # and h/2 respectively. Solve the two straight supports at the root.
        y = '(s+0.005*b-0.01*s-0.0002*h)/(1-0.0004)'
        x = '(s/2+0.01*h-0.02*'+y+')'
        return [('-b/2', '0'), ('b/2', '0'), ('b/2', 's-0.005*b'),
                (x, y), ('s/2-0.01*h', 'h'), ('-s/2+0.01*h', 'h'),
                ('-'+x, y), ('-b/2', 's-0.005*b')], {2: 'r1', 3: 'r', 4: 'r2', 5: 'r2', 6: 'r', 7: 'r1'}
    if family == 'UA':
        return [('0', '0'), ('b', '0'), ('b', 't'), ('t', 't'), ('t', 'a'), ('0', 'a')], {2: 'r2', 3: 'r1', 4: 'r2'}
    raise ValueError('Unreviewed section family: '+family)


def value(expression, parameters):
    # Expressions are authored above, never loaded as executable catalogue text.
    return float(eval(expression, {'__builtins__': {}}, parameters))


def section_geometry(family, parameters):
    expressions, radii = coordinates(family, parameters)
    points = [tuple(value(q, parameters) for q in p) for p in expressions]
    return points, {i: value(q, parameters) for i, q in radii.items()}


def section_integrals(points, radii):
    """Independent Green integrals of exact segments and tangent circular arcs."""
    def direction(a, b):
        length = math.hypot(b[0]-a[0], b[1]-a[1])
        return ((b[0]-a[0])/length, (b[1]-a[1])/length)
    pieces = []
    for i, point in enumerate(points):
        incoming, outgoing = direction(points[i-1], point), direction(point, points[(i+1) % len(points)])
        turn = math.atan2(incoming[0]*outgoing[1]-incoming[1]*outgoing[0],
                          incoming[0]*outgoing[0]+incoming[1]*outgoing[1])
        radius = radii.get(i, 0.)
        distance = radius*math.tan(abs(turn)/2)
        start = tuple(point[j]-incoming[j]*distance for j in (0, 1))
        end = tuple(point[j]+outgoing[j]*distance for j in (0, 1))
        sign = 1 if turn > 0 else -1
        center = (start[0]-incoming[1]*radius*sign, start[1]+incoming[0]*radius*sign)
        pieces.append((start, end, center, radius, turn))
    area = mx = my = 0.
    for i, (start, end, center, radius, turn) in enumerate(pieces):
        a = pieces[i-1][1]
        dx, dy = start[0]-a[0], start[1]-a[1]
        edge = direction(points[i-1], points[i])
        assert dx*edge[0]+dy*edge[1] > 1e-8, 'Corner radii consume a straight profile side'
        area += (a[0]*start[1]-start[0]*a[1])/2
        mx += dy*(a[0]**2+a[0]*dx+dx*dx/3)/2
        my -= dx*(a[1]**2+a[1]*dy+dy*dy/3)/2
        if not radius:
            continue
        cx, cy = center
        alpha = math.atan2(start[1]-cy, start[0]-cx)
        beta = alpha+turn
        sa, sb, ca, cb = math.sin(alpha), math.sin(beta), math.cos(alpha), math.cos(beta)
        cosine, sine = sb-sa, ca-cb
        harmonic = (math.sin(2*beta)-math.sin(2*alpha))/4
        area += (radius*cx*cosine+radius*cy*sine+radius*radius*turn)/2
        mx += radius*(cx*cx*cosine+2*cx*radius*(turn/2+harmonic)
                      +radius*radius*(sb-sb**3/3-sa+sa**3/3))/2
        my += radius*(cy*cy*sine+2*cy*radius*(turn/2-harmonic)
                      +radius*radius*(-cb+cb**3/3+ca-ca**3/3))/2
    assert area > 0
    return area, (mx/area, my/area)


def model_section_integrals(row):
    points, radii = section_geometry(row['family'], row)
    area, center = section_integrals(points, radii)
    if row['family'] in HOLLOW_FAMILIES:
        h, b = (row['a'], row['a']) if row['family'] == 'SHS' else (row['h'], row['b'])
        t, radius = row['t'], row['r1']
        assert 0 < t < min(h, b)/2 and t < radius < min(h, b)/2, row
        # A constant inward offset preserves the corner centres: ri = ro - t.
        inner = (b-2*t)*(h-2*t)-(4-math.pi)*(radius-t)**2
        area -= inner
        assert math.isclose(area, 2*t*(b+h-2*t)-(4-math.pi)*(2*radius*t-t*t),
                            rel_tol=1e-12, abs_tol=1e-9)
        assert math.hypot(*center) < 1e-9
        center = (0., 0.)
    return area, center


def set_parameters(native, row):
    parameters = native.run('document.parameters.get')['parameters']
    values = {k: row[k] for k in FAMILY_PARAMETERS[row['family']]}
    for key, number in values.items():
        parameter = next((p for p in parameters if p['key'] == key), None)
        if key == 'L' and parameter is not None:
            continue
        if parameter is None:
            parameter = dict(key=key)
            parameters.append(parameter)
        labels = LABELS[key]
        if row['family'] in HOLLOW_FAMILIES and key == 'r1':
            labels = ('Vnější poloměr r1 [mm]', 'Outer radius r1 [mm]', 'Außenradius r1 [mm]', 'Rayon extérieur r1 [mm]', 'Наружный радиус r1 [mm]')
        if row['family'] == 'T' and key == 'r1':
            labels = ('Poloměr konce příruby r1 [mm]', 'Flange toe radius r1 [mm]', 'Flansch-Kantenradius r1 [mm]', 'Rayon du bord de l’aile r1 [mm]', 'Радиус края полки r1 [mm]')
        if row['family'] == 'T' and key == 'r2':
            labels = ('Poloměr konce stojiny r2 [mm]', 'Web toe radius r2 [mm]', 'Steg-Kantenradius r2 [mm]', 'Rayon du bord de l’âme r2 [mm]', 'Радиус края стенки r2 [mm]')
        parameter.update(labels=dict(zip((*LANGUAGES, 'pl', 'it'), labels)), values={'': format(number, '.12g')})
    for parameter in parameters:
        if parameter['key'] == 'standard': parameter['values'] = {'': row['standard']}
        if parameter['key'] == 'material': parameter['values'] = {'': 'S235'}
        if parameter['key'] == 'name':
            parameter['values'] = dict(zip(LANGUAGES, [row['family']+' '+q for q in (
                'profil', 'section', 'Profil', 'profilé', 'профиль')]))
    native.run('document.parameters.set', parameters=parameters)


def verify(native, row, ids):
    points, radii = section_geometry(row['family'], row)
    area, center = model_section_integrals(row)
    status = native.run('sketch.solve_status', sketch=ids['sketch'])
    assert status['remaining_degrees_of_freedom'] == 0 and status['maximum_residual'] < 1e-8, status
    assert not native.run('history.list')['calculation_errors']
    for identity, expected in zip(ids['points'], points):
        actual = native.run('sketch.entity.get', sketch=ids['sketch'], entity=identity)['entity']
        assert abs(actual['x']-expected[0]) < 1e-7 and abs(actual['y']-expected[1]) < 1e-7, (actual, expected)
    physical = native.run('document.relations.get')
    assert float(physical['parameters']['L']) == row['L'] and physical['parameters']['material'] == 'S235'
    volume = physical['model_values']['model.volume']
    mass = physical['model_values']['model.mass']
    assert math.isclose(volume, area*row['L'], rel_tol=1e-9, abs_tol=1e-5), (volume, area, row)
    assert math.isclose(mass, area*row['L']*7850e-9, rel_tol=1e-9, abs_tol=1e-9), (mass, row)
    axes = native.run('reference.list', kind='axis', owner=ids['feature'])['items']
    assert len(axes) == 2 and all('centroid:' in axis['key'] for axis in axes), axes
    for axis in axes:
        actual = native.run('reference.get', **axis)
        assert all(abs(actual['point'][i]-center[i]) < 1e-7 for i in (0, 1)), (actual, center)
        assert abs(abs(actual['direction'][2])-1) < 1e-10, actual
    return dict(area_mm2=area, centroid_mm=center, volume_mm3=volume, mass_kg=mass, axes=axes)


def author(native, row, output):
    native.run('new', type='part', name=output.stem)
    sketch = native.run('sketch.create', name='Section profile', plane='XY')['sketch']
    points, radii = section_geometry(row['family'], row)
    expressions, radius_expressions = coordinates(row['family'], row)
    segments = [native.run('sketch.segment.create', sketch=sketch, first=p,
        second=points[(i+1) % len(points)], snap_mm=1e-8)['geometry'] for i, p in enumerate(points)]
    vertices = [native.run('sketch.entity.get', sketch=sketch, entity=s)['entity']['first'] for s in segments]
    drivers = []
    for vertex, position, formulas in zip(vertices, points, expressions):
        for coordinate, axis in enumerate(('y', 'x')):
            if position[coordinate] == 0:
                native.run('sketch.constraint.create', sketch=sketch, kind='point_on_line',
                    points=[vertex], geometry=['sketch_axis:'+axis])
            else:
                dimension = native.run('sketch.dimension.create', sketch=sketch,
                    kind=('distance_x', 'distance_y')[coordinate], points=[vertex],
                    geometry=['sketch_axis:'+axis], value=position[coordinate])['dimension']
                # Axis distances retain their signed coordinate. Taking abs()
                # would move negative-side vertices across the origin on Regen.
                drivers.append((dimension, formulas[coordinate]))
    for index, radius in radii.items():
        corner = native.run('sketch.corner_fillet.create', sketch=sketch,
            first=segments[index-1], second=segments[index], radius_mm=radius)['geometry']
        dimension = native.run('sketch.dimension.create', sketch=sketch, kind='radius',
            geometry=[corner], value=radius)['dimension']
        drivers.append((dimension, radius_expressions[index]))
    side = dict(operation='extrude', length=row['L']/2, extrusion_extent='length',
                angle_degrees=90, rotation_extent='angle', draft_angle_degrees=0, targets=[])
    parameters = dict(type='modeling',
        automatic_name='Extrusion', centroid_centerline=True, symmetric=False,
        sides=[side, dict(side)])
    if row['family'] in HOLLOW_FAMILIES:
        parameters.update(result_type='thin', thin_thickness=row['t'], thin_mode='one_side')
    feature = native.run('feature.create', sketch=sketch, parameters=parameters)['container']
    body = native.run('feature.get', container=feature)['body']
    for kind, identity, name in [('part-body', body, row['family']+' section'),
                               ('part-container', feature, 'Extrusion')]:
        native.run('tree.rename', kind=kind, object=identity, name=name)
    native.run('document.material.set', properties=[dict(key='MATERIAL_NAME', value='S235'),
        dict(key='MASS_DENSITY', value='0.00000785', unit='kg/mm^3',
        descriptions=dict(zip(LANGUAGES, ('Hustota', 'Mass density', 'Dichte', 'Masse volumique', 'Плотность'))))])
    set_parameters(native, row)
    native.run('save_as', path=str(output))
    native.run('close', discard=True)
    native.run('open', path=str(output))
    saved = configparser.RawConfigParser()
    saved.read(output, encoding='utf-8')
    entries = json.loads(saved['Document']['dimension_identifiers'])['entries']
    def symbol(owner, key):
        return 'd'+str(next(e['number'] for e in entries if e['owner'] == owner and e['key'] == key))
    relations = [symbol(sketch, 'dimension:'+identity)+' = '+expression for identity, expression in drivers]
    dimensions = 'a & "x" & b & "x" & t' if row['family'] == 'UA' else (
        'h & "x" & b & "x" & s' if row['family'] == 'T' else 'h & "x" & b & "x" & s & "x" & t')
    if row['family'] in HOLLOW_FAMILIES:
        relations.append(symbol(feature, 'parameter:thin_thickness')+' = t')
        dimensions = 'a & "x" & a & "x" & t' if row['family'] == 'SHS' else 'h & "x" & b & "x" & t'
    relations += ['material = material.name', 'L = '+symbol(feature, 'parameter:side0_length')+' + '+symbol(feature, 'parameter:side1_length'),
        'stock = "'+row['family']+' " & '+dimensions+' & " - " & L', 'mass = model.mass']
    native.run('document.relations.set', relations='\n'.join(relations)+'\n')
    native.run('regenerate')
    ids = dict(sketch=sketch, feature=feature, points=vertices, dimensions=drivers)
    result = verify(native, row, ids)
    native.run('save')
    native.run('close')
    native.run('open', path=str(output))
    native.run('regenerate')
    assert verify(native, row, ids) == result
    native.run('save')
    native.run('close')
    return ids, result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data', type=Path, default=ROOT/'tools/data/stock-sections.json')
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--family', choices=tuple(FAMILY_PARAMETERS))
    parser.add_argument('--limit', type=int)
    parser.add_argument('--cli', type=Path, default=ROOT/'build/cpp-windows-release/command-audit-runtime/zima-cad-cli.exe')
    args = parser.parse_args()
    rows = json.loads(args.data.read_text(encoding='utf-8'))['sections']
    rows = [r for r in rows if not args.family or r['family'] == args.family][:args.limit]
    stage = args.stage.resolve()
    stage.mkdir(parents=True, exist_ok=True)
    manifest = []
    for row in rows:
        output = stage/row['filename']
        assert not output.exists(), output
        native = angles.api.Native(args.cli.resolve(), stage/'evidence'/output.stem,
            settings_extra='\n[Paths]\nTemplates='+str(ROOT/'config/templates').replace('\\', '/')+'\n')
        try:
            ids, result = author(native, row, output)
        finally:
            native.close()
        manifest.append(dict(**row, identities=ids, **result, sha256=hashlib.sha256(output.read_bytes()).hexdigest()))
        (stage/'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
        print('Verified '+output.name, flush=True)


if __name__ == '__main__':
    main()
