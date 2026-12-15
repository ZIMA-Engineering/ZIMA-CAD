"""Original, theme-aware dimension sketches for the transmission reference pages."""
import argparse
import math
from pathlib import Path
from xml.etree import ElementTree

ROOT=Path(__file__).resolve().parents[1]/'config/lib/02-ENGINEERING-TABLES/18-TRANSMISSIONS'
STYLE='''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 760 280">
<!-- Original ZIMA Engineering dimension schematic; GPL-3.0-or-later. -->
<style>:root{color-scheme:light dark;--bg:#ffffff;--ink:#17232f;--muted:#647382;--fill:#e7edf3;--accent:#237db5}
@media(prefers-color-scheme:dark){:root{--bg:#1d2228;--ink:#eef3f8;--muted:#adbac7;--fill:#354554;--accent:#68c4ff}}
text{font:16px Arial,sans-serif;fill:var(--ink)}.body{fill:var(--fill);stroke:var(--ink);stroke-width:2}
.line{fill:none;stroke:var(--ink);stroke-width:1.5}.axis{fill:none;stroke:var(--muted);stroke-width:1;stroke-dasharray:8 4 2 4}
.ext{fill:none;stroke:var(--muted);stroke-width:1}.dim{fill:none;stroke:var(--ink);stroke-width:1;marker-start:url(#a);marker-end:url(#a)}
.datum{fill:none;stroke:var(--accent);stroke-width:1.5;stroke-dasharray:6 4}</style>
<defs><marker id="a" markerWidth="7" markerHeight="7" refX="3" refY="3" orient="auto-start-reverse"><path d="M0 0L6 3L0 6Z" fill="var(--ink)"/></marker></defs>
<rect width="760" height="280" fill="var(--bg)"/>
'''
def dim(x1,y1,x2,y2,tx,ty,text):
    return f'<path class="dim" d="M{x1:.4f} {y1:.4f}L{x2:.4f} {y2:.4f}"/><text x="{tx}" y="{ty}">{text}</text>'

def v_pulley():
    # SPZ nominal groove: the authored schematic uses the actual 34° flanks.
    slope=math.tan(math.radians(17));opening=8.5+4*slope;floor=8.5-18*slope
    x=140;scale=10;left=x-opening*scale/2;right=x+opening*scale/2
    lo=x-floor*scale/2;hi=x+floor*scale/2
    parts=[STYLE,f'<g id="groove" data-angle="34" data-bd="8.5" data-c="2" data-t="11" data-opening="{opening:.12f}" data-floor="{floor:.12f}">',
      f'<path class="body" d="M50 60H{left}L{lo} 170H{hi}L{right} 60H230V205H50Z"/>',
      '<path class="axis" d="M140 25V230"/><path class="datum" d="M55 80H230"/>',
      '<path class="ext" d="M230 60H292M230 80H258M155 170H292M97.5 80V105M182.5 80V105"/>',
      dim(97.5,100,182.5,100,126,122,'b_d'),dim(250,60,250,80,260,76,'c'),dim(287,60,287,170,297,120,'t'),
      f'<path class="ext" d="M{lo} 170L140 {80+42.5/slope}L{hi} 170"/>',
      '<path class="line" d="M124 170Q140 160 156 170"/><text x="132" y="157">α</text></g>']
    start=370;pitch=72;edge=48
    points=[(start,85)]
    for i in range(3):
        centre=start+edge+i*pitch
        points.extend([(centre-opening*3,85),(centre-floor*3,151),(centre+floor*3,151),(centre+opening*3,85)])
    points.extend([(610,85),(610,195),(370,195)])
    parts.append('<polygon class="body" points="'+' '.join(f'{a:.4f},{b:.4f}' for a,b in points)+'"/>')
    parts.append('<path class="datum" d="M365 97H620"/><path class="ext" d="M370 40V230M610 195V230M418 30V78M490 30V78"/>')
    parts.extend([dim(418,35,490,35,450,27,'e'),dim(370,60,418,60,390,53,'f'),dim(370,222,610,222,480,247,'b_2'),'<text x="460" y="180">N = 3</text></svg>\n'])
    return ''.join(parts)

def flat_pulley():
    parts=[STYLE,'<path class="body" d="M55 110Q185 86 315 110V230Q185 254 55 230Z"/>',
      '<path class="axis" d="M30 170H345M185 70V260"/><path class="ext" d="M55 50V110M315 50V110M185 98H355M315 110H355"/>',
      dim(55,55,315,55,180,45,'b'),'<path class="line" d="M345 73V98M345 110V138"/>',
      '<path class="line" marker-end="url(#a)" d="M345 73V98M345 138V110"/><text x="357" y="110">h</text>']
    R,r,C=60,30,170;x,y=490,155;d=(R-r)/C;q=math.sqrt(1-d*d)
    parts.append(f'<g id="open-belt" data-R="{R}" data-r="{r}" data-C="{C}">')
    parts.append(f'<circle class="body" cx="{x}" cy="{y}" r="{R}"/><circle class="body" cx="{x+C}" cy="{y}" r="{r}"/>')
    for sign in (-1,1):
        parts.append(f'<path class="line tangent" d="M{x+R*d:.12f} {y+sign*R*q:.12f}L{x+C+r*d:.12f} {y+sign*r*q:.12f}"/>')
    parts.extend([f'<path class="axis" d="M410 {y}H710M490 80V245M660 112V245"/>',
        dim(490,238,660,238,570,261,'C'),dim(490,155,490,95,502,127,'R'),dim(660,155,690,155,667,146,'r'),'</g></svg>\n'])
    return ''.join(parts)

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--check',action='store_true');args=parser.parse_args()
    for path,text in [('02-BELT-DRIVES/01-V-PULLEYS/0000-index/v-pulley.svg',v_pulley()),('02-BELT-DRIVES/02-FLAT-PULLEYS/0000-index/flat-pulley.svg',flat_pulley())]:
        ElementTree.fromstring(text);target=ROOT/path
        if args.check:assert target.read_text(encoding='utf-8')==text,target
        else:target.parent.mkdir(parents=True,exist_ok=True);target.write_text(text,encoding='utf-8',newline='\n')
    print('Two original pulley schematics; exact groove flanks and circle tangents; light/dark artwork')
if __name__=='__main__':main()
