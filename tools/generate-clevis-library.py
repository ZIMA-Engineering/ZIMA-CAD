"""Author representative clevis pins from the existing reference tables."""
import argparse
import configparser
from dataclasses import dataclass
import hashlib
import json
import math
from pathlib import Path
import runpy

PINS = runpy.run_path(str(Path(__file__).with_name('generate-pin-library.py')))
thumbnail = runpy.run_path(str(Path(__file__).with_name('render-pin-library.py')))['thumbnail']
ROOT, LANGS = PINS['ROOT'], PINS['LANGS']
LIB = PINS['LIB'].parent / '01-CLEVIS'
FAMILIES = {
    '01-HEADED': ('ISO 2341', 'Čep s hlavou|Headed clevis pin|Bolzen mit Kopf|Axe à tête|Палец с головкой|Sworzeń z łbem|Perno con testa'),
    '02-HEADLESS': ('ISO 2340', 'Čep bez hlavy|Headless clevis pin|Bolzen ohne Kopf|Axe sans tête|Палец без головки|Sworzeń bez łba|Perno senza testa'),
    '03-CSN': ('ČSN 02 2101', 'Hladký čep|Plain pin|Glatter Bolzen|Axe lisse|Гладкий палец|Sworzeń gładki|Perno liscio'),
}


@dataclass(frozen=True)
class Pin:
    folder: str
    form: str
    d: float
    length: float
    head: float
    k: float
    chamfer: float
    edge: float
    hole: float

    @property
    def stem(self):
        def number(x):
            whole, dot, fraction = f'{x:g}'.partition('.')
            return whole.zfill(3) + dot + fraction
        code = FAMILIES[self.folder][0].replace(' ', '').replace('Č','C')
        form = '-'+self.form if self.form else ''
        return f'CP-{code}{form}-D{number(self.d)}x{number(self.length)}'

    @property
    def stock(self):
        return f'Ø{self.head or self.d:g}x{self.length+self.k:g}'

    def fields(self):
        standard, names = FAMILIES[self.folder]
        suffix = f' {self.form}' if self.form else ''
        return dict(name={lang:f'{name}{suffix} {self.d:g}×{self.length:g}' for lang,name in zip(LANGS,names.split('|'))},
                    standard={'':standard}, material={'':'Steel'}, quantity={'':'-'})


def variants():
    source = json.loads((ROOT/'tools/data/remaining-source-tables.json').read_text(encoding='utf-8'))
    for folder in FAMILIES:
        key = '07-PINS-RETAINERS-DOWELS/01-CLEVIS/'+folder
        for row in source[key]['tables'][-1][1:]:
            def val(i):
                return float(row[i].replace(',', '.'))
            d = val(0)
            headed = folder=='01-HEADED'
            plain = folder=='03-CSN'
            head,k = (val(1),val(4)) if headed else (0.,0.)
            edge,hole = (0.,0.) if plain else (val(5),val(6)) if headed else (val(2),val(3))
            limits = row[7 if plain else 8 if headed else 4]
            if limits.startswith('přes '):
                lengths = [float(limits.split()[1])+10, 5*d]
            else:
                bounds = list(map(float,limits.split(' až ')))
                lengths = [*bounds, min(bounds[-1], max(bounds[0],5*d))]
            # Use a conservative 45 degree end break within the published
            # limit. The plain historical series uses square ends.
            c = 0. if plain else min(val(2 if headed else 1)/2,d/6)
            for form in ([''] if plain else ['A','B']):
                for length in sorted(set(lengths)):
                    if form=='B':
                        assert edge-hole/2>c and length>2*edge+hole
                    yield Pin(folder,form,d,length,head,k,c,edge,hole if form=='B' else 0.)


def cross_holes(run, pin):
    if not pin.hole:
        return None
    sk = run('sketch.create', name='Split pin holes', plane='XZ')['sketch']
    for z in ([pin.k+pin.length-pin.edge] if pin.head else [pin.edge,pin.length-pin.edge]):
        hole = run('sketch.circle.create',sketch=sk,center=[0,-z],radius_mm=pin.hole/2)['geometry']
        center = run('sketch.entity.get',sketch=sk,entity=hole)['entity']['center']
        run('sketch.constraint.create',sketch=sk,kind='point_on_line',points=[center],geometry=['sketch_axis:y'])
        end = run('sketch.dimension.create',sketch=sk,kind='distance_y',points=[center],
                  geometry=['sketch_axis:x'],value=z)['dimension']
        run('sketch.dimension.create',sketch=sk,kind='diameter',geometry=[hole],value=pin.hole)
    assert run('sketch.solve_status',sketch=sk)['remaining_degrees_of_freedom']==0
    side = dict(PINS['side']('extrude'),extrusion_extent='through_all',length=pin.d)
    run('feature.create',sketch=sk,combine='subtract',parameters=dict(type='modeling',symmetric=False,sides=[side,side]))
    return sk,end


def volume(pin):
    r, h, c = pin.d/2, pin.hole/2, pin.chamfer
    total = math.pi*((pin.head/2)**2*pin.k + r*r*pin.length)
    total -= (1 if pin.head else 2)*math.pi*c*c*(r-c/3)
    if h:
        # Integrate the intersection of two perpendicular cylinders using
        # x = h sin(t). No cylindrical through-hole approximation.
        n = 256
        step = math.pi/2/n
        removed = 8*h*h*step*math.fsum(math.cos(t)**2*math.sqrt(r*r-(h*math.sin(t))**2)
            for t in ((j+.5)*step for j in range(n)))
        total -= removed*(1 if pin.head else 2)
    return total


def author(native,pin,path):
    run = native.run
    path.parent.mkdir(parents=True,exist_ok=True)
    run('new',type='part',name='Blank-'+pin.stem)
    r,k,c = pin.d/2,pin.k,pin.chamfer
    end = k+pin.length
    points = [(0,0)]
    if k:
        points += [(pin.head/2,0),(pin.head/2,k),(r,k)]
    elif c:
        points += [(r-c,0),(r,c)]
    else:
        points += [(r,0)]
    shaft = len(points)-1
    points += [(r,end-c),(r-c,end)] if c else [(r,end)]
    points.append((0,end))
    sk,dims,_ = PINS['meridian'](native,points,{},360)
    last = cross_holes(run,pin)
    run('document.material.set',properties=[dict(key='MATERIAL_NAME',value='Steel'),
        dict(key='MASS_DENSITY',value='7.85e-6',unit='kg/mm^3',
             descriptions=dict(zip(LANGS,('Hustota','Mass density','Massendichte','Masse volumique','Плотность','Gęstość','Densità'))))])
    run('document.settings.set',precision={'decimal_places':9})
    params = run('document.parameters.get')['parameters']
    for p in params:
        if p['key'] in pin.fields():
            p['values'] = pin.fields()[p['key']]
    PINS['localize'](params)
    run('document.parameters.set',parameters=params)
    run('save_as',path=str(path))
    run('close',discard=True)
    run('open',path=str(path))
    config = configparser.RawConfigParser()
    config.read(path,encoding='utf-8')
    entries = json.loads(config['Document']['dimension_identifiers'])['entries']
    def symbol(owner,dim):
        return 'd'+str(next(e['number'] for e in entries if e['owner']==owner and e['key']=='dimension:'+dim))
    radius = symbol(sk,dims[1 if k else shaft,0])
    length = symbol(sk,dims[len(points)-1,1])
    relations = ['mass = model.mass', f'stock = "Ø" & (2 * {radius}) & "x" & {length}']
    if c:
        relations.append(f'{symbol(sk,dims[shaft+1,1])} = {length} - {c:g}')
    if last:
        relations.append(f'{symbol(*last)} = {length} - {pin.edge:g}')
    run('document.relations.set',relations='\n'.join(relations)+'\n')
    for _ in range(2):
        run('regenerate')
        assert not run('history.list')['calculation_errors']
        run('save')
        run('close')
        run('open',path=str(path))
    physical = run('body_properties.create')
    run('undo')
    actual = physical['volume_mm3']
    assert abs(actual-volume(pin))<max(1e-6,volume(pin)*2e-6),(actual,volume(pin),pin)
    assert abs(physical['density_kg_mm3']-7.85e-6)<1e-14
    assert abs(physical['mass_kg']-actual*7.85e-6)<1e-9
    run('save')
    params = {p['key']:p['values'] for p in run('document.parameters.get')['parameters']}
    assert params['stock']['']==pin.stock,params
    assert all(params[k]==v for k,v in pin.fields().items())
    assert abs(float(params['mass'][''])-physical['mass_kg'])<1e-9
    run('close')
    return dict(model=path.name,volume=actual,mass=physical['mass_kg'],stock=pin.stock)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli',type=Path,default=ROOT/'build/cpp-windows-release/command-audit-runtime/zima-cad-cli.exe')
    parser.add_argument('--stage',type=Path,required=True)
    parser.add_argument('--family',choices=FAMILIES)
    parser.add_argument('--sample',action='store_true')
    args = parser.parse_args()
    stage = args.stage.resolve()
    if not __debug__ or stage.is_relative_to(ROOT/'config'):
        raise ValueError('Use separate staging directories and enable assertions')
    evidence = stage/'validation'/(args.family or 'all')
    native = PINS['Native'](args.cli.resolve(),evidence,
        settings_extra='\n[Paths]\nTemplates='+(ROOT/'config/templates').as_posix()+'\n')
    try:
        with (evidence/'results.jsonl').open('x',encoding='utf-8') as out:
            for pin in variants():
                if args.family and pin.folder!=args.family:
                    continue
                if args.sample and not (pin.d==20 and pin.length==100):
                    continue
                path = stage/pin.folder/(pin.stem+'.prtz')
                assert not path.exists(),path
                print(pin.stem,flush=True)
                record = author(native,pin,path)
                image = path.parent/'0000-index/thumbnails'/(path.name+'.png')
                thumbnail(native,path,image,pin.head or pin.d,pin.length+pin.k)
                record['sha256'] = hashlib.sha256(path.read_bytes()).hexdigest()
                record['png'] = hashlib.sha256(image.read_bytes()).hexdigest()
                print(json.dumps(record,ensure_ascii=False),file=out,flush=True)
    finally:
        native.close()


if __name__=='__main__':
    main()
