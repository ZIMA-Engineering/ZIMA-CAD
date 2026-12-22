"""Prepare analytic paths and size records for the native retainer generator."""
import json
from math import acos, asin, atan2, cos, dist, hypot, pi, sin, sqrt, tau
from pathlib import Path

DATA = Path(__file__).parent / 'data'
ROOT = '07-PINS-RETAINERS-DOWELS/02-RETAINERS/'
DOUBLE_CENTRES = (24,26,32,39,45,56,63)


def number(text):
    return float(text.lstrip('*').replace(',', '.')) if text != '-' else 0.


def add(a,b):
    return a[0]+b[0], a[1]+b[1]


def scaled(a,k):
    return a[0]*k,a[1]*k


def tangent(a,b,r,s):
    assert abs(dist(a,b)-r-s)<1e-7
    return scaled(add(scaled(a,s),scaled(b,r)),1/(r+s))


class Path2:
    def __init__(self,point,r):
        self.p=point
        self.r=r
        self.length=0
        self.edges=[]

    def line(self,end):
        self.length+=dist(self.p,end)
        self.edges.append([*self.p,*end])
        self.p=end

    def arc(self,c,end,cw):
        r=dist(c,self.p)
        assert r>self.r and abs(r-dist(c,end))<1e-7, (r,self.r)
        angle=lambda p:atan2(p[1]-c[1],p[0]-c[0])
        delta=((angle(end)-angle(self.p))*(-1 if cw else 1))%tau
        assert 0<delta<tau
        self.length+=r*delta
        self.edges.append([*self.p,*end,*c,cw])
        self.p=end


def clip(row):
    nominal,d,a,b,r,r1,L,L1=map(number,row[:8])
    # Mirror the seat and throat. The two flared ends have different drops.
    R=r+d/2
    top=r1+d/2
    h=L/2-top-d/2
    shoulder=(h+R)/2
    def transition(x,y):
        radius=(x*x+y*y-R*R)/(2*(R-x))
        assert radius>d/2
        center=(x+radius,y)
        return center,tangent((0,0),center,R,radius)
    c,seat=transition(top,shoulder)
    def side(length):
        throat=(a+d)/2
        base=L/2-length+d/2
        y=.68*base
        lower,contact=transition(throat,y)
        dx=b/2-throat
        flare=(dx**2+(base-y)**2)/(2*dx)
        p=Path2((top,h),d/2)
        p.line((top,shoulder))
        p.arc(c,seat,False)
        p.arc((0,0),contact,True)
        p.arc(lower,(throat,y),False)
        p.arc((throat+flare,y),(b/2,base),False)
        return p
    left,right=side(L1),side(L)
    p=Path2((-top,h),d/2)
    p.arc((0,h),(top,h),True)
    # Reversing the traversal and reflecting X preserve the arc sense.
    first=[]
    for e in left.edges[::-1]:
        a,b,x,y,*tail=e
        first.append([-x,y,-a,b]+([-tail[0],*tail[1:]] if tail else []))
    return dict(edges=first+p.edges+right.edges,wire=d,
                volume=(left.length+p.length+right.length)*pi*d*d/4)


def hairpin(row,centre=None):
    hole,shaft,wire,eye,L,*rest=row
    low,high=map(number,shaft.split('…'))
    w=number(wire)
    L=number(L)
    X=centre or number(rest[0])
    R=(number(eye)+w)/2
    bend=.78*w
    lift=1.1*w+bend
    arch=(low+w)/2  # Unloaded model at the lower end of the shaft range.
    span=sqrt((arch+bend)**2-lift**2)
    a,b=(X-span,lift),(X+span,lift)
    eye_c=(0,R)
    # Common internal tangent from the eye to the entry bend.
    theta=atan2(lift-R,a[0])+acos((R+bend)/dist(eye_c,a))
    assert 0<theta<pi/2
    n=(cos(theta),sin(theta))
    p=Path2((0,0) if centre else (L,0),w/2)
    if not centre:
        p.line((0,0))
    p.arc(eye_c,add(eye_c,scaled(n,R)),True)
    p.line(add(a,scaled(n,-bend)))
    p.arc(a,tangent(a,(X,0),bend,arch),False)
    p.arc((X,0),tangent(b,(X,0),bend,arch),True)
    p.arc(b,add(b,(bend/sqrt(2),-bend/sqrt(2))),False)
    run=L-w-p.p[0]
    assert run>0
    p.line(add(p.p,(run,run)))
    # A double eye also has two inclined half turns before the planar loop.
    pitch=5.5*w if centre else 0
    offset=1.15*w if centre else 0
    length=p.length+(L+pi*(hypot(R,pitch/4)+hypot(R,pitch/4-offset/2)) if centre else 0)
    return dict(edges=p.edges,wire=w,eye=R,pitch=pitch,offset=offset,length=L,volume=length*pi*w*w/4)


def plate(row):
    D,t,pin,bore,s,z=map(number,row[2:8])
    holes=[[0,0,bore]] if D<=85 else [[0,t/2,bore],[0,-t/2,bore]]
    if pin:
        holes.append([0,t,pin])
    R=D/2
    volume=pi*(R**2*s-z*z*(R-z/3)-s*sum((d/2)**2 for _,_,d in holes))
    return dict(holes=holes,outer=D,thickness=s,chamfer=z,volume=volume)


def keeper(row):
    t,a,b,s,d=map(number,row[:5])
    return dict(pitch=t,width=a,height=b,thickness=s,hole=d,volume=(a*b-pi*d*d/2)*s)


def wire_ring(row):
    D,d,inside=map(number,row[:3])
    # Free opening on the centreline. Large-size openings are schematic.
    c=2.5 if D<=6 else 4 if D<=10 else 6 if D<=18 else 4*d
    radius=(inside+d)/2
    arc=tau-2*asin(c/(2*radius))
    return dict(wire=d,radius=radius,opening=c,arc=arc,volume=arc*radius*pi*d*d/4)


SERIES = {
    '02-CLIPS':('GC','02 2939',clip),
    '03-WIRE':('WR','02 2925',wire_ring),
    '07-PLATES':('LP','02 2703',plate),
    '08-PIN-CLIPS':('KP','02 2702',keeper),
    '11-DIN-11024':('RC','11024-D',hairpin),
    '12-R-CLIPS':('RC','11024-E',hairpin),
}


def catalogue():
    data=json.loads((DATA/'remaining-tables.json').read_bytes())
    for folder,(code,numbering,make) in SERIES.items():
        page=next(p for p in data['pages'] if p['path']==ROOT+folder)
        standard=('DIN ' if make==hairpin else 'ČSN ')+numbering
        prefix=code+'-'+standard.replace('Č','C').replace('Š','S').replace(' ','')
        index=page['sections'][-1] if make in (plate,wire_ring) else page
        rows=[]
        for i,row in enumerate(index['rows']):
            args=[DOUBLE_CENTRES[i]] if folder=='11-DIN-11024' else []
            size=number(row[2 if make==plate else 0])
            dim=f'D{size:04.1f}' if make==hairpin else ('T' if make==keeper else 'D')+f'{size:03.0f}'
            model=make(row,*args)
            rows.append(dict(name=prefix+'-'+dim,size=size,**model))
        assert len({r['name'] for r in rows})==len(rows)
        yield dict(folder=folder,series=prefix,standard=standard,rows=rows)


if __name__=='__main__':
    import sys
    Path(sys.argv[1]).write_text(json.dumps(list(catalogue()),indent=2),encoding='utf-8')
