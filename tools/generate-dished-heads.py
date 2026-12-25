"""Build editable, millimetre dished heads in an isolated staging directory."""
import argparse
import importlib.util
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('caps', ROOT/'tools/generate-cap-screw-library.py')
caps = importlib.util.module_from_spec(spec)
spec.loader.exec_module(caps)
LANGS = ('cs','en','de','fr','ru','pl','it')
NAMES = {
    'DIN 28013': ('Elipsovité dno','Semi-ellipsoidal head','Korbbogenboden','Fond semi-elliptique',
                  'Эллиптическое днище','Dennica elipsoidalna','Fondo semiellittico'),
    'DIN 28011': ('Torosférické dno','Torispherical head','Klöpperboden','Fond torisphérique',
                  'Торосферическое днище','Dennica torosferyczna','Fondo torosferico'),
}


def profile(row):
    # Both inside arcs meet on the line through their centres. Offset the
    # entire meridian outwards by s, including the cylindrical skirt.
    D,s,h,R,r = (row[k] for k in ('D','s','h','R','r'))
    c = D/2-s-r
    assert 0 < c < R-r and min(s,h,r)>0
    cosine = c/(R-r)
    theta = math.acos(cosine)
    sine = math.sin(theta)
    zc = h-(R-r)*sine
    def meridian(t):
        return [(c+r+t,0), (c+r+t,h), ((R+t)*cosine,zc+(R+t)*sine), (0,zc+R+t)]
    # Independently integrate the skirt, toroidal transition and spherical cap.
    def disk_volume(t):
        a,b = r+t,R+t
        cap = b*(1-sine)
        return math.pi*((c+a)**2*h + a*(c*c*sine+c*a*(theta+sine*cosine)
            + a*a*(sine-sine**3/3)) + cap**2*(b-cap/3))
    return meridian(s), meridian(0), (c,h), (0,zc), disk_volume(s)-disk_volume(0)


def author(api, row, file):
    run = api.run
    run('new',type='part',name=file.stem)
    sk = run('sketch.create',plane='XZ',name='Head meridian')['sketch']
    outer,inner,knuckle,crown,volume = profile(row)
    def xy(p):
        return [p[0],-p[1]]
    def line(p,q,construction=False):
        return run('sketch.segment.create',sketch=sk,first=xy(p),second=xy(q),construction=construction)['geometry']
    def arc(p,q,c,clockwise):
        return run('sketch.arc.create',sketch=sk,center=xy(c),start=xy(p),end=xy(q),clockwise=clockwise)['geometry']
    def entity(item):
        return run('sketch.entity.get',sketch=sk,entity=item)['entity']
    rim = line(inner[0],outer[0])
    outside = line(outer[0],outer[1])
    ok = arc(outer[1],outer[2],knuckle,True)
    oc = arc(outer[2],outer[3],crown,True)
    pole = line(outer[3],inner[3])
    ic = arc(inner[3],inner[2],crown,False)
    ik = arc(inner[2],inner[1],knuckle,False)
    inside = line(inner[1],inner[0])
    axis = line((0,0),(0,-10),True)
    run('sketch.segment.centerline',sketch=sk,segment=axis,centerline=True)
    def constrain(kind,**kw):
        run('sketch.constraint.create',sketch=sk,kind=kind,**kw)
    def dimension(kind,value,**kw):
        return run('sketch.dimension.create',sketch=sk,kind=kind,value=value,**kw)['dimension']
    origin = entity(axis)['first']
    constrain('point_reference',points=[origin,'sketch_origin'])
    for item in (axis,outside,inside,pole):
        constrain('vertical',geometry=[item])
    dimension('distance',10,geometry=[axis])
    constrain('horizontal',geometry=[rim])
    constrain('point_on_line',points=[entity(rim)['first']],geometry=['sketch_axis:x'])
    constrain('point_on_line',points=[entity(pole)['first']],geometry=['sketch_axis:y'])
    for a,b in [(outside,ok),(ok,oc),(inside,ik),(ik,ic)]:
        constrain('tangent',geometry=[a,b])
    for center in dict.fromkeys(entity(i)['center'] for i in [oc,ic]):
        constrain('point_on_line',points=[center],geometry=['sketch_axis:y'])
    dimension('distance_x',row['D']/2,points=[origin,entity(rim)['second']])
    dimension('distance',row['s'],geometry=[rim])
    dimension('distance',row['h'],geometry=[outside])
    dimension('radius',row['r'],geometry=[ik])
    dimension('radius',row['R'],geometry=[ic])
    status = run('sketch.solve_status',sketch=sk)
    assert status['remaining_degrees_of_freedom']==0 and status['maximum_residual']<1e-8, status
    side = caps.side(operation='revolution')
    side.update(rotation_extent='full',angle_degrees=360)
    feature = run('feature.create',sketch=sk,parameters=dict(axis_segment_id=axis,symmetric=False,
        sides=[side,caps.side(operation='none')]))['container']
    if row['material']=='S235JR':
        run('document.material.load',path=str(ROOT/'config/materials/01_steels/structural/S235JR.matz'))
    else:
        assert row['material']=='P265GH'
        run('document.material.set',properties=[dict(key='MATERIAL_NAME',value=row['material']),
            dict(key='MASS_DENSITY',value='0.00000785',unit='kg/mm^3',
                descriptions=dict(zip(LANGS,('Hustota','Mass density','Dichte','Masse volumique','Плотность','Gęstość','Densità'))))])
    values = dict(name=dict(zip(LANGS,NAMES[row['standard']])),standard={'':row['standard']},
                  stock={'':f"{row['D']:g}x{row['s']:g}"},material={'':row['material']},quantity={'':'-'})
    params = run('document.parameters.get')['parameters']
    for p in params:
        if p['key'] in values:
            p['values'] = values[p['key']]
    run('document.parameters.set',parameters=params)
    run('document.settings.set',precision=dict(decimal_places=6))
    run('document.relations.set',relations='material = material.name\nmass = model.mass\n')
    def verify():
        run('regenerate')
        assert not run('history.list')['calculation_errors']
        data = run('document.relations.get')
        result = data['model_values']
        assert math.isclose(result['material.density'],7850e-9,rel_tol=1e-12)
        assert data['parameters']['material']==row['material']
        assert abs(float(data['parameters']['mass'])-result['model.mass'])<=5.001e-7
        # A full revolution also exposes its start and end section references.
        faces = [run('reference.get',**ref) for ref in run('reference.list',kind='face',owner=feature)['items']
                 if ref['key'].startswith('generated:')]
        planes = [f for f in faces if (f.get('surface') or {}).get('kind')=='plane']
        assert len(planes)==1 and math.isclose(planes[0]['area_mm2'],math.pi*row['s']*(row['D']-row['s']),rel_tol=1e-8)
        plane = planes[0]['surface']
        assert abs(plane['origin'][2])<1e-8 and abs(abs(plane['axis'][2])-1)<1e-10
        cylinders = [f['surface'] for f in faces if (f.get('surface') or {}).get('kind')=='cylinder']
        assert len(cylinders)==2
        for cyl,radius in zip(sorted(cylinders,key=lambda f:f['radius_mm']),[inner[0][0],outer[0][0]]):
            assert abs(cyl['radius_mm']-radius)<1e-8 and math.hypot(*cyl['origin'][:2])<1e-8
            ends = sorted(cyl['origin'][2]+cyl['axis'][2]*cyl[k] for k in ('axial_min_mm','axial_max_mm'))
            assert math.dist(ends,(0,row['h']))<1e-7
        assert math.isclose(result['model.volume'],volume,rel_tol=1e-8,abs_tol=1e-6),(result,volume)
        assert math.isclose(result['model.mass'],volume*7850e-9,rel_tol=1e-8,abs_tol=1e-10)
        for edge,points in [(rim,(inner[0],outer[0])),(outside,outer[:2]),(pole,(outer[3],inner[3]))]:
            for key,point in zip(('first','second'),points):
                value=entity(entity(edge)[key])
                assert math.dist((value['x'],value['y']),xy(point))<1e-7
        return dict(sketch=sk,feature=feature,mass_kg=result['model.mass'],volume_mm3=result['model.volume'],
                    height_mm=outer[3][1],dof=status['remaining_degrees_of_freedom'])
    result = verify()
    run('save_as',path=str(file))
    run('close',discard=True)
    run('open',path=str(file))
    assert verify()==result
    run('save')
    run('close')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli',type=Path,required=True)
    parser.add_argument('--stage',type=Path,required=True)
    parser.add_argument('--limit',type=int)
    args = parser.parse_args()
    stage = args.stage.resolve()
    stage.mkdir(parents=True,exist_ok=False)
    rows = json.loads((ROOT/'tools/data/dished-heads.json').read_text('utf-8'))
    manifest = {}
    for row in [v for v in rows if v['standard'] in NAMES][:args.limit]:
        name = f"HEAD-{row['standard'].replace(' ','')}-{row['D']:05.1f}x{row['s']:02d}.prtz"
        api = caps.studs.api.Native(args.cli.resolve(),stage/'evidence'/name,
            settings_extra='\n[Paths]\nTemplates='+(ROOT/'config/templates').as_posix()+'\n')
        try:
            manifest[name] = author(api,row,stage/name)
        finally:
            api.close()
        (stage/'manifest.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')
        print(name,manifest[name],flush=True)


if __name__=='__main__':
    main()
