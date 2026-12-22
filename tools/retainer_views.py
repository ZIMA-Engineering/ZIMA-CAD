"""Dimensioned retainer projections from the catalogue profiles.

The SVG coordinate system uses seven units per mm in a 60 mm high print.
Only axes have chain lines. All dimensions refer to unloaded example Parts.
"""
from math import asin, atan2, cos, hypot, sin, tau
import json
from retainer_catalogue import catalogue, DATA, ROOT

INDEX = DATA.parents[1] / 'config/lib/02-ENGINEERING-TABLES' / ROOT
OFFSET = 8*7
WIDTH, HEIGHT = 730, 420
EXAMPLES = {
    '01-SPLIT':'SP-ISO1234-D03.2x032',
    '02-CLIPS':'GC-CSN022939-D020',
    '03-WIRE':'WR-CSN022925-D016',
    '07-PLATES':'LP-CSN022703-D070',
    '08-PIN-CLIPS':'KP-CSN022702-T050',
    '11-DIN-11024':'RC-DIN11024-D-D05.0',
    '11-LINCHPIN':'LP-DIN11023-D10x45',
    '12-R-CLIPS':'RC-DIN11024-E-D02.5',
}

HEADER = f"""<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{HEIGHT}" viewBox="0 0 {WIDTH} {HEIGHT}">
<defs>
<marker id="arrow" markerWidth="8" markerHeight="5" refX="8" refY="2.5" orient="auto-start-reverse"><path fill="#095875" d="M0 0L8 2.5L0 5Z"/></marker>
</defs>
<style>
.face,.hole{{stroke:#172634;stroke-linejoin:round;stroke-width:2.4}}
.face{{fill:#edf3f6}}.hole{{fill:white}}
.axis{{stroke:#657788;stroke-width:1;stroke-dasharray:18 4 3 4}}
.dim,.ext,.leader{{stroke:#095875;stroke-width:1.3;fill:none}}
.dim{{marker-start:url(#arrow);marker-end:url(#arrow)}}.leader{{marker-end:url(#arrow)}}
text{{font:italic 25px Arial,sans-serif;fill:#064b67;text-anchor:middle}}
</style>
<rect width="100%" height="100%" fill="white"/>"""


def line(x,y,x1,y1,style='axis'):
    return f'<path class="{style}" d="M{x:g} {y:g}L{x1:g} {y1:g}"/>'


def horizontal(x1,x2,a,b,y,label):
    sign=1 if y>a else -1
    return (line(x1,a+4*sign,x1,y+7*sign,'ext')+line(x2,b+4*sign,x2,y+7*sign,'ext')
            +line(x1,y,x2,y,'dim')+f'<text x="{(x1+x2)/2:g}" y="{y-9:g}">{label}</text>')


def vertical(y1,y2,a,b,x,label):
    sign=1 if x>a else -1
    return (line(a+4*sign,y1,x+7*sign,y1,'ext')+line(b+4*sign,y2,x+7*sign,y2,'ext')
            +line(x,y1,x,y2,'dim')
            +f'<text transform="translate({x-9:g} {(y1+y2)/2:g}) rotate(-90)">{label}</text>')


def leader(x,y,a,b,label):
    sign=1 if a>x else -1
    return (f'<path class="leader" d="M{a+sign*64:g} {b:g}H{a:g}L{x:g} {y:g}"/>'
            +f'<text x="{a+sign*32:g}" y="{b-9:g}">{label}</text>')


def circle(x,y,r,style='hole'):
    return f'<circle class="{style}" cx="{x:g}" cy="{y:g}" r="{r:g}"/>'


def rectangle(x,y,w,h):
    return f'<rect class="face" x="{x:g}" y="{y:g}" width="{w:g}" height="{h:g}"/>'


def axes(x,y,rx,ry):
    return line(x-rx-14,y,x+rx+14,y)+line(x,y-ry-14,x,y+ry+14)


def split():
    row=next(s for s in json.loads((DATA/'split-pins.json').read_bytes())['sizes'] if s['nominal']==3.2)
    k=13
    diameter=row['diameter']*k
    half=diameter/2
    gap=diameter/140
    width=half-gap
    rise=row['head']*k-diameter
    eye=diameter-width
    neck=(rise**2-eye**2+gap**2)/(2*(eye-gap))
    alpha=atan2(rise,neck+gap)
    def contour(w):
        r,R=neck-w,eye+w
        x,y=-r*sin(alpha),gap+neck-r*cos(alpha)
        return (f'A{r:g} {r:g} 0 0 1 {x:g} {-y:g}'
                f'A{R:g} {R:g} 0 1 0 {x:g} {y:g}A{r:g} {r:g} 0 0 1 0 {gap+w:g}')
    x,y=172,215
    end=row['default']*k
    tip=end+row['excess']*k
    # Draw the loop as two closed contours meeting the flat leg faces.
    outer=f'M{tip:g} {-half:g}H0'+contour(width)+f'H{end:g}V{-gap:g}H{tip:g}Z'
    slot=f'M{end:g} {-gap:g}H0'+contour(0)+f'H{end:g}Z'
    start=x-rise-diameter
    return (f'<g transform="translate({x} {y})"><path class="face" d="{outer}"/>'
            f'<path class="hole" d="{slot}"/></g>'+line(start-20,y,x+tip+16,y)
            +horizontal(x,x+end,y+half,y+half,y+half+OFFSET,'l')
            +horizontal(start,x,y,y-half,y-diameter-OFFSET,'b')
            +horizontal(x+end,x+tip,y,y-half,y-half-OFFSET,'a')
            +vertical(y-diameter,y+diameter,x-rise,x-rise,start-OFFSET,'c')
            +leader(x+244,y-half,x+288,y-half-OFFSET,'Ød'))


def linch():
    # Project along the head depth. The closed ring passes in front of the pin.
    k,x,y=5,224,227
    h,w=7*k,6*k
    R,r=23.6,1.8*k
    d,end=9.5*k/2,x+h+45*k
    t=asin((9.5/2+1.8+.045)/(2*R))
    pitch=4.8*cos(t)+3.9*sin(t)
    dr=-4.8*sin(t)+3.9*cos(t)
    def project(f):
        radius=R+(f-.5)*dr
        return (x+k*(1.95+(R-.5*dr-radius*cos(tau*f))*cos(t)-pitch*f*sin(t)),
                y+k*radius*sin(tau*f))
    points=[project(i/512) for i in range(513)]
    def band(color,thickness):
        path=' '.join(f'{a:.2f},{b:.2f}' for a,b in points)
        return (f'<polyline points="{path}" fill="none" stroke-linejoin="round"'
                f' stroke="{color}" stroke-width="{thickness:g}"/>')
    left,top=min(points,key=lambda p:p[1])
    right,bottom=max(points,key=lambda p:p[1])
    px,py=project(.375)
    return (rectangle(x+h,y-d,end-x-h,2*d)+band('#172634',2*r+4.8)+band('#edf3f6',2*r)
            +rectangle(x-h,y-w,2*h,2*w)+line(x-h-16,y,end+15,y)+line(x,y-w-14,x,y+w+14)
            +horizontal(x+h,end,y-w,y-d,top-r-OFFSET,'L')
            +vertical(y-d,y+d,end,end,end+OFFSET,'ØD')
            +vertical(top-r,bottom+r,left,right,x-h-OFFSET-42,'B')
            +vertical(y-w,y+w,x-h,x-h,x-h-OFFSET,'B₂')
            +leader(px,py+r,515,354,'ØD₁'))


def plate(row):
    x,y,r=242,211,130
    k=2*r/row['outer']
    s,z=row['thickness']*k,row['chamfer']*k
    (_,_,bore),(_,pitch,pin)=row['holes']
    u=501
    return (circle(x,y,r,'face')+circle(x,y,r-z,'face')+circle(x,y,bore*k/2)
            +circle(x,y-pitch*k,pin*k/2)+axes(x,y,r,r)+line(x-24,y-pitch*k,x+24,y-pitch*k)
            +vertical(y-r,y+r,x,x,x-r-OFFSET,'ØD')
            +vertical(y-pitch*k,y,x+pin*k/2,x+r,x+r+OFFSET,'t')
            +leader(x-pin*k*.354,y-pitch*k-pin*k*.354,143,54,'Ød')
            +leader(x+bore*k*.354,y+bore*k*.354,357,367,'Ød₁')
            +f'<path class="face" d="M{u} {y-r+z:g}l{z:g} {-z:g}h{s-z:g}v{2*r}h{z-s:g}l{-z:g} {-z:g}Z"/>'
            +line(u-20,y,u+s+20,y)+horizontal(u,u+s,y+r-z,y+r,y+r+OFFSET,'s')
            +leader(u+.5*z,y-r+.5*z,446,42,'z'))


def keeper(row):
    k,x,y=5,314,215
    w,h,s,t,r=(k*row[key] for key in ('width','height','thickness','pitch','hole'))
    drawing=rectangle(x-w/2,y-h/2,w,h)+rectangle(615,y-h/2,s,h)
    for u in (x-t/2,x+t/2):
        drawing+=circle(u,y,r/2)+axes(u,y,r/2,r/2)
    return (drawing+horizontal(x-t/2,x+t/2,y-r/2,y-r/2,y-h/2-OFFSET,'t')
            +horizontal(x-w/2,x+w/2,y+h/2,y+h/2,y+h/2+OFFSET,'a')
            +vertical(y-h/2,y+h/2,x-w/2,x-w/2,x-w/2-OFFSET,'b')
            +horizontal(615,615+s,y-h/2,y-h/2,y-h/2-OFFSET,'s')
            +leader(x+t/2+r*.354,y+r*.354,544,318,'Ød'))


def ring(row):
    x,y=267,210
    k=130/(row['radius']+row['wire']/2)
    R=row['radius']*k
    r=row['wire']*k/2
    angle=(tau-row['arc'])/2
    def arc(radius,direction):
        u,v=radius*cos(angle),radius*sin(angle)
        return f'{x+u:g} {y+direction*v:g}A{radius:g} {radius:g} 0 1 {int(direction>0)} {x+u:g} {y-direction*v:g}'
    end=x+R*cos(angle)
    gap=R*sin(angle)
    return (f'<path class="face" d="M{arc(R+r,1)}L{arc(R-r,-1)}Z"/>'
            +axes(x,y,R+r,R+r)+vertical(y-R+r,y+R-r,x,x,x-R-r-OFFSET,'Ød₁')
            +vertical(y-gap,y+gap,end,end,end+r*cos(angle)+OFFSET,'c')
            +circle(551,y,r,'face')+axes(551,y,r,r)
            +leader(551+r*.707,y-r*.707,605,134,'Ød'))



def wire_path(edges,x,y,scale,thickness):
    point=lambda a,b:f'{x+scale*a:g} {y-scale*b:g}'
    d='M'+point(*edges[0][:2])
    for a,b,u,v,*tail in edges:
        if tail:
            cx,cy,cw=tail
            delta=((atan2(v-cy,u-cx)-atan2(b-cy,a-cx))*(-1 if cw else 1))%tau
            radius=scale*hypot(a-cx,b-cy)
            d+=f'A{radius:g} {radius:g} 0 {int(delta>tau/2)} {int(cw)} '
        else:
            d+='L'
        d+=point(u,v)
    drawing=''.join(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{weight:g}"/>'
                   for color,weight in [('#172634',thickness+4.8),('#edf3f6',thickness)])
    # Flat ends of the round wire.
    for index in (0,-1):
        a,b,u,v,*tail=edges[index]
        if index==-1:
            a,b,u,v=u,v,a,b
        angle=atan2(b-tail[1],a-tail[0]) if tail else atan2(v-b,u-a)+tau/4
        dx,dy=thickness*cos(angle)/2,-thickness*sin(angle)/2
        cx,cy=x+scale*a,y-scale*b
        drawing+=f'<path d="M{cx-dx:g} {cy-dy:g}l{2*dx:g} {2*dy:g}" stroke="#172634" stroke-width="2.4"/>'
    return drawing


def clip(row):
    x,y,k=301,187,6.6
    edges=row['edges']
    r=row['wire']*k/2
    end=x+edges[-1][2]*k
    tip=y-k*edges[-1][3]
    R=k*hypot(*edges[2][:2])+r
    top=y-(edges[5][5]+edges[5][2])*k-r
    throat=edges[-1][0]*k-r
    return (wire_path(edges,x,y,k,2*r)+axes(x,y,R,y-top)
            +vertical(top,tip+r,x,end,x+R+OFFSET,'l')
            +vertical(top,y-edges[0][1]*k+r,x,2*x-end,x-R-OFFSET,'l₁')
            +horizontal(x-throat,x+throat,y-k*edges[0][3],y-k*edges[-1][1],tip+r+OFFSET,'a')
            +leader(x+R-2*r,y,465,99,'r')
            +circle(545,y,r,'face')+axes(545,y,r,r)
            +leader(545+r*.707,y-r*.707,603,120,'Ød'))


def spring(row):
    double=row['pitch']>0
    k=505/(row['length']+row['eye']+row['wire']/2)
    y=300 if double else 296
    r=row['wire']*k/2
    R=row['eye']*k
    x=139+R+r
    end=x+row['length']*k
    edges=row['edges']
    if double:
        # The second winding shares the projected eye. Paint the nearer
        # winding over the straight leg, without dashed hidden lines.
        edges=[[row['length'],0,0,0],[0,0,0,2*row['eye'],0,row['eye'],True],
               [0,2*row['eye'],0,0,0,row['eye'],True],*edges]
    top=y-k*max(2*row['eye'],edges[-1][3])-r
    drawing=(wire_path(edges,x,y,k,2*r)+axes(x,y-R,R+r,R+r)
             +line(x+R+r+14,y,end+17,y)
             +vertical(y-2*R+r,y-r,x,x,x-R-r-OFFSET,'Ød₄')
             +horizontal(x,end,y+r,y+r,y+r+OFFSET,'l' if double else 'l₁')
             +leader(end-167,y+r,end-124,y+r+43,'Ød₃'))
    if double:
        # Continue the visible tangent from the straight leg to the eye.
        drawing+=f'<path d="M{x:g} {y-r:g}H{x+R:g}" fill="none" stroke="#172634" stroke-width="2.4"/>'
    else:
        center=x+k*edges[4][4]
        drawing+=horizontal(x,center,y-2*R-r,y-k*edges[4][1]-r,top-OFFSET,'l₂')
    return drawing


def diagrams():
    rows={r['name']:r for group in catalogue() for r in group['rows']}
    for folder,stem in EXAMPLES.items():
        if stem.startswith('SP-'):
            body=split()
        elif stem.startswith('LP-DIN'):
            body=linch()
        else:
            draw={'GC':clip,'WR':ring,'KP':keeper,'LP':plate,'RC':spring}[stem[:2]]
            body=draw(rows[stem])
        yield folder,HEADER+'\n'+body+'\n</svg>\n'


if __name__=='__main__':
    for folder,svg in diagrams():
        path=INDEX/folder/'0000-index/dimensions.svg'
        path.write_text(svg,encoding='utf-8',newline='\n')
