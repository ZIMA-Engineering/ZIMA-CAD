"""Author seated circlips and E-clips from the reference dimensions in millimetres.

The groove is the cylindrical contact, not the free diameter of the ring.
Ear blends, split clearance, eccentricity and E-clip reliefs are illustrative.
Run outside the library, then install the verified stage with install-ring-library.py.
"""
import argparse
import configparser
import csv
from dataclasses import dataclass
import hashlib
import json
from math import asin, atan2, cos, pi, sin, sqrt, tau
import os
from pathlib import Path
import runpy
import struct

PINS = runpy.run_path(str(Path(__file__).with_name('generate-pin-library.py')))
ROOT, LANGS = PINS['ROOT'], PINS['LANGS']
LIB = PINS['LIB'].parent / '02-RETAINERS'
FAMILIES = {
    '04-E-CLIPS': ('6799', '022929', 'EC',
        'Třmenový kroužek|E-clip|Sicherungsscheibe für Wellen|Anneau en E|Стопорная шайба типа E|Pierścień osadczy typu E|Anello di arresto a E'),
    '05-SHAFTS': ('471', '022930', 'ESR',
        'Pojistný kroužek pro hřídel|External circlip|Sicherungsring für Wellen|Circlip extérieur|Стопорное кольцо для вала|Pierścień osadczy zewnętrzny|Anello di arresto per alberi'),
    '06-BORES': ('472', '022931', 'ISR',
        'Pojistný kroužek pro díru|Internal circlip|Sicherungsring für Bohrungen|Circlip intérieur|Стопорное кольцо для отверстия|Pierścień osadczy wewnętrzny|Anello di arresto per fori')
}


@dataclass(frozen=True)
class Ring:
    series: str
    size: float
    host: float
    host_max: float
    s: float
    groove: float
    free_diameter: float
    a: float
    b: float
    hole: float
    m: float
    m_max: float
    n: float
    steel_g: float
    bronze_g: float
    s_tol: float
    envelope: float

    @property
    def folder(self):
        return next(key for key, f in FAMILIES.items() if self.series in f[:2])

    @property
    def standard(self):
        return ('ČSN 02 ' + self.series[2:] if self.series.startswith('02')
                else 'DIN ' + self.series)

    @property
    def stem(self):
        code = FAMILIES[self.folder][2]
        prefix = 'CSN' if self.series.startswith('02') else 'DIN'
        whole, point, fraction = f'{self.size:g}'.partition('.')
        diameter = whole.zfill(3) + point + fraction
        return f'{code}-{prefix}{self.series}-D{diameter}x{self.s:g}'

    def fields(self):
        return dict(name=dict(zip(LANGS, FAMILIES[self.folder][3].split('|'))),
                    material={'': 'Spring steel'}, standard={'': self.standard}, quantity={'': '-'})


def variants():
    with Path(__file__).with_name('retaining-rings.csv').open(encoding='utf-8') as stream:
        for record in csv.DictReader(stream):
            row = Ring(record.pop('series'), **{k: float(v or 0) for k, v in record.items()})
            assert row.m > row.s > 0 and row.n > 0 and row.a > 0
            if row.hole:
                sign = 1 if row.folder == '05-SHAFTS' else -1
                assert (row.host-row.groove)*sign > 0 and (row.groove-row.free_diameter)*sign >= 0
                assert row.a > row.hole and row.host == row.size and row.b > 0
            else:
                assert row.a < row.size == row.groove < row.host < row.host_max <= row.free_diameter
            yield row


# Complex numbers give exact planar rotations without tessellating any edge.
def dot(a, b):
    return (a.conjugate()*b).real


def unit(theta):
    return complex(cos(theta), sin(theta))


def shoulder(p, q, center):
    """Two tangent arcs from the lug into the eccentric band."""
    t0 = 1j*p/abs(p)
    t1 = 1j*(q-center)/abs(q-center)
    v = q-p
    a = abs(t0-t1)**2
    b = 2*dot(v, t0+t1)
    distance = 2*abs(v)**2/(b+sqrt(b*b + 4*a*abs(v)**2))
    join = (p+q+distance*(t0-t1))/2

    def arc(x, t):
        chord = join-x
        radius = abs(chord)**2/(2*dot(1j*t, chord))
        return x + 1j*t*radius, radius < 0

    return [(p, join, *arc(p, t0)), (join, q, *arc(q, t1))]


def circlip(row):
    # The band is widest opposite the opening. The contact remains concentric.
    sign = 1 if row.folder == '05-SHAFTS' else -1
    r, a, b, d = row.groove/2, row.a, row.b, row.hole
    offset = max(.24*b, (b-.84*a)/2)
    center = 1j*sign*offset
    radius = r+sign*(b-offset)
    eye = r+sign*a/2
    tab = r+sign*a
    gap = asin(.32*d/r)
    half = asin(.82*d/eye)
    start, stop = gap-pi/2, gap-pi/2+2*half
    angle = stop+min(.52*b/r, .36)
    u = unit(angle)
    projection = dot(u, center)
    q = u*(projection+sqrt(radius**2-abs(center)**2+projection**2))
    p = tab*unit(stop)
    hole = eye*unit(start+half)
    right = [(r*unit(start), tab*unit(start), None, False),
             (tab*unit(start), p, 0j, False), *shoulder(p, q, center)]
    edges = [*right, (q, -q.conjugate(), center, False)]
    for x, y, c, cw in reversed(right):
        edges.append((-y.conjugate(), -x.conjugate(), None if c is None else -c.conjugate(), cw))
    edges.append((edges[-1][1], edges[0][0], 0j, True))
    return edges, [(hole, d), (-hole.conjugate(), d)]


def e_clip(row):
    # Three cylindrical seats. Round both corners of each open relief.
    r, outer = row.groove/2, row.free_diameter/2
    relief = r+.57*(outer-r)
    fillet = .27*(relief-r)
    alpha = asin(fillet/(relief-fillet))
    reach = sqrt(relief**2-2*relief*fillet)
    lip = -1j*unit(asin(row.a/(2*r)))
    tip = lip*unit(-.13)
    edges = [(outer*tip, r*lip, None, False)]
    for first, last in ((.10, pi/2-.24), (pi/2+.24, pi-.10)):
        u, v = unit(first), unit(last)
        start, end = u*unit(alpha), v*unit(-alpha)
        edges.extend([(edges[-1][1], r*u, 0j, False),
                      (r*u, reach*u, None, False),
                      (reach*u, relief*start, (relief-fillet)*start, False),
                      (relief*start, relief*end, 0j, False),
                      (relief*end, reach*v, (relief-fillet)*end, False),
                      (reach*v, r*v, None, False)])
    edges.extend([(edges[-1][1], -r*lip.conjugate(), 0j, False),
                  (-r*lip.conjugate(), -outer*tip.conjugate(), None, False),
                  (-outer*tip.conjugate(), outer*tip, 0j, True)])
    return edges, []


def section_area(edges, holes):
    # Signed boundary integral including the circular segments.
    area = 0.
    for i, (p, q, center, clockwise) in enumerate(edges):
        assert abs(edges[i-1][1]-p) < 1e-8
        area += (p.conjugate()*q).imag
        if center is not None:
            v, w = p-center, q-center
            assert abs(abs(v)-abs(w)) < 1e-8
            theta = atan2((v.conjugate()*w).imag, dot(v, w))
            if clockwise != (theta < 0):
                theta += -tau if clockwise else tau
            area += abs(v)**2*(theta-sin(theta))
    return abs(area)/2-sum(pi*d*d/4 for _, d in holes)

def xy(z):
    return [z.real, z.imag]


def profile(run, row, edges, holes):
    sk = run('sketch.create', name='Seated profile', plane='XY')['sketch']
    points = {}
    for p, q, center, cw in edges:
        if center is None:
            curve = run('sketch.segment.create', sketch=sk, first=xy(p), second=xy(q), snap_mm=1e-8)
        else:
            curve = run('sketch.arc.create', sketch=sk, start=xy(p), end=xy(q), center=xy(center),
                        clockwise=cw, snap_mm=1e-8)
        obj = run('sketch.entity.get', sketch=sk, entity=curve['geometry'])['entity']
        for key in ('first','second','start','end','center'):
            if key in obj:
                points[obj[key]] = True
    for point in points:
        run('sketch.point.fixed', sketch=sk, point=point, fixed=True)
    for center, diameter in holes:
        circle = run('sketch.circle.create', sketch=sk, center=xy(center), radius_mm=diameter/2, snap_mm=1e-8)['geometry']
        point = run('sketch.entity.get', sketch=sk, entity=circle)['entity']['center']
        run('sketch.point.fixed', sketch=sk, point=point, fixed=True)
        run('sketch.dimension.create', sketch=sk, kind='diameter', geometry=[circle], value=diameter)
    status = run('sketch.solve_status', sketch=sk)
    assert status['remaining_degrees_of_freedom']==0 and status['maximum_residual']<1e-8, status
    side = PINS['side']
    extrude = dict(side('extrude'), length=row.s/2)
    return run('feature.create', sketch=sk, parameters=dict(symmetric=True, sides=[extrude, side('none')]))['container']


def author(native, row, path):
    run = native.run
    path.parent.mkdir(parents=True, exist_ok=True)
    run('new', type='part', name='Blank-'+path.stem)
    edges, holes = circlip(row) if row.hole else e_clip(row)
    expected = section_area(edges, holes)*row.s
    feature = profile(run, row, edges, holes)
    run('document.material.set', properties=[dict(key='MATERIAL_NAME', value='Spring steel'),
        dict(key='MASS_DENSITY', value='7.85e-6', unit='kg/mm^3',
             descriptions=dict(zip(LANGS, ('Hustota','Mass density','Massendichte','Masse volumique','Плотность','Gęstość','Densità'))))])
    run('document.settings.set', precision={'decimal_places': 9})
    params = run('document.parameters.get')['parameters']
    fields = row.fields()
    for p in params:
        if p['key'] in fields:
            p['values'] = fields[p['key']]
    PINS['localize'](params)
    run('document.parameters.set', parameters=params)
    run('save_as', path=str(path))
    run('close', discard=True)
    run('open', path=str(path))
    config = configparser.RawConfigParser()
    config.read(path, encoding='utf-8')
    entries = json.loads(config['Document']['dimension_identifiers'])['entries']
    length = next(e['number'] for e in entries if e['owner']==feature and e['key']=='parameter:side0_length')
    run('document.relations.set', relations=f'mass = model.mass\nstock = "Ø{row.size:g}x" & (2 * d{length})\n')
    for _ in range(2):
        run('regenerate')
        assert not run('history.list')['calculation_errors']
        run('save')
        run('close')
        run('open', path=str(path))
    physical = run('body_properties.create')
    run('undo')
    actual = physical['volume_mm3']
    assert expected>0 and abs(actual-expected)<max(1e-7,expected*1e-8), (actual,expected,path)
    assert abs(physical['density_kg_mm3']-7.85e-6)<1e-14
    assert abs(physical['mass_kg']-actual*7.85e-6)<1e-9
    run('save')
    params = {p['key']: p['values'] for p in run('document.parameters.get')['parameters']}
    assert params['stock']['']==f'Ø{row.size:g}x{row.s:g}', params['stock']
    assert all(params[k]==v for k,v in fields.items()), params
    assert abs(float(params['mass'][''])-physical['mass_kg'])<1e-9, params['mass']
    run('close')
    return dict(model=path.name, volume=actual, mass=physical['mass_kg'], stock=params['stock'][''])

def thumbnail(native, row, path, output):
    # The Drawing exporter consumes the saved solid. Keep both lugs visible.
    digest = hashlib.sha256(path.read_bytes()).digest()
    run = native.run
    source = next(doc['id'] for doc in run('open', path=str(path)) if doc['active'])
    run('new', type='drawing', name='Preview-'+row.stem)
    sheet = run('drawing.sheet.list')['items'][0]
    cx, cy = sheet['width_mm']/2, sheet['height_mm']/2
    diameter = (row.free_diameter if not row.hole else
                row.groove+2*max(row.a,row.b) if row.folder=='05-SHAFTS' else row.groove)
    c, s = cos(.38), sin(.38)
    camera = {'horizontal': [c,-s,0], 'vertical': [.8*s,.8*c,.6], 'depth': [-.6*s,-.6*c,.8]}
    run('drawing.view.create', sheet=sheet['sheet'], source=source, camera=camera,
        x_mm=cx, y_mm=cy, scale=min(87/diameter,65/(.8*diameter+.6*row.s)),
        display_style='shaded_with_edges')
    output.parent.mkdir(parents=True, exist_ok=True)
    run('export.image', path=str(output), sheet=sheet['sheet'], dpi=81.28, overwrite=True,
        crop_mm=[cx-50,cy-37.5,100,75])
    run('close', discard=True)
    run('close')
    image = output.read_bytes()
    assert image[:8]==b'\x89PNG\r\n\x1a\n' and struct.unpack('>II',image[16:24])==(320,240)
    assert hashlib.sha256(path.read_bytes()).digest()==digest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, default=ROOT/'build/cpp-windows-release/command-audit-runtime/zima-cad-cli.exe')
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--series', choices=[s for f in FAMILIES.values() for s in f[:2]])
    args = parser.parse_args()
    stage = args.stage.resolve()
    if not __debug__ or stage.is_relative_to(ROOT/'config'):
        raise ValueError('Use a fresh staging directory and enable assertions')
    evidence = stage/'validation'/(args.series or 'all')
    rows = [r for r in variants() if not args.series or r.series==args.series]
    assert len({r.stem.lower() for r in rows})==len(rows)
    native = PINS['Native'](args.cli.resolve(), evidence,
        settings_extra='\n[Paths]\nTemplates='+(ROOT/'config/templates').as_posix()+'\n')
    native.log.close()
    native.log = open(os.devnull, 'w', encoding='utf-8')
    try:
        with (evidence/'results.jsonl').open('x', encoding='utf-8') as out:
            for row in rows:
                part = stage/row.folder/(row.stem+'.prtz')
                assert not part.exists(), part
                print(row.stem, flush=True)
                record = author(native, row, part)
                image = part.parent/'0000-index/thumbnails'/(part.name+'.png')
                thumbnail(native, row, part, image)
                record['sha256'] = hashlib.sha256(part.read_bytes()).hexdigest()
                record['png'] = hashlib.sha256(image.read_bytes()).hexdigest()
                print(json.dumps(record, ensure_ascii=False), file=out, flush=True)
    finally:
        native.close()


if __name__ == '__main__':
    main()
