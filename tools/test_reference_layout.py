"""Whole-library source preservation, localization and logical-layout checks."""
import hashlib,importlib.util,json,math,re,unittest
from collections import Counter
from pathlib import Path
from lxml import html
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('references',ROOT/'tools/generate-reference-tables.py')
generator=importlib.util.module_from_spec(spec);spec.loader.exec_module(generator)


class LogicalReferences(unittest.TestCase):
    def test_long_references_keep_headers_visible(self):
        checked=0
        for name in ['unit','general','tolerance','thread','shaft','gear','transmission','fastener','remaining']:
            data=generator.load_data(ROOT/f'tools/data/{name}-tables.json')
            for topic in data['pages']:
                if max((len(block['rows']) for block in generator.table_blocks(topic)),default=0)<16:continue
                self.assertTrue(topic.get('freeze_header'),(name,topic['path']))
                for language in data['languages']:
                    document=html.fromstring(generator.render(data,topic,language))
                    self.assertTrue(document.xpath('//div[contains(@class,"table-scroll--frozen")]'),(name,topic['path'],language))
                checked+=1
        self.assertGreater(checked,100)

    def test_retired_source_evidence_and_archive_paths(self):
        retained=0
        for name in ['shaft','fastener']:
            data=generator.load_data(ROOT/f'tools/data/{name}-tables.json')
            folder=ROOT/data['root']/'0000-index/retained-source'
            manifest=json.loads((folder/'manifest.json').read_text(encoding='utf-8'))
            originals=set()
            for record in manifest['files']:
                self.assertNotIn(record['original_path'],originals)
                originals.add(record['original_path'])
                source=folder/record['file']
                self.assertEqual(source.parent,folder)
                self.assertEqual(hashlib.sha256(source.read_bytes()).hexdigest(),record['sha256'])
                retained+=1
            for path in folder.rglob('*'):
                if path.is_file():
                    member='ZIMA-CAD/source/2026101505/'+path.relative_to(ROOT).as_posix()
                    self.assertLessEqual(len(member.encode('utf-16-le'))//2,180)
        self.assertEqual(retained,80)

    def test_remaining_original_data_is_not_silently_repaired(self):
        data=generator.load_data(ROOT/'tools/data/remaining-tables.json')
        original=json.loads((ROOT/'tools/data/remaining-source-tables.json').read_text(encoding='utf-8'))
        rebuilt={}
        for topic in data['pages']:
            for block in generator.table_blocks(topic):
                if not block.get('source_table'):continue
                rows=rebuilt.setdefault(block['source_table'],{})
                for i,row in enumerate(block['rows']):
                    target=rows.setdefault(block['source_rows'][0]+i,{})
                    for c,value in zip(block['source_columns'],row):
                        if c in target:self.assertEqual(target[c],value)
                        target[c]=value
        self.assertEqual(set(rebuilt),set(data['curated_source_tables']))
        numeric=lambda s: re.sub(r'\s+','',s.replace('&plus;','+').replace('&pm;','±').replace(' až ','…').replace(',','.'))
        checked=0
        for name,table in data['curated_source_tables'].items():
            for i,row in enumerate(table['rows']):
                self.assertEqual([rebuilt[name][i][c] for c in range(len(row))],row)
            topic,index=name.rsplit('#',1)
            old=original[topic]['tables'][int(index)][table['original_header_rows']:]
            # Compare numeric values independently of the curated translations.
            old_values=Counter(numeric(c) for row in old for c in row if re.search(r'\d',c) and not re.search(r'[A-Za-zěščřžýáíéúů]',c.replace('&plus;','').replace('&pm;','').replace('až','')))
            new_values=Counter(numeric(c) for row in table['rows'] for c in row if isinstance(c,str) and re.search(r'\d',c) and not re.search(r'[A-Za-zěščřžýáíéúů]',c))
            self.assertEqual(old_values,new_values,name);checked+=sum(old_values.values())
        self.assertGreater(checked,3000)

    def test_logical_topics_and_section_localization(self):
        pages=0;sections=0
        for name in ['unit','general','tolerance','thread','shaft','gear','transmission','fastener','remaining']:
            data=generator.load_data(ROOT/f'tools/data/{name}-tables.json')
            for topic in data['pages']:
                if not topic['rows']:continue
                pages+=1
                for block in generator.table_blocks(topic):
                    sections+=1
                    for row in block['rows']:
                        for cell in row:
                            if isinstance(cell,str):
                                self.assertIsNone(re.search(r'[ěčřůďťň]|\b(?:přes|podle|dle|až)\b',cell.replace('ČSN','CSN'),re.I),(name,topic['path'],cell))
                    for key in block['headers']:
                        self.assertEqual(len(data['labels'][key]),len(data['languages']),(name,key))
                for lang in data['languages']:
                    text=generator.render(data,topic,lang)
                    document=html.fromstring(text)
                    screen_tables=document.xpath('//table[not(ancestor::div[contains(concat(" ",normalize-space(@class)," ")," print-only ")])]')
                    # Archived mass-only blocks remain source evidence, but
                    # the agreed presentation omits them from screen tables.
                    blocks=list(generator.presentation_table_blocks(topic))
                    expected_tables=len(blocks)
                    if topic.get('thread_dimension_rows'):
                        # Size ranges share one dimensional matrix; context and
                        # independent length-availability tables remain separate.
                        ranges=sum(block['headers'][0]=='parameter' for block in blocks)
                        self.assertGreater(ranges,0)
                        expected_tables-=ranges-1
                    if topic.get('continuous_table'):expected_tables=1
                    self.assertEqual(len(screen_tables),expected_tables,(name,topic['path'],lang))
                    self.assertIn(f'<html lang="{lang}">',text)
                    for figure in topic.get('figures',[]):
                        self.assertLess(text.index('<figure'),text.index('<table>'))
        # Keep the finite count synchronized with every reviewed visible topic,
        # including the later cap, coupling, flange, wheel, insert-lock,
        # pressed-wing, formed-nose and spherical-washer additions.
        # Two chain drive topics added, retired E-design redirect removed.
        # Three previously empty retainer categories now have dimension tables.
        # Five rolling bearing families have independent dimension tables.
        # Stock (13), rails (2), bushes (3), seals (4), KM/MB (2),
        # fine spline overview and weld symbols.
        self.assertEqual(pages,337)
        self.assertGreater(sections,pages)

    def test_rolling_bearing_dimensions_and_sources(self):
        data=generator.load_data(ROOT/'tools/data/remaining-tables.json')
        root='09-BEARINGS/02-ROLLING'
        pages={p['path']:p for p in data['pages'] if p['path']==root or p['path'].startswith(root+'/')}
        sizes={'01-BALL':67,'02-CYLINDRICAL':3,'03-NEEDLE':3,'04-TAPERED':3,'05-SPHERICAL':3}
        for folder,count in sizes.items():
            page=pages[f'{root}/{folder}']
            self.assertEqual(len(page['rows']),count)
            for name,*values in page['rows']:
                self.assertEqual(len(values)+1,len(page['headers']))
                self.assertTrue(all(float(v)>0 for v in values),name)
                self.assertLess(float(values[0]),float(values[1]),name)
        self.assertEqual(pages[root+'/04-TAPERED']['headers'][3:],['br_mm_T','br_mm_B','br_mm_C','br_mm_R'])
        self.assertEqual(pages[root+'/03-NEEDLE']['headers'][1:],['br_mm_Fw','br_mm_Ew','br_mm_Bc'])
        for folder in sizes.keys()-{'03-NEEDLE'}:
            page=pages[f'{root}/{folder}']
            self.assertIn('br_rounds',page['notes'])
            for block in [page]+page['sections']:
                self.assertEqual(block['headers'][-1],'br_mm_R')
                for name,d,D,width,*other,radius in block['rows']:
                    self.assertGreater(float(radius),0,name)
                    self.assertLess(float(radius)*2,min(float(width),(float(D)-float(d))/2),name)
        for page in pages.values():
            self.assertTrue(page['sources'])
            for key in page['sources']:
                self.assertTrue(data['sources'][key]['url'].startswith('https://www.iso.org/standard/'),key)
            for lang in data['languages']:
                view=html.fromstring(generator.render(data,page,lang))
                self.assertEqual(len(view.xpath('//footer/a')),len(page['sources']))
                if page['path']==root:
                    hrefs=view.xpath('//ul[@class="topics"]//a/@href')
                    for folder in sizes:
                        self.assertIn(f'../{folder}/0000-index/index_{lang}.html',hrefs)

    def test_published_bearing_index(self):
        import configparser
        def read(path):
            ini=configparser.RawConfigParser()
            ini.optionxform=str
            with path.open(encoding='utf-8') as stream:
                ini.read_file(stream)
            return ini

        data=generator.load_data(ROOT/'tools/data/remaining-tables.json')
        checked=0
        for page in data['pages']:
            if not page['path'].startswith('09-BEARINGS/02-ROLLING/'):
                continue
            folder=ROOT/data['root']/page['path']
            index=folder/'0000-index'
            meta=read(index/'metadata.ini')
            for lang in data['languages']:
                self.assertEqual((index/f'index_{lang}.html').read_text(encoding='utf-8'),
                                 generator.render(data,page,lang))
            for part in folder.glob('*-generated.prtz'):
                checked+=1
                key=part.stem+'\\'
                self.assertEqual(meta['Files'][key+'Path'],part.name)
                thumbnail=meta['Files'][key+'Thumbnail']
                self.assertEqual(thumbnail,'0000-index/thumbnails/'+part.name+'.png')
                self.assertTrue((folder/thumbnail).read_bytes().startswith(b'\x89PNG\r\n\x1a\n'))
                values=json.loads(read(part)['UserParameterValues']['Data'])
                for field in ('stock','mass'):
                    self.assertEqual(meta['Parts'][key+field],values[field][''],part.name)
        self.assertEqual(checked,8)

    def test_bearing_sections(self):
        import xml.etree.ElementTree as ET
        spec=importlib.util.spec_from_file_location('bearing_sections',ROOT/'tools/bearing_sections.py')
        bearing=importlib.util.module_from_spec(spec)
        spec.loader.exec_module(bearing)
        base=ROOT/'config/lib/02-ENGINEERING-TABLES/0000-index/diagrams'
        data=generator.load_data(ROOT/'tools/data/remaining-tables.json')
        pages=[p for p in data['pages'] if p['path'].startswith('09-BEARINGS/02-ROLLING/')]
        figures=[(p,fig) for p in pages for fig in p['figures']]
        self.assertEqual(len(figures),6)
        for file,svg in bearing.diagrams():
            self.assertEqual((base/file).read_text(encoding='utf-8'),svg)
            page,fig=next((p,f) for p,f in figures if Path(f['path']).name==file)
            example=data['labels'][fig['caption']][1].split(' · ')[0]
            block,row=next((b,r) for b in generator.table_blocks(page)
                           for r in b['rows'] if r[0]==example)
            drawing=ET.fromstring(svg)
            labels=[t.text.removeprefix('Ø') for t in drawing.findall('.//{*}text')]
            self.assertCountEqual(labels,[c.removeprefix('br_mm_') for c in block['headers'][1:]])
            width,height=map(float,drawing.attrib['viewBox'].split()[2:])
            self.assertEqual(fig['aspect_ratio'],[width,height])
            mm=height/60
            top=261-130 if example=='30205' else 237-130
            y0=top+130
            x0=463
            half_width=130*float(row[3])/float(row[2])
            offsets=[0.,0.]
            if example=='30205':
                offsets=[260*(float(row[3])-float(row[k]))/float(row[2]) for k in (4,5)]
            elif example.startswith('K'):
                offsets=[half_width*2*.072]*2
                top+=3
            spans=[]
            for dim in drawing.findall('.//{*}path[@class="dim"]'):
                a,b,c,d=map(float,re.findall(r'[0-9.]+',dim.attrib['d']))
                symbol=labels[len(spans)]
                spans.append(math.hypot(c-a,d-b))
                if symbol in ('d','Fw'):
                    self.assertAlmostEqual((x0-half_width+offsets[0]-a)/mm,8,places=3)
                elif symbol in ('D','Ew'):
                    self.assertAlmostEqual((a-x0-half_width+offsets[1])/mm,8,places=3)
                elif symbol=='B' and example=='30205':
                    self.assertAlmostEqual((b-y0+130*float(row[1])/float(row[2]))/mm,8,places=3)
                else:
                    self.assertAlmostEqual((top-b)/mm,14 if symbol=='T' and example=='30205' else 8,places=3)
            if example.startswith('K'):
                self.assertNotIn('R',labels)
            else:
                self.assertEqual(labels.pop(),'R')
                # Two mounting arcs per ring, repeated on both sides of the axis.
                radius=260*float(row[block['headers'].index('br_mm_R')])/float(row[2])
                arcs=re.findall(r'A([0-9.]+) ([0-9.]+) 0 0 [01] ',svg)
                self.assertEqual(sum(abs(float(a)-radius)<1e-4 and a==b for a,b in arcs),8)
                leader=drawing.find('.//{*}path[@marker-end="url(#arrow)"]')
                _,_,tx,ty=map(float,re.findall(r'[0-9.]+',leader.attrib['d']))
                side=1 if example=='51105' else -1
                cx=x0+side*(half_width-radius)
                self.assertAlmostEqual(math.hypot(tx-cx,ty-top-radius),radius,places=3)
            self.assertEqual(len(spans),len(labels))
            for symbol,length in zip(labels,spans):
                value=float(row[block['headers'].index('br_mm_'+symbol)])
                self.assertAlmostEqual(length/260,value/float(row[2]),places=4)
            self.assertEqual(svg.count('stroke-dasharray'),1)
            self.assertIn('.axis{',svg)

    def test_analytical_examples_and_unit_factors(self):
        # Independent examples check dimensional conversions used by new pages.
        density=7850;area=math.pi*20**2/4;length=1000
        mass=density*area*length*1e-9
        self.assertAlmostEqual(mass,2.46615023306799)
        pitch=12.7;teeth=20;diameter=pitch/math.sin(math.pi/teeth)
        self.assertAlmostEqual(diameter*math.sin(math.pi/teeth),pitch)
        self.assertAlmostEqual(12.7*20*60/60000,.254)
        self.assertAlmostEqual(10**6*8/(60*1000),133.333333333333)
        self.assertAlmostEqual(4/math.sqrt(2),2.82842712474619)
        self.assertAlmostEqual(math.sqrt(3)*10**2/2,86.6025403784439)


if __name__=='__main__':unittest.main()
