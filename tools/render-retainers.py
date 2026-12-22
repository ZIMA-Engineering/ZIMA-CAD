"""Render staged retainers from the native, independently verified solid bounds."""
import json
from itertools import product
from math import cos, sin
from pathlib import Path
import runpy
import struct
import sys

ROOT=Path(__file__).resolve().parents[1]
Native=runpy.run_path(str(ROOT/'tools/generate-fastener-library.py'))['Native']


def render(native,part,target,bounds):
    # Choose the long direction as the horizontal axis, then tilt towards it.
    if part.name.startswith('SP-'):
        u,v,w=2,1,0
    elif part.name.startswith(('WR-', 'BB-', 'TB-', 'CRB-', 'TRB-', 'SRB-', 'NR-', 'PB-', 'PBF-', 'TW-', 'RSS-', 'OR-', 'UC-', 'KM-', 'MB-')):
        u,v,w=1,2,0
    elif part.name.startswith(('LP-DIN','GC-')):
        u,v,w=1,0,2
    else:
        u,v,w=0,1,2
    a,b=.32,.41 if w!=0 or part.name.startswith('WR-') else .68
    if part.name.startswith('RAIL-'):
        a,b=1.28,1.34
    H,V,N=[0.]*3,[0.]*3,[0.]*3
    H[u],H[v]=cos(a),-sin(a)
    V[u],V[v],V[w]=sin(a)*cos(b),cos(a)*cos(b),sin(b)
    for i in range(3):
        N[i]=H[i-2]*V[i-1]-H[i-1]*V[i-2]
    def extent(direction):
        lo,hi=[f(sum(x*y for x,y in zip(p,direction))
                      for p in product(*zip(bounds[:3],bounds[3:]))) for f in (min,max)]
        return (lo+hi)/2,hi-lo
    x,width=extent(H)
    y,height=extent(V)
    scale=min(92/width,67/height)
    data=part.read_bytes()
    run=native.run
    source=next(item['id'] for item in run('open',path=str(part)) if item['active'])
    run('new',type='drawing',name='retainer-thumbnail')
    sheet=run('drawing.sheet.list')['items'][0]
    cx,cy=sheet['width_mm']/2,sheet['height_mm']/2
    run('drawing.view.create',sheet=sheet['sheet'],source=source,
        camera=dict(horizontal=H,vertical=V,depth=N),
        x_mm=cx+x*scale,y_mm=cy-y*scale,scale=scale,display_style='shaded_with_edges')
    target.parent.mkdir(parents=True,exist_ok=True)
    run('export.image',path=str(target),sheet=sheet['sheet'],dpi=81.28,
        crop_mm=[cx-50,cy-37.5,100,75],overwrite=True)
    run('close',discard=True)
    run('close')
    assert part.read_bytes()==data
    assert struct.unpack('>II',target.read_bytes()[16:24])==(320,240)


def main():
    directory,cli,report=map(Path,sys.argv[1:4])
    directory=directory.resolve()
    if not __debug__ or directory.is_relative_to(ROOT/'config'):
        raise ValueError('Use a staging directory with Python assertions enabled')
    records=[json.loads(line) for line in report.read_text(encoding='utf-8-sig').splitlines()]
    boxes={item['file']:item['box'] for item in records}
    files=sorted(directory.glob('*.prtz'))
    assert len(files)==len(boxes)==len(records)>0
    native=Native(cli.resolve(),directory.parent/('render-'+directory.name),
                  settings_extra='\n[Paths]\nTemplates='+(ROOT/'config/templates').as_posix()+'\n')
    try:
        for part in files:
            dest=directory/'0000-index/thumbnails'/(part.name+'.png')
            render(native,part,dest,boxes[part.name])
        print(directory.name,len(files))
    finally:
        native.close()


if __name__=='__main__':
    main()
