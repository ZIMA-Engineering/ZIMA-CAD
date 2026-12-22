"""Dimensioned, language-neutral factory views for stock, seals and shafts."""
from math import cos, sin, tan, acos, atan, pi, hypot, sqrt, tau
from pathlib import Path
import json
from retainer_views import HEADER, horizontal as h, vertical as v, leader, axes, circle, rectangle, line

ROOT = Path(__file__).resolve().parents[1]
HEADER = HEADER.replace('</defs>', '''<pattern id="cut" width="9" height="9" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">
<rect width="9" height="9" fill="#eff5f8"/><path d="M0 0V9" stroke="#90a6b0" stroke-width="2"/></pattern></defs>''')
HEADER = HEADER.replace('</style>', '.cut{stroke:#172634;stroke-linejoin:round;stroke-width:2.4;fill:url(#cut)}.edge{stroke:#172634;stroke-width:2.4;fill:none} .note{font:20px Arial,sans-serif}</style>')


def label(x,y,text):
    return f'<text class="note" x="{x:g}" y="{y:g}">{text}</text>'


def poly(points,style='cut'):
    return '<path class="'+style+'" d="M'+'L'.join(f'{x:g},{y:g}' for x,y in points)+'Z"/>'


def radial(x,y,r,n,angle=0):
    return [(x+r*cos(angle+i*tau/n),y+r*sin(angle+i*tau/n)) for i in range(n)]


def bar(kind):
    x,y=196,210
    a,b=100,100
    if kind=='round' or kind=='tube':
        result=circle(x,y,a,'cut')
        if kind=='tube':
            result+=circle(x,y,69)+leader(x+84,y,322,110,'t')
        result+=axes(x,y,a,a)+h(96,296,210,210,366,'ØD' if kind=='tube' else 'Ød')
    elif kind=='hex':
        result=poly(radial(x,y,112,6))+axes(x,y,112,97)+v(113,307,140,140,28,'s')+h(84,308,210,210,363,'e')
        b=97
    else:
        b=100 if kind=='square' else (42 if kind=='flat' else 17)
        result=rectangle(96,210-b,200,2*b).replace('face','cut')+axes(x,y,a,b)
        result+=h(96,296,210+b,210+b,266+b,'a' if kind=='square' else 'b')
        if kind!='square':result+=v(210-b,210+b,96,96,40,'t')
    # Longitudinal view with clear dimension space.
    result+=rectangle(413,210-b,272,2*b)
    if kind in ('tube','round','hex'):result+=line(396,210,702,210)
    if kind=='tube':
        for t in (110,279):result+=rectangle(413,t,272,31).replace('face','cut')
        result+=f'<rect x="414.5" y="142.5" width="269" height="135" fill="white"/>'+line(396,210,702,210)
    return result+h(413,685,210+b,210+b,266+b,'L')


def rail(model,row):
    H,B,b,s=map(float,row[1:5])
    x,y=361,317
    scale=min(214/H,443/B)
    outline=model['outline']
    path=f'M{x} {y}'
    for a,c,u,w,*curve in outline:
        if curve:
            cx,cy,cw=curve
            r=scale*hypot(a-cx,c-cy)
            path+=f'A{r:g} {r:g} 0 0 {int(cw)} '
        else:path+='L'
        path+=f'{x+scale*u:g} {y-scale*w:g}'
    lo,hi=x-B*scale/2,x+B*scale/2
    top=y-H*scale
    head=b*scale/2
    # Railway head width is measured at the specified tangent level.
    level=top+scale*({'49E1':14,'60E1':14.3}.get(row[0],.18*H))
    web_y=y-H*scale*(.48 if 'E' in row[0] else .41)
    web=s*scale/2
    return (f'<path class="cut" d="{path}Z"/>'+line(x,top-16,x,y+21)
            +h(lo,hi,y-4,y-4,y+56,'B')+h(x-head,x+head,level,level,top-56,'b')
            +v(top,y,x,hi,hi+56,'H')+line(x-web,web_y,x+web,web_y,'dim')
            +f'<path class="ext" d="M{x-web} {web_y}H{x-web-51}"/>'
            +label(x-web-32,web_y-9,'s')+label(76,46,row[0])
            +circle(x,y,4,'hole')+label(x-19,y+26,'0'))


def annular(kind):
    x,y=194,210
    result=circle(x,y,108,'face')+circle(x,y,60)+axes(x,y,108,108)
    result+=v(102,318,x,x,30,'ØD₁' if kind=='flange' else 'ØD')
    result+=h(x-60,x+60,y,y,374,'Ød₁' if kind=='oring' else 'Ød')
    left,right=432,584
    width='B'
    if kind=='flange':
        profile=[(0,60),(152,60),(152,85),(32,85),(32,108),(0,108)]
        result+=h(432,464,102,102,46,'B₁')
    elif kind=='shaft':
        profile=[(0,108),(0,78),(64,60),(112,67),(83,79),(52,76),(33,86),(33,98),(152,98),(152,108)]
    elif kind in ('rod','piston'):
        outer,inner=(152,118) if kind=='piston' else (118,152)
        profile=[(0,60),(inner,60),(inner,68),(53,79),(53,89),(outer,100),(outer,108),(0,108)]
        width='H'
    elif kind=='oring':
        profile=[]
        left,right=478,526
    else:
        if kind=='thrust':
            right=464
            width='H'
        profile=[(0,60),(right-left,60),(right-left,108),(0,108)]
    for sign in (-1,1):
        if profile:result+=poly([(left+a,y+sign*b) for a,b in profile])
        else:result+=circle(502,y+sign*84,24,'cut')+axes(502,y+sign*84,24,24)
    result+=line(left-26,210,right+26,210)
    if kind=='oring':return result+leader(519,109,586,53,'Ød₂')
    if kind=='flange':result+=v(125,295,right,right,right+56,'ØD')
    return result+h(left,right,318,295 if kind=='flange' else 318,374,width)


def locking(kind):
    washer=kind=='mb'
    x,y=207,204
    result=''
    if washer:
        for i in range(13):
            result+=f'<g transform="rotate({i*360/13:g} {x} {y})">'+rectangle(x-13,y-115,26,36)+'</g>'
        result+=circle(x,y,86,'face')+circle(x,y,64)
        result+=f'<path class="face" d="M{x-13} {y+63}v-16h26v16"/>'
        result+=h(x-13,x+13,89,89,33,'b')+v(118,290,x,x,35,'Ød₃')
        result+=h(x-64,x+64,y,y,375,'Ød₁')
        result+=rectangle(495,89,21,51).replace('face','cut')+rectangle(495,268,21,51).replace('face','cut')
        result+=v(89,319,516,516,572,'Ød₂')+h(495,516,319,319,375,'s')
        result+=leader(x+13,y+50,344,296,'b₂')
    else:
        result=circle(x,y,110,'face')+circle(x,y,66)
        for i in range(4):
            result+=f'<g transform="rotate({90*i} {x} {y})"><path class="hole" d="M190 92V109H224V92" stroke-linecap="butt"/></g>'
        result+=v(94,314,190,190,41,'ØD')+h(190,224,94,94,38,'b')+leader(302,195,352,112,'t')
        result+=h(141,273,204,204,370,'M d × P')
        for q in (-1,1):result+=poly([(482,204+q*66),(572,204+q*66),(572,204+q*89),(558,204+q*110),(482,204+q*110)])
        result+=h(482,572,314,293,370,'h')+v(115,293,572,572,628,'ØD₁')
    return result+axes(x,y,115,115)+line(454,y,616,y)


def weld():
    result=''
    for i,(x,y) in enumerate([(93,93),(332,93),(566,93),(93,275),(332,275)]):
        result+=label(x-44,y-48,str(i+1))+line(x,y,x-45,y+47,'leader')+line(x,y,x+125,y,'edge')
        result+=f'<path d="M{x+13} {y+11}h112" class="ext" stroke-dasharray="11 5"/>'
        if i in (0,4):
            result+=poly([(x+42,y),(x+42,y-39),(x+81,y)],'edge')
            if i==4:result+=circle(x,y,10)
            else:result+=label(x+19,y-9,'a5')+label(x+102,y-10,'80')
        if i==1:
            for a in [42,75]:result+=line(x+a,y,x+a,y-39,'edge')
        if i in (2,3):
            result+=line(x+58,y,x+(30 if i==2 else 58),y-42,'edge')+line(x+58,y,x+86,y-42,'edge')
    result+=rectangle(501,315,159,27)+rectangle(543,211,27,104)
    result+=poly([(570,315),(570,248),(637,315)])+line(570,315,603.5,281.5,'dim')+label(608,272,'a')
    return result+h(570,637,315,315,371,'z')

def knurling():
    output=''
    for i,x in enumerate((119,447)):
        output+=rectangle(x,122,168,170)
        for u,w in [(x-39,39),(x+168,39)]:output+=rectangle(u,144,w,126)
        output+=f'<clipPath id="band{i}"><rect x="{x}" y="122" width="168" height="170"/></clipPath><g clip-path="url(#band{i})">'
        if i:
            for a in range(-175,360,25):
                for s in (-1,1):
                    output+=line(x+a,122,x+a+s*170,292,'edge')
        else:
            for a in range(-5,6):
                y=207+85*sin(a*pi/12)
                output+=line(x,y,x+168,y,'edge')
        output+='</g>'+line(x-58,207,x+226,207)+h(x,x+168,122,122,66,'b')
        output+=v(122,292,x,x,x-56,'ØD')
    # In the enlarged V-profile, t spans adjacent crests.
    output+='<path class="edge" d="M259 357l36 -34 36 34 36 -34 36 34 36 -34 36 34"/>'
    return output+h(295,367,323,323,399,'t')


def teeth(kind):
    straight=kind=='straight'
    fine=kind=='fine'
    z=6 if straight else 28 if fine else 18
    pitch=110
    alpha=pi/6
    base=pitch*cos(alpha)
    root,tip=(93,124) if straight else (101,119) if fine else (99,120)
    def half(r):
        if straight:return atan(21/sqrt(r*r-21**2))
        if fine:return (.84-.66*(r-root)/(tip-root))*pi/z
        angle=acos(base/r)
        return pi/(2*z)+tan(alpha)-alpha-tan(angle)+angle
    xc,yc=206,212
    points=[]
    for i in range(z):
        a=i*tau/z-pi/2
        for sign in (-1,1):
            order=range(16) if sign<0 else reversed(range(16))
            for j in order:
                r=root+(tip-root)*j/15
                angle=a+sign*half(r)
                points.append((xc+r*cos(angle),yc+r*sin(angle)))
            radius=tip if sign<0 else root
            for j in range(1,28):
                angle=a+sign*half(radius)+(2*half(tip) if sign<0 else tau/z-2*half(root))*j/28
                points.append((xc+radius*cos(angle),yc+radius*sin(angle)))
    output=poly(points)+axes(xc,yc,tip,tip)+label(92,43,f'z = {z}')
    if straight:
        output+=h(185,227,90,90,34,'b')+h(113,299,212,212,392,'Ød')
        output+=v(88,336,206,206,386,'ØD')
        output+=poly([(465,299),(465,237),(501,237),(501,118),(600,118),(600,237),(655,237),(655,299)])
        output+=line(550.5,102,550.5,312)+h(501,600,118,118,62,'b')
        return output+leader(600,186,639,134,'Ra')
    output+=circle(xc,yc,pitch,'axis').replace('class="axis"','class="axis" fill="none"')
    output+=h(xc-pitch,xc+pitch,yc,yc,387,'ØD' if fine else 'Ød')
    output+=v(212-tip,212+tip,206,206,382,'ØDₐ₁' if fine else 'Ødₐ')
    if fine:
        output+=poly([(423,296),(478,130),(507,130),(559,296),(586,296),(638,130),(667,130),(709,296)])
        output+=line(430,213,699,213)+h(492.5,652.5,130,130,74,'πD / z')
        return output+leader(549,266,499,357,'Ra')
    # Enlarged local section on an unrolled pitch line. The hub gap is
    # dimensioned independently of the external tooth.
    output+=poly([(441,74),(696,74),(696,201),(638,201),(594,115),(544,115),(500,201),(441,201)])
    output+=poly([(441,324),(441,241),(491,241),(552,129),(586,129),(647,241),(696,241),(696,324)],'face')
    output+=line(425,176,710,176)+line(569,56,569,340)
    output+=h(513,625,176,176,36,'E')+h(526.4,611.6,176,176,380,'s')
    return output+label(568,292,'d = m · z')


def write(path,content):
    text=HEADER+content+'</svg>\n'
    path.parent.mkdir(parents=True,exist_ok=True)
    if not path.exists() or path.read_text(encoding='utf-8')!=text:
        path.write_text(text,encoding='utf-8',newline='\n')


def main():
    for name in ('remaining','fastener','shaft'):
        data=json.loads((ROOT/'tools/data'/f'{name}-tables.json').read_bytes())
        root=ROOT/data['root']
        for page in data['pages']:
            folder=root/page['path']
            index=folder/'0000-index'
            if page['path']=='13-WELDING-BRAZING/01-WELD-SYMBOLS':
                write(index/'section.svg',weld())
            if name=='shaft' and page['path'] in ('02-KNURLING','03-FINE','04-STRAIGHT','05-INVOLUTE'):
                kind={'03-FINE':'fine','04-STRAIGHT':'straight','05-INVOLUTE':'involute'}.get(page['path'])
                write(index/'section.svg',teeth(kind) if kind else knurling())
            for model in page.get('models',[]):
                kind=model['kind']
                if kind=='rail':
                    row=next(row for row in page['rows'] if row[0]==model['match'])
                    if 'E' in row[0]:write(index/(row[0]+'.svg'),rail(model,row))
                    elif row[0]=='A65':write(index/'section.svg',rail(model,row))
                    continue
                if kind in ('sheet','tube','flat','hex','square','round'):
                    drawing=bar(kind)
                    write(folder.parent/'0000-index/section.svg',drawing)
                elif kind in ('km','mb'):drawing=locking(kind)
                else:drawing=annular(kind)
                write(index/'section.svg',drawing)


if __name__=='__main__':
    main()
