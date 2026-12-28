"""Shared size selection for the native Family author and the engineering tables."""
import json
from pathlib import Path
import math
from stock_catalogues import records, TUBES, HEATING


def tube_series():
    # A catalogue finish does not make another uncoated stock cross-section.
    sizes = records('heating')
    groups = {}
    for item in records('pipe-stock'):
        code = {'EN 10210-1':'CHS-EN10210', 'EN 10305-1':'PT-EN10305-1',
                'ČSN 42 5715.01':'PT-CSN425715', 'EN 10255+A1':'PT-EN10255'}.get(item['spec'])
        if not code:
            continue
        size = item['size']
        if isinstance(size, str):
            size = sizes['heavy' if item['series']=='H' else 'threadable'][size.rstrip('"')]
        groups.setdefault((code, item['spec']), set()).add(tuple(size))
    for (code, spec), rows in groups.items():
        yield code, spec, sorted(rows)


def tube_rows(code, spec, dims):
    grades = {'PT-EN10216-1':'P235TR2','PT-EN10217-1':'P235TR1','CHS-EN10219':'S235JRH',
              'CHS-EN10210':'S355J2H','PT-EN10255':'S195T','PT-EN10305-1':'E235+N','PT-CSN425715':'11 353.0'}
    return dict(kind='tube', standard=spec, material=grades[code],
                rows=[[f'{d:g}x{t:g}', d, t] for d,t in dims])


def head_volume(item):
    d,s,h,radius,r = (item[key] for key in ('D','s','h','R','r'))
    offset = d/2-s-r
    cos = offset/(radius-r)
    theta = math.acos(cos)
    sin = math.sin(theta)
    def disk(t):
        a,b = r+t,radius+t
        cap = b*(1-sin)
        return math.pi*((offset+a)**2*h + a*(offset**2*sin+offset*a*(theta+sin*cos)
            + a*a*(sin-sin**3/3)) + cap**2*(b-cap/3))
    return disk(s)-disk(0)


def families():
    pages = records('remaining-tables')
    sizes = records('heating')
    for page in pages['pages']:
        if not page['path'].startswith(TUBES+'/') or not page.get('models'):
            continue
        model = page['models'][0]
        code = model['stem']
        dims = [tuple(map(float,row[1:3])) for row in page['rows']]
        stock = 'EN 10219-1' if code=='CHS-EN10219' else 'EN 10216-1' if code=='PT-EN10216-1' else ''
        required = {tuple(i['size']) for i in records('pipe-stock') if i['spec']==stock}
        if code=='PT-EN10217-1':
            required = {(float(d),t) for d,values in sizes['welded'].items() for t in values}
        assert not required-set(dims) and sorted(set(dims))==dims
        yield page['path']+'/'+code+'-generated.prtz', tube_rows(code,model['standard'],dims)
    for code,spec,rows in tube_series():
        yield TUBES+'/05-OTHER/'+code+'-generated.prtz', tube_rows(code,spec,rows)
    for spec in ('DIN 28013','DIN 28011'):
        heads = [r for r in records('dished-heads') if r['standard']==spec]
        # Keep the transition between the two tangent arcs on its solved branch.
        # Large jumps from a small seed across the whole range can flip the knuckle.
        def band(i):
            return (0 if i['D']<80 else 1 if i['D']<200 else 2) if spec=='DIN 28013' else 0
        for material,b in sorted({(i['material'],band(i)) for i in heads}):
            group = sorted((i for i in heads if i['material']==material and band(i)==b),key=lambda i:(i['D'],i['s']))
            code = 'HEAD-'+spec.replace(' ','')
            seed = group[0]
            source = f"{code}-{seed['D']:05.1f}x{seed['s']:02d}.prtz"
            rows = [[f"{i['D']:g}x{i['s']:g}", i['D'],i['s'],i['h'],i['r'],i['R'],head_volume(i)] for i in group]
            yield HEATING+'/01-HEADS/'+code+'-'+material+f"-{seed['D']:05.1f}-generated.prtz", dict(
                kind='head',source=source,standard=spec,material=material,rows=rows)
    for key,folder,stem,grade,standard in (
            ('elbows','02-ELBOWS','ELB-EN10253-1-3D','S235','EN 10253-1 3D'),
            ('flanges','03-FLANGES','FL-EN1092-1-01-B1-PN16','P245GH','EN 1092-1 01 B1 PN 16')):
        names = dict(zip(pages['languages'],pages['labels']['catalog_'+key]))
        if key=='elbows':
            rows = [[f'{d:g}x{t:g}',d,t,r] for d,t,r,dn in sizes[key]]
            yield f'{HEATING}/{folder}/{stem}-generated.prtz',dict(kind='elbow',standard=standard,
                material=grade,names=names,rows=rows)
        else:
            for n in sorted({item[8] for item in sizes[key]}):
                rows = [[f'DN{dn:03}',dn,d,D,bore,b,k,face,f,hole]
                        for dn,d,D,bore,b,k,face,f,count,hole in sizes[key] if count==n]
                yield f'{HEATING}/{folder}/{stem}-{n:02}H-generated.prtz',dict(kind='flange',
                    holes=n,standard=standard,material=grade,names=names,rows=rows)
    pipe = {dn:d for dn,d,*_ in sizes['flanges']}
    yield HEATING+'/04-GASKETS/GSK-EN1514-1-IBC-PN16-generated.prtz',dict(
        kind='gasket',standard='EN 1514-1 IBC PN 16',material='EPDM-70',
        names=dict(zip(pages['languages'],pages['labels']['catalog_gaskets'])),
        rows=[[f'DN{dn:03}',dn,pipe[dn],outside,bore] for dn,bore,outside in sizes['gaskets']])


if __name__ == '__main__':
    import sys
    catalogue = dict(families())
    Path(sys.argv[1]).write_text(json.dumps(catalogue,ensure_ascii=False),encoding='utf-8')
    for path, model in catalogue.items():
        print(path,len(model['rows']))

