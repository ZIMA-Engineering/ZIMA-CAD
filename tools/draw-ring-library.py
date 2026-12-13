"""Generate the three scale-free reference illustrations from the native profiles."""
import runpy
from pathlib import Path
from math import atan2, tau

rings = runpy.run_path(str(Path(__file__).with_name('generate-ring-library.py')))


def diagram(row):
    e_clip = not row.hole
    bore = row.series == '472'
    edges, holes = rings['e_clip'](row) if e_clip else rings['circlip'](row)
    svg = ['<svg xmlns="http://www.w3.org/2000/svg" width="960" height="340" viewBox="0 0 960 340">',
           '<rect width="960" height="340" rx="8" fill="#ffffff"/>']
    ink, dim, fill = '#203648', '#006789', '#d2eaf0'

    def path(d, stroke=ink, width=2.3, color='none', dash=''):
        pattern = f' stroke-dasharray="{dash}"' if dash else ''
        svg.append(f'<path d="{d}" stroke="{stroke}" stroke-width="{width}" fill="{color}" stroke-linejoin="round"{pattern}/>')

    def label(x,y,t,k=20,color=dim):
        svg.append(f'<text x="{x}" y="{y}" text-anchor="middle" font-family="Arial" font-size="{k}" fill="{color}">{t}</text>')

    def h(a,b,y,u,v,t):
        side = 1 if y < u else -1
        path(f'M{a} {u}V{y-6*side}M{b} {v}V{y-6*side}',dim,1.2)
        extend = 31 if b-a < 50 else 0
        path(f'M{a-extend} {y}H{b+extend}',dim,1.3)
        arrow = -10 if extend else 10
        path(f'M{a} {y}l{arrow} -3v6zM{b} {y}l{-arrow} -3v6z',dim,1,dim)
        label((a+b)/2,y-8,t)

    def v(x,top,bottom,start,t):
        side = 1 if x>start else -1
        path(f'M{start} {top}H{x+6*side}M{start} {bottom}H{x+6*side}M{x} {top}V{bottom}',dim,1.2)
        path(f'M{x} {top}l-3 10h6zM{x} {bottom}l-3 -10h6z',dim,1,dim)
        label(x+side*29,(top+bottom)/2-12,t)

    scale = 116/(row.free_diameter/2 if e_clip else row.groove/2 if bore else row.groove/2+row.a)

    def pos(p):
        return 179+scale*p.real, 162-scale*p.imag

    def point(p):
        x,y = pos(p)
        return f'{x:.4f} {y:.4f}'

    outline = 'M'+point(edges[0][0])
    for p,q,c,cw in edges:
        if c is None:
            outline += ' L'+point(q)
        else:
            rot = (q-c)/(p-c)
            major = int((atan2(rot.imag,rot.real)*(-1 if cw else 1))%tau > tau/2)
            radius = scale*abs(p-c)
            outline += f' A{radius:.4f} {radius:.4f} 0 {major} {int(cw)} '+point(q)
    path(outline+'Z',color=fill)
    for center,diameter in holes:
        x,y = pos(center)
        r = scale*diameter/2
        svg.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="white" stroke="{ink}" stroke-width="2.3"/>')
        path(f'M{x-r-4} {y}h{2*r+8}M{x} {y-r-4}v{2*r+8}',dim,1)
    if e_clip:
        x,y = pos(edges[0][1])
        h(358-x,x,309,y+3,y+3,'a')
        h(63,295,32,158,158,'ØD')
    else:
        x,y = pos(holes[0][0])
        path(f'M{x+r*.71} {y+r*.71}L{x+56} {y+56}h48',dim,1.5)
        path(f'M{x+r*.71} {y+r*.71}l10 5-5 5z',dim,1,dim)
        label(x+80,y+48,'Ød₅')
        top = 162-scale*(row.groove/2+(0 if bore else row.b))
        bottom = top+scale*row.b
        path(f'M181 {top}H33M181 {bottom}H33M40 {top-22}V{bottom+22}',dim,1.2)
        path(f'M40 {top}l-3 -10h6zM40 {bottom}l-3 10h6z',dim,1,dim)
        label(22,(top+bottom)/2+6,'b')
        y1 = 162+scale*abs(edges[0][0].imag)
        y2 = 162+scale*abs(edges[0][1].imag)
        path(f'M171 {y1}H49M171 {y2}H49M56 {min(y1,y2)-20}V{max(y1,y2)+20}',dim,1.2)
        path(f'M56 {min(y1,y2)}l-3 -10h6zM56 {max(y1,y2)}l-3 10h6z',dim,1,dim)
        label(36,(y1+y2)/2+6,'a')
    path('M60 162H314M179 46V279M374 162H480',dim,1.15,dash='21 5 4 5')
    label(428,36,'DIN '+row.series,20,ink)
    path('M419 56H437V268H419Z',color=fill)
    h(419,437,309,271,271,'s')
    # Longitudinal section of the host and groove (the depth is exaggerated).
    ra, rg = (70,91) if bore else (87,63)
    for side in (-1,1):
        a,b = 162+ra*side, 162+rg*side
        wall = 162+side*117 if bore else 162
        outline = f'M604 {a}H691V{b}H746V{a}H855'
        path(outline+f'V{wall}H604Z','none',0,'#eef2f5')
        if bore:
            for left,right,end in ((604,691,a),(691,746,b),(746,855,a)):
                for x in range(580,880,12):
                    # Clip a single hatch pattern to all three wall sections.
                    lo,hi = sorted((wall,end))
                    start = max(lo,wall+(left-x)/.37)
                    stop = min(hi,wall+(right-x)/.37)
                    if start < stop:
                        path(f'M{x+(start-wall)*.37} {start}L{x+(stop-wall)*.37} {stop}', '#96aab9',1)
        path(outline+f'M604 {a}V{wall}')
        path(f'M691 {b}H746',dim,3)
    path('M855 45V92M855 232V279' if bore else 'M855 75v59l-7 11 14 29-7 11v64',ink,1.6)
    path('M519 162H911',dim,1.15,dash='21 5 4 5')
    h(604,691,309,162+ra+3,162+rg+3,'n')
    h(691,746,309,162+max(rg,ra)+3,162+max(rg,ra)+3,'m')
    v(553,162-rg,162+rg,686,'Ød₂')
    v(900,162-ra,162+ra,858,'Ød₁')
    svg.append('</svg>')
    return '\n'.join(svg)+'\n'


if __name__ == '__main__':
    import sys
    out = Path(sys.argv[1])
    out.mkdir(exist_ok=True, parents=True)
    for row in rings['variants']():
        if row.stem in ('ESR-DIN471-D20x1.2','ISR-DIN472-D20x1','EC-DIN6799-D5x0.7'):
            (out/(row.series+'.svg')).write_text(diagram(row),encoding='utf-8')
