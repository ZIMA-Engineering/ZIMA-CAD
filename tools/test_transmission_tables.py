"""Finite pulley source, geometry, localization and relocated link checks."""
import json, math, re, runpy, unittest
from pathlib import Path
from urllib.parse import unquote, urlsplit
from lxml import etree, html
ROOT=Path(__file__).resolve().parents[1]
GEN=runpy.run_path(str(ROOT/'tools/generate-reference-tables.py'))

class TransmissionTables(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data=GEN['load_data'](ROOT/'tools/data/transmission-tables.json')
        cls.pages={p['path']:p for p in cls.data['pages']}

    def test_roller_chains_and_sprocket_dimensions(self):
        rows = self.pages['03-CHAIN-DRIVES/01-ROLLER-CHAINS']['rows']
        header = ROOT / 'cpp/modules/document_core/include/zima/document/sprocket_geometry.hpp'
        sizes = re.findall(r'Chain\{\d+,"([^"]+)",([\d.]+),([\d.]+),([\d.]+)\}', header.read_text(encoding="utf-8"))
        self.assertEqual(len(sizes), 7)
        self.assertEqual([tuple(row) for row in rows], sizes)
        pitch, roller, inside = map(float, dict((row[0], row[1:]) for row in rows)['08B-1'])
        examples = self.pages['03-CHAIN-DRIVES/02-SPROCKETS']['rows']
        self.assertTrue(examples)
        for teeth, diameter, root, tip, width in examples:
            d = pitch / math.sin(math.pi / int(teeth))
            for actual, expected in zip((diameter, root, tip, width),
                                        (d, d - 1.01 * roller, d + 1.1 * pitch - roller, 0.93 * inside)):
                self.assertAlmostEqual(float(actual), expected, delta=0.000501)

    def test_nominal_v_grooves_against_reviewed_source(self):
        # Optibelt table 14, printed page 49, visually checked 2026-12-09.
        expected={'SPZ':(8.5,2,12,8,11,63,80),'SPA':(11,2.8,15,10,14,90,118),
                  'SPB':(14,3.5,19,12.5,18,140,190),'SPC':(19,4.8,25.5,17,24,224,315)}
        rows=self.pages['02-BELT-DRIVES/01-V-PULLEYS']['rows']
        self.assertEqual({row[0]:tuple(map(float,row[1:])) for row in rows},expected)
        for profile,(bd,c,e,f,t,minimum,threshold) in expected.items():
            for angle in (34,38):
                side=math.tan(math.radians(angle/2))
                opening=bd+2*c*side;floor=bd-2*(t-c)*side
                self.assertGreater(floor,0)
                self.assertLess(opening,e)
                self.assertLess(opening/2,f)
                # Interpolate between the actual top/bottom lines independently.
                self.assertAlmostEqual(opening+(floor-opening)*c/t,bd,places=12)
            for count in (1,2,8):
                centres=[f+i*e for i in range(count)];width=2*f+(count-1)*e
                self.assertEqual(centres[0],f);self.assertEqual(width-centres[-1],f)

    def test_flat_crown_boundaries_are_not_invented(self):
        # Forbo printed page 7: 'and' pairs remain discrete, not intervals.
        rows=self.pages['02-BELT-DRIVES/02-FLAT-PULLEYS']['rows']
        self.assertEqual(rows,[['40 … 112','0.3','0.3'],['125, 140','0.4','0.4'],['160, 180','0.5','0.5'],
            ['200, 224','0.6','0.6'],['250, 355','0.8','0.8'],['400 … 500','1.0','1.0'],
            ['560 … 710','1.2','1.2'],['800 … 1000','1.2','1.5'],['1120 … 1400','1.5','2.0'],['1600 … 2000','1.8','2.5']])
        for text in self.data['labels']['flat_bounds']:self.assertIn('250',text);self.assertIn('2000',text)

    def test_schematic_geometry_independently(self):
        root=ROOT/self.data['root']
        groove=etree.parse(str(root/'02-BELT-DRIVES/01-V-PULLEYS/0000-index/v-pulley.svg')).xpath('//*[@id="groove"]')[0]
        opening=float(groove.get('data-opening'));floor=float(groove.get('data-floor'))
        angle=math.degrees(2*math.atan((opening-floor)/(2*11)))
        self.assertAlmostEqual(angle,34,places=10)
        self.assertAlmostEqual(opening-(opening-floor)*2/11,8.5,places=10)
        belt=etree.parse(str(root/'02-BELT-DRIVES/02-FLAT-PULLEYS/0000-index/flat-pulley.svg')).xpath('//*[@id="open-belt"]')[0]
        circles=belt.xpath('./*[local-name()="circle"]')
        radii=[float(c.get('r')) for c in circles];centres=[(float(c.get('cx')),float(c.get('cy'))) for c in circles]
        lengths=[]
        for path in belt.xpath('./*[@class="line tangent"]'):
            x1,y1,x2,y2=map(float,re.findall(r'-?\d+(?:\.\d+)?',path.get('d')))
            dx,dy=x2-x1,y2-y1;lengths.append(math.hypot(dx,dy))
            for point,centre,radius in zip(((x1,y1),(x2,y2)),centres,radii):
                rx,ry=point[0]-centre[0],point[1]-centre[1]
                self.assertAlmostEqual(math.hypot(rx,ry),radius,places=10)
                self.assertAlmostEqual(rx*dx+ry*dy,0,places=8)
        self.assertAlmostEqual(lengths[0],math.sqrt(170**2-30**2),places=10)
        R,r,C=60,30,170;delta=R-r;beta=math.pi-2*math.asin(delta/C)
        via_lengths=sum(lengths)+beta*r+(2*math.pi-beta)*R
        formula=2*math.sqrt(C*C-delta*delta)+math.pi*(R+r)+2*delta*math.asin(delta/C)
        self.assertAlmostEqual(via_lengths,formula,places=10)

    def test_generated_pages_and_internal_links(self):
        for name in ('shaft','gear','transmission'):
            data=GEN['load_data'](ROOT/f'tools/data/{name}-tables.json')
            for page in data['pages']:
                folder=ROOT/data['root']/page['path']/'0000-index'
                self.assertEqual((folder/'metadata.ini').read_text(encoding='utf-8'),GEN['metadata'](data,page))
                if not page['rows']:continue
                for lang in data['languages']:
                    text=(folder/f'index_{lang}.html').read_text(encoding='utf-8')
                    self.assertEqual(text,GEN['render'](data,page,lang))
                    document=html.fromstring(text)
                    for attr in document.xpath('//@href | //@src'):
                        target=urlsplit(attr)
                        if target.scheme or target.netloc or not target.path:continue
                        self.assertTrue((folder/unquote(target.path)).is_file(),(folder,attr))
                    if name=='transmission':self.assertFalse(document.xpath('//footer/a'))
        self.assertFalse((ROOT/'config/lib/03-ENGINEERING-TABLES/04-SHAFTS-SPLINES-GEARS/06-GEARS').exists())

if __name__=='__main__':unittest.main()
