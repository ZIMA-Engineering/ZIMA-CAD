"""Original axial sections for the generic rolling bearing reference pages.

Boundary dimensions share a scale with the end view. Internal profiles are
schematic. Only cut rings and cage sections are hatched. Rolling elements are
shown uncut. The only broken lines denote axes.
"""
from math import cos, sin, tau, sqrt


def line(x, y, x2, y2, style='ext'):
    return f'<path class="{style}" d="M{x:g} {y:g}L{x2:g} {y2:g}"/>'


def longitudinal(x, x2, y, start, end, label):
    side = 1 if y < start else -1
    return (line(x, start - 4*side, x, y - 7*side)
            + line(x2, end - 4*side, x2, y - 7*side)
            + line(x, y, x2, y, 'dim')
            + f'<text x="{(x+x2)/2:g}" y="{y-9}">{label}</text>')


def diameter(x, y, radius, edge, label):
    side = 1 if x < edge else -1
    return (line(edge - 4*side, y-radius, x - 7*side, y-radius)
            + line(edge - 4*side, y+radius, x - 7*side, y+radius)
            + line(x, y-radius, x, y+radius, 'dim')
            + f'<text transform="translate({x-10:g} {y-32}) rotate(-90)">Ø{label}</text>')


def profile(d, style):
    return f'<path class="{style}" d="{d}Z"/>'


def ring(outer, inner, style='face'):
    def loop(r):
        return f'M{-r:g} 0a{r:g} {r:g} 0 1 1 {2*r:g} 0a{r:g} {r:g} 0 1 1 {-2*r:g} 0Z'
    return f'<path class="{style}" fill-rule="evenodd" d="{loop(outer)}{loop(inner)}"/>'


def ball(x, y, radius):
    return f'<circle class="roller" cx="{x:g}" cy="{y:g}" r="{radius:g}"/>'


def seat(start, end, radius, corner, outer):
    """Two tangent quarter circles on the illustrated mounting diameter."""
    sweep = 0 if outer else 1
    edge = radius - corner if outer else radius + corner
    arc = f'A{corner:g} {corner:g} 0 0 {sweep} '
    return (f'M{start:g} {edge:g}{arc}{start+corner:g} {radius:g}'
            f'H{end-corner:g}{arc}{end:g} {edge:g}')


def radial(kind, w, r, R, corner):
    """Use local coordinates with positive radii pointing away from the axis."""
    mid, pitch, depth = w/2, (R+r)/2, R-r
    if kind == 'ball':
        radius = depth*.345
        lip = radius*.47
        inner_lip = pitch-lip
        span = sqrt(radius**2 - lip**2)
        roll = ball(mid, pitch, radius)
        outer = (f'L{w} {pitch+lip}H{mid+span}'
                 f'A{radius} {radius} 0 0 1 {mid-span} {pitch+lip}H0')
        inner = (f'L{w} {pitch-lip}H{mid+span}'
                 f'A{radius} {radius} 0 0 0 {mid-span} {pitch-lip}H0')
        front = ''.join(ball(pitch*cos((a+.5)*tau/10), pitch*sin((a+.5)*tau/10), radius)
                        for a in range(10))
    elif kind == 'cylindrical':
        radius = depth*.25
        lip = radius*.28
        inner_lip = pitch-radius
        a, b = .16*w, .84*w
        roll = (f'<rect x="{a}" y="{pitch-radius}" width="{b-a}" height="{2*radius}"'
                ' class="roller" rx="3"/>')
        outer = (f'L{w} {pitch+lip}H{b}V{pitch+radius}'
                 f'H{a}V{pitch+lip}H0')
        inner = f'L{w} {pitch-radius}H0'
        front = ''.join(ball(pitch*cos((a+.5)*tau/14), pitch*sin((a+.5)*tau/14), radius)
                        for a in range(14))
    elif kind == 'spherical':
        race = R-depth*.16
        end = sqrt(race*race-mid*mid)
        lip = end-pitch
        inner_lip = r+depth*.31
        outer = f'L{w} {end}A{race} {race} 0 0 1 0 {end}'
        # Each barrel contacts the spherical outer race. Reflect the contact
        # arc around the roller axis to obtain its inner race profile.
        def point(angle):
            return mid+race*sin(angle), race*cos(angle)
        def pair(x, y):
            return f'{x:g} {y:g}'
        roll, inner = '', f'L{w} {r+depth*.31}'
        for sign in (1, -1):
            angle = sign*.19
            a, b = point(angle-.105), point(angle+.105)
            axis = (cos(angle), -sin(angle))
            center = (mid+pitch*sin(angle), pitch*cos(angle))
            def reflected(p):
                t = sum((v-c)*u for v,c,u in zip(p,center,axis))
                return tuple(2*(c+t*u)-v for v,c,u in zip(p,center,axis))
            u, v = reflected(a), reflected(b)
            arc = f'A{race:g} {race:g} 0 0 1 '
            roll += profile(f'M{pair(*b)}{arc}{pair(*a)}L{pair(*u)}{arc}{pair(*v)}','roller')
            inner += f'L{pair(*v)}A{race:g} {race:g} 0 0 0 {pair(*u)}'
        inner += f'L0 {r+depth*.31}'
        front = ''.join(ball(pitch*cos((a+.5)*tau/14), pitch*sin((a+.5)*tau/14), depth*.28)
                        for a in range(14))
    else:
        raise ValueError(kind)
    outer_lip = pitch+lip
    section = (profile(seat(0,w,R,corner,True)+outer, 'outer')
               + profile(seat(0,w,r,corner,False)+inner, 'inner')
               + roll)
    return section, front + ring(R,outer_lip) + ring(inner_lip,r)


def thrust(w,r,R,corner):
    mid, pitch = w/2,(R+r)/2
    radius = w*.28
    lip = radius*.65
    span = sqrt(radius**2 - lip**2)
    washer = profile(seat(0,mid-lip,r,corner,False) + f'V{pitch-span}'
                     f'A{radius} {radius} 0 0 0 {mid-lip} {pitch+span}'
                     f'V{R-2}H3L0 {R-5}', 'inner')
    other = profile(seat(mid+lip,w,R,corner,True) + f'V{r+5}L{w-3} {r+2}H{mid+lip}V{pitch-span}'
                    f'A{radius} {radius} 0 0 1 {mid+lip} {pitch+span}', 'outer')
    return washer+other+ball(mid,pitch,radius),ring(R,R-2.5)+ring(R-2.5,r)


def needle(w,r,R):
    pitch = (R+r)/2
    a = w*.072
    section = f'<rect class="roller" x="{a}" y="{r}" width="{w-2*a}" height="{R-r}" rx="3"/>'
    for x in (0,w-a):
        section += profile(f'M{x} {r+3}h{a}V{R-3}h{-a}', 'outer')
    front = ''.join(ball(pitch*cos((i+.5)*tau/30),pitch*sin((i+.5)*tau/30),(R-r)/2) for i in range(30))
    return section,front+ring(R-3,r+3)


def tapered(w,r,R,B,C,corner):
    # The race generators and roller axis meet on the shaft axis.
    left = w-B
    apex = -3.2*w
    upper, lower = (R-13)/(C-apex), (r+10)/(left-apex)
    end1,end2 = w*.185,C*.95
    slope = (upper+lower)/2
    def contact(x,k):
        axial = (x-apex)*(1+slope**2)/(1+k*slope)
        return f'{axial+apex:g} {axial*k:g}'
    roll = profile(f'M{contact(end1,upper)}L{contact(end2,upper)}'
                   f'L{contact(end2,lower)}L{contact(end1,lower)}','roller')
    outer = profile(seat(0,C,R,corner,True) + f'V{R-13}L0 {-apex*upper}', 'outer')
    inner = profile(seat(left,w,r,corner,False) + f'V{r+32}'
                    f'L{w*.85} {r+32}L{contact(end2,lower)}L{contact(end1,lower)}'
                    f'L{left} {r+17}', 'inner')
    pitch=(R+r)/2
    front = ''.join(ball(pitch*cos((i+.5)*tau/14),pitch*sin((i+.5)*tau/14),(R-r)*.25) for i in range(14))
    return outer+inner+roll,front+ring(R,-apex*upper)+ring(r+17,r)

# The widths are the catalogue envelope. The tapered entry adds B and C to T.
EXAMPLES = {
    'ball': (25,52,15), 'thrust': (25,42,11), 'cylindrical': (25,52,15),
    'needle': (25,30,17), 'tapered': (25,52,16.25,15,13), 'spherical': (30,62,20),
}


# At the reference stylesheet's 60 mm print height, 7 SVG units equal 1 mm.
VIEW_HEIGHT = 420
MM = VIEW_HEIGHT / 60
OFFSET = 8 * MM


def drawing(kind):
    d,D,width,*rings = EXAMPLES[kind]
    R=130
    scale=2*R/D
    r,w=d*scale/2,width*scale
    corner=(.6 if kind=='thrust' else 1.)*scale
    assert 0 < r < R and w > 0
    x=463-w/2
    tapered_view=kind=='tapered'
    y,height=(261 if tapered_view else 237),VIEW_HEIGHT
    lower_x,upper_x=(x+w*.072,x+w*.928) if kind=='needle' else (x,x+w)
    top= y-R
    extra=''
    if tapered_view:
        B,C=(v*scale for v in rings)
        section,face=tapered(w,r,R,B,C,corner)
        lower_x=x+w-B
        upper_x=x+C
        extra=longitudinal(x,x+C,top-OFFSET,top,top,'C')
        extra+=longitudinal(lower_x,x+w,y-r+OFFSET,y-r,y-r,'B')
    elif kind=='thrust':
        section,face=thrust(w,r,R,corner)
    elif kind=='needle':
        section,face=needle(w,r,R)
    else:
        section,face=radial(kind,w,r,R,corner)
    bore,od=('Fw','Ew') if kind=='needle' else ('d','D')
    axial={'needle':'Bc','thrust':'T','tapered':'T'}.get(kind,'B')
    left_start=top+(3 if kind=='needle' else 2 if kind=='thrust' else 0)
    right_start=y-r-32 if tapered_view else top+(3 if kind=='needle' else 0)
    width_line=min(left_start,right_start)-OFFSET-(6*MM if tapered_view else 0)
    dims=(diameter(lower_x-OFFSET,y,r,lower_x,bore)
          + diameter(upper_x+OFFSET,y,R,upper_x,od)
          + longitudinal(x,x+w,width_line,left_start,right_start,axial)+extra)
    if kind!='needle':
        # Point at the outer seat arc at 45 degrees. The thrust OD is on the right washer.
        side=1 if kind=='thrust' else -1
        edge=x+w if side==1 else x
        inset=corner*(1-1/sqrt(2))
        dims+=(f'<path class="ext" marker-end="url(#arrow)" d="M{edge+side*24:g} {top-24:g}'
               f'L{edge-side*inset:.10g} {top+inset:.10g}"/>'
               f'<text x="{edge+side*34:g}" y="{top-24:g}">R</text>')
    parts=[f'<svg xmlns="http://www.w3.org/2000/svg" width="630" height="{height}" viewBox="0 0 630 {height}">',
           """<!-- Original engineering section. SPDX-License-Identifier: GPL-3.0-or-later -->
<defs>
<pattern id="a" patternUnits="userSpaceOnUse" width="8" height="8"><path fill="#f3f6f7" d="M0 0h8v8H0Z"/><path d="M-1 1L1 -1M0 8L8 0M7 9L9 7" stroke="#516273" stroke-width="1"/></pattern>
<pattern id="b" patternUnits="userSpaceOnUse" width="8" height="8"><path fill="#f3f6f7" d="M0 0h8v8H0Z"/><path d="M-1 7L1 9M0 0L8 8M7 -1L9 1" stroke="#516273" stroke-width="1"/></pattern>
<marker id="arrow" markerWidth="10" markerHeight="6" refX="10" refY="3" orient="auto-start-reverse"><path fill="#095875" d="M0 0L10 3L0 6Z"/></marker>
</defs>
<style>
.face,.outer,.inner,.roller{stroke:#172634;stroke-linejoin:round;stroke-width:2}
.face{fill:#f4f7f9}.outer{fill:url(#a)}.inner{fill:url(#b)}.roller{fill:white}
.axis{stroke:#657788;stroke-width:1;stroke-dasharray:18 4 3 4}
.dim,.ext{stroke:#095875;stroke-width:1.2}.dim{marker-start:url(#arrow);marker-end:url(#arrow)}
text{font:italic 24px Arial,sans-serif;fill:#064b67;text-anchor:middle}
</style>
<rect width="100%" height="100%" fill="white"/>""",
           f'<g transform="translate(151 {y})">{face}</g>',
           line(151,y-R-17,151,y+R+17,'axis'),line(7,y,295,y,'axis'),
           f'<g transform="translate({x:g} {y}) scale(1 -1)">{section}</g>',
           f'<g transform="translate({x:g} {y})">{section}</g>',
           line(307,y,612,y,'axis'),dims,'</svg>']
    return '\n'.join(parts)+'\n'


def diagrams():
    for kind in EXAMPLES:
        yield 'bearing'+('' if kind=='ball' else '-'+kind)+'.svg', drawing(kind)
