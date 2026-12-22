"""Generate and validate native pin Parts from the engineering table size matrices.

Use --stage outside config/lib. The existing mechanical tables remain the size
source. Only '+' combinations are authored. See doc/verification/20261213-pins.md
for the drawing conventions and limits of these representative CAD envelopes.
"""
import argparse
import configparser
import json
import math
from pathlib import Path
import re
import runpy

ROOT = Path(__file__).resolve().parents[1]
LIB = ROOT / 'config/lib/02-ENGINEERING-TABLES/07-PINS-RETAINERS-DOWELS/03-DOWELS'
Native = runpy.run_path(str(ROOT / 'tools/generate-fastener-library.py'))['Native']
LANGS = ('cs','en','de','fr','ru','pl','it')
ISO = [8734,2338,8733,2339,8736,8737,8752]
CODES = ['HDP','DP','ITDP','TP','ITTP','ETTP','SSP']
NAMES = [
    'Kalený válcový kolík|Hardened parallel pin|Gehärteter Zylinderstift|Goupille cylindrique trempée|Закалённый цилиндрический штифт|Kołek walcowy hartowany|Spina cilindrica temprata',
    'Nekalený válcový kolík|Unhardened parallel pin|Ungehärteter Zylinderstift|Goupille cylindrique non trempée|Незакалённый цилиндрический штифт|Kołek walcowy niehartowany|Spina cilindrica non temprata',
    'Válcový kolík s vnitřním závitem|Parallel pin with internal thread|Zylinderstift mit Innengewinde|Goupille cylindrique taraudée|Цилиндрический штифт с внутренней резьбой|Kołek walcowy z gwintem wewnętrznym|Spina cilindrica con filettatura interna',
    'Kuželový kolík|Taper pin|Kegelstift|Goupille conique|Конический штифт|Kołek stożkowy|Spina conica',
    'Kuželový kolík s vnitřním závitem|Taper pin with internal thread|Kegelstift mit Innengewinde|Goupille conique taraudée|Конический штифт с внутренней резьбой|Kołek stożkowy z gwintem wewnętrznym|Spina conica con filettatura interna',
    'Kuželový kolík s vnějším závitem|Taper pin with external thread|Kegelstift mit Außengewinde|Goupille conique filetée|Конический штифт с наружной резьбой|Kołek stożkowy z gwintem zewnętrznym|Spina conica con filettatura esterna',
    'Pružný kolík s drážkou|Slotted spring pin|Geschlitzter Spannstift|Goupille élastique fendue|Пружинный разрезной штифт|Kołek sprężysty rozcięty|Spina elastica intagliata',
]


LABELS = {
    'name': 'Název|Name|Name|Nom|Наименование|Nazwa|Nome',
    'stock': 'Polotovar|Stock|Rohteil|Ébauche|Заготовка|Półfabrykat|Grezzo',
    'standard': 'Norma|Standard|Norm|Norme|Стандарт|Norma|Norma',
    'material': 'Materiál|Material|Material|Matériau|Материал|Materiał|Materiale',
    'quantity': 'Množství|Quantity|Menge|Quantité|Количество|Ilość|Quantità',
    'mass': 'Hmotnost [kg]|Mass [kg]|Masse [kg]|Masse [kg]|Масса [kg]|Masa [kg]|Massa [kg]',
}


def pin_filename(i, d, length):
    if not (0 < d < 100 and float(f'{d:.1f}') == d and 0 < length < 1000 and int(length) == length):
        raise ValueError(f'Unsupported pin size {d} x {length}')
    return f'{CODES[i]}-ISO{ISO[i]}-D{d:04.1f}x{int(length):03d}.prtz'


def localize(params):
    for p in params:
        if p['key'] in LABELS:
            p['labels'] = dict(zip(LANGS, LABELS[p['key']].split('|')))


def tables(path):
    html = path.read_text(encoding='utf-8')
    for section in re.findall(r'<table.*?>(.*?)</table>', html, re.S):
        yield [[' '.join(re.sub('<[^>]*>', '', cell).split())
                for cell in re.findall(r'<t[dh][^>]*>(.*?)</t[dh]>', row, re.S)]
               for row in re.findall(r'<tr.*?>(.*?)</tr>', section, re.S)]


def variants():
    def number(x):
        return float(x.strip('()M').replace(',', '.'))
    for i, folder in enumerate(sorted(p for p in LIB.iterdir() if re.match('0[1-7]-',p.name))):
        data = list(tables(folder / '0000-index/index_en.html'))
        dims = {}
        for rows in data[:2 if i in (1,3,6) else 1]:
            if i==0: rows=rows[:3]
            for col in list(zip(*rows))[1 if i in (1,3,6) else 2:]:
                dims[number(col[0])] = [number(x) for x in col[1:] if x not in ('-','—')]
        lengths = [data[0][6:]] if i==0 else [t[1:] for t in (data[2:4] if i==6 else [data[2 if i in (1,3) else 1]])]
        for j, matrix in enumerate(lengths):
            sizes = list(dims) if i==0 else [number(x) for x in data[(2 if i in (1,3,6) else 1)+j][0][2:]]
            for row in matrix:
                assert len(row)==2+len(sizes),row
                for d, flag in zip(sizes,row[2:]):
                    if flag!='+':
                        continue
                    length=number(row[0])
                    yield i, folder.name, d, length, dims[d]


def profile(i,d,length,values):
    # X is the radius, Y is the distance from the seating end along the pin.
    r=d/2
    taper=0.01 if i in (3,4,5) else 0
    angle=360
    arcs={}
    if i==6:
        minimum,maximum,_,cmin,cmax,s=values[:6]
        outer=(minimum+maximum)/4
        bore=outer-s
        chamfer=(cmin+cmax)/2
        tip=r-min(.05*d,(r-bore)/2)
        assert bore<tip<outer and length>2*chamfer
        # The free-state slit accommodates the nominal compression.
        angle=360*(r-s/2)/(outer-s/2)-2
        points=[(bore,0),(tip,0),(outer,chamfer),(outer,length-chamfer),(tip,length),(bore,length)]
        return points,arcs,angle,2
    if i==5:
        a,thread,pitch,_,b,_,neck,_,z=values
        assert b+a<length and z<thread/2
        points=[(0,0),(thread/2-z,0),(thread/2,z),(thread/2,b),(neck/2,b),
                (neck/2,b+a),(r,b+a),(r+taper*(length-b-a),length),(0,length)]
        return points,arcs,angle,6
    a=values[0]
    if i==3:
        # Nominal taper at the small end. Both spherical caps meet the cone.
        small=r+taper*a
        large=r+taper*(length-a)
        points=[(0,0),(small,a),(large,length-a),(0,length)]
        arcs={0:(small**2+a**2)/(2*a),2:length-(large**2+a**2)/(2*a)}
        return points,arcs,angle,1
    if i==4:
        outer=r+length*taper
        points=[(0,0),(outer-a,0),(outer-taper*a,a),(r+taper*a,length-a),(0,length)]
        arcs={3:length-((r+taper*a)**2+a**2)/(2*a)}
        mouth,t3=values[4]/2,values[6]
        points=[(0,t3),(mouth,t3),(mouth,0)]+points[1:]
        return points,{5:arcs[3]},angle,5
    c=values[1]
    if i==0:
        points=[(0,0),(r-c*math.tan(math.pi/12),0),(r,c),(r,length-a),(0,length)]
        arcs={3:length-(r*r+a*a)/(2*a)}
    else:
        start=a if i==2 else c
        points=[(0,0),(r-start*math.tan(math.pi/12),0),(r,start),
                (r,length-c),(r-c*math.tan(math.pi/12),length),(0,length)]
    if i==2:
        mouth,t3=values[5]/2,values[7]
        points=[(0,t3),(mouth,t3),(mouth,0)]+points[1:]
        return points,arcs,angle,4
    return points,arcs,angle,2


def side(operation):
    return dict(operation=operation,length=1,extrusion_extent='length',angle_degrees=90,
                rotation_extent='angle',draft_angle_degrees=0,targets=[])


def thread(native,i,v,feature):
    run=native.run
    if i in (2,4):
        offset=1 if i==4 else 2
        size,pitch,t1,mouth,t2,t3=v[offset:offset+6]
        data=run('opening.create',type='metric',designation=f'M{size:g}',bore_end='length',
                 thread_end='length',bore_length_mm=t2-t3,thread_length_mm=t1,runout_pitch_factor=0,
                 chamfer_enabled=False,drill_point_enabled=False,placement=dict(z=t3))
        return data
    if i==5:
        _,size,pitch,_,b,_,_,_,z=v
        faces=[]
        def ref(r):
            return dict(owner=r['owner'],key=r['key'])
        for r in run('reference.list',kind='face',owner=feature)['items']:
            surface=run('reference.get',kind='face',**ref(r),limit=1).get('surface')
            if surface:
                faces.append((ref(r),surface))
        cylinder=next(r for r,s in faces if s['kind']=='cylinder' and abs(s['radius_mm']-size/2)<1e-6)
        start=next(r for r,s in faces if s['kind']=='plane' and abs(s['origin'][2])<1e-6)
        cone=next(r for r,s in faces if s['kind']=='cone' and abs(s['origin'][2])<z+.001)
        return run('shaft_thread.create',cylinder=cylinder,start=start,chamfer=cone,designation=f'M{size:g}',
                   length_mm=b,end_condition='length',runout_enabled=False,runout_pitch_factor=0)

def meridian(native,points,arcs,angle):
    run=native.run
    sk=run('sketch.create',name='Pin meridian',plane='XZ')['sketch']
    pts=[[x,-y] for x,y in points]
    segments={}
    def entity(key):
        return run('sketch.entity.get',sketch=sk,entity=key)['entity']
    for i,p in enumerate(pts):
        if i not in arcs:
            segments[i]=run('sketch.segment.create',sketch=sk,first=p,second=pts[(i+1)%len(pts)],snap_mm=1e-8)['geometry']
    ends={}
    for i,key in segments.items():
        line=entity(key)
        ends[i]=line['first']
        ends[(i+1)%len(pts)]=line['second']
    cap_base={}
    for i,center in arcs.items():
        arc=run('sketch.arc.create',sketch=sk,center=[0,-center],start=pts[i],end=pts[i+1],
                clockwise=True,snap_mm=1e-8)['geometry']
        run('sketch.constraint.create',sketch=sk,kind='point_on_line',points=[entity(arc)['center']],geometry=['sketch_axis:y'])
        cap_base[i if i else 1]=(arc,abs(points[i+1 if i else 0][1]-center))
    dims={}
    for i,p in enumerate(pts):
        for coord,val in enumerate(p):
            axis='sketch_axis:'+('y' if coord==0 else 'x')
            prior=(i-1)%len(pts)
            if coord==1 and i in cap_base:
                arc,radius=cap_base[i]
                run('sketch.dimension.create',sketch=sk,kind='radius',geometry=[arc],value=radius)
            elif val==0:
                run('sketch.constraint.create',sketch=sk,kind='point_on_line',points=[ends[i]],geometry=[axis])
            elif i and pts[prior][coord]==val and prior in segments:
                run('sketch.constraint.create',sketch=sk,kind='vertical' if coord==0 else 'horizontal',geometry=[segments[prior]])
                dims[i,coord]=dims[prior,coord]
            else:
                dims[i,coord]=run('sketch.dimension.create',sketch=sk,kind='distance_x' if coord==0 else 'distance_y',
                                    points=[ends[i]],geometry=[axis],value=abs(val))['dimension']
    axis=run('sketch.segment.create',sketch=sk,first=[0,.123456789],second=[0,1.123456789],construction=True)['geometry']
    run('sketch.segment.centerline',sketch=sk,segment=axis,centerline=True)
    run('sketch.constraint.create',sketch=sk,kind='point_reference',points=[entity(axis)['first'],'sketch_origin'])
    run('sketch.constraint.create',sketch=sk,kind='vertical',geometry=[axis])
    run('sketch.dimension.create',sketch=sk,kind='distance',geometry=[axis],value=1)
    status=run('sketch.solve_status',sketch=sk)
    assert status['remaining_degrees_of_freedom']==0 and status['maximum_residual']<1e-8,status
    turn=side('revolution')
    turn.update(rotation_extent='full' if angle==360 else 'angle',angle_degrees=angle)
    feature=run('feature.create',sketch=sk,parameters=dict(axis_segment_id=axis,symmetric=False,sides=[turn,side('none')]))['container']
    return sk,dims,feature

def independent_volume(points,arcs,angle,opening):
    # Signed volume of frusta, with spherical caps integrated analytically.
    volume=0
    for j,(r,h) in enumerate(points):
        b,z=points[(j+1)%len(points)]
        if j in arcs:
            volume+=math.pi*(z-h)*(3*max(r,b)**2+(z-h)**2)/6
        else:
            volume+=math.pi*(z-h)*(r*r+r*b+b*b)/3
    if opening:
        r=opening['bore_diameter_mm']/2
        c=0
        volume-=math.pi*(r*r*opening['bore_length_mm']+c*c*(r+c/3))
    return volume*angle/360


def author(native,row,stage):
    i,folder,d,length,values=row
    run=native.run
    path=stage/folder/pin_filename(i,d,length)
    path.parent.mkdir(parents=True,exist_ok=True)
    run('new',type='part',name='Blank-'+path.stem)
    points,arcs,angle,size=profile(i,d,length,values)
    sk,dims,feature=meridian(native,points,arcs,angle)
    th=thread(native,i,values,feature)
    if th:
        assert th['designation']==f'M{values[2 if i==2 else 1]:g}'
        assert abs(th['pitch_mm']-values[3 if i==2 else 2])<1e-8
    expected=independent_volume(points,arcs,angle,th if i in (2,4) else None)
    material='Spring steel' if i==6 else 'Hardened steel' if i==0 else 'Steel'
    run('document.material.set',properties=[dict(key='MATERIAL_NAME',value=material),
        dict(key='MASS_DENSITY',value='7.85e-6',unit='kg/mm^3',
             descriptions=dict(zip(LANGS,('Hustota','Mass density','Massendichte','Masse volumique','Плотность','Gęstość','Densità'))))])
    run('document.settings.set',precision={'decimal_places':9})
    params=run('document.parameters.get')['parameters']
    fields=dict(name=dict(zip(LANGS,NAMES[i].split('|'))),standard={'':f'ISO {ISO[i]}'},
                material={'':material},quantity={'':'-'})
    for p in params:
        if p['key'] in fields:
            p['values']=fields[p['key']]
    localize(params)
    run('document.parameters.set',parameters=params)
    run('save_as',path=str(path))
    run('close',discard=True)
    run('open',path=str(path))
    saved=configparser.RawConfigParser()
    saved.read(path,encoding='utf-8')
    entries=json.loads(saved['Document']['dimension_identifiers'])['entries']
    def symbol(point,coord):
        key='dimension:'+dims[point,coord]
        return 'd'+str(next(e['number'] for e in entries if e['owner']==sk and e['key']==key))
    radius=symbol(size,0)
    h=symbol(len(points)-1,1)
    correction=points[size][0]*2-d
    diameter=f'(2 * {radius}'+(f' - {correction:.10g}' if correction else '')+')'
    relations=['mass = model.mass', f'stock = "Ø" & {diameter} & "x" & {h}']
    if i in (1,2,6):
        j=5 if i==2 else 3
        relations.append(f'{symbol(j,1)} = {h} - {length-points[j][1]:.10g}')
    if i in (3,4):
        j=4 if i==4 else 2
        relations.append(f'{symbol(j,0)} = {radius} + ({h} - {2*values[0]:g}) / 100')
    if i==5:
        relations.append(f'{symbol(7,0)} = {radius} + ({h} - {symbol(6,1)}) / 100')
    run('document.relations.set',relations='\n'.join(relations)+'\n')
    run('regenerate')
    assert not run('history.list')['calculation_errors']
    run('save')
    run('close')
    run('open',path=str(path))
    run('regenerate')
    assert not run('history.list')['calculation_errors']
    physical=run('body_properties.create')
    run('undo')
    actual=physical['volume_mm3']
    assert expected>0 and abs(actual-expected)<max(1e-6,expected*1e-8),(actual,expected,path)
    assert abs(physical['density_kg_mm3']-7.85e-6)<1e-14
    assert abs(physical['mass_kg']-actual*7.85e-6)<1e-9
    run('save')
    params={p['key']:p['values'] for p in run('document.parameters.get')['parameters']}
    assert params['stock']['']==f'Ø{d:g}x{length:g}',params['stock']
    assert all(params[k]==v for k,v in fields.items()),params
    assert abs(float(params['mass'][''])-physical['mass_kg'])<1e-9,params['mass']
    run('close')
    return dict(model=path.name,volume=actual,mass=physical['mass_kg'],stock=params['stock'][''])


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--cli',type=Path,default=ROOT/'build/cpp-windows-release/command-audit-runtime/zima-cad-cli.exe')
    parser.add_argument('--stage',type=Path,default=ROOT/'build/pin-candidates')
    parser.add_argument('--family',type=int,choices=ISO)
    parser.add_argument('--sample',action='store_true')
    args=parser.parse_args()
    stage=args.stage.resolve()
    if stage.is_relative_to(ROOT/'config') or not __debug__:
        raise ValueError('Use a separate staging directory with Python assertions enabled')
    evidence=stage/'validation'/str(args.family or 'all')
    n=Native(args.cli.resolve(),evidence,settings_extra='\n[Paths]\nTemplates='+(ROOT/'config/templates').as_posix()+'\n',keep_going=True)
    # Keep one compact verification record per variant.
    n.log.close()
    import os
    n.log=open(os.devnull,'w',encoding='utf-8')
    errors=0
    try:
        with (evidence/'results.jsonl').open('w',encoding='utf-8') as out:
            for row in variants():
                i,folder,d,l,_=row
                if args.family and args.family!=ISO[i]:continue
                if args.sample and not (d==8 and l==(60 if i==5 else 32)):continue
                try:
                    record=author(n,row,stage)
                    print(json.dumps(record,ensure_ascii=False),file=out,flush=True)
                except Exception as exc:
                    errors+=1
                    print(folder,d,l,repr(exc)[:280],flush=True)
                    n.run('close',discard=True)
    finally:
        n.close()
    if errors:raise RuntimeError(f'{errors} variants failed verification')


if __name__=='__main__':
    main()
