"""Validate factory retainers, their Family rows and localized File Manager index."""
import configparser
import json
from pathlib import Path
import struct
from urllib.parse import urlsplit
from xml.etree import ElementTree
from lxml import html
from retainer_views import diagrams, EXAMPLES
from retainer_catalogue import catalogue, DATA, ROOT

LIB=DATA.parents[1]/'config/lib/02-ENGINEERING-TABLES'
BASE=LIB/ROOT
LANGS=('cs','en','de','fr','ru','pl','it')


def contents(path):
    ini=configparser.RawConfigParser()
    ini.optionxform=str
    with path.open(encoding='utf-8') as stream:
        ini.read_file(stream)
    return ini


def inventory():
    """Map filenames to commercial stock, standard and ordered Family row names."""
    split={}
    for row in json.loads((DATA/'split-pins.json').read_bytes())['sizes']:
        d=row['nominal']
        stem=f'SP-ISO1234-D{d:04.1f}x'
        states=[]
        for length in row['lengths']:
            stock=f'{d:g}x{length}'
            split[stem+f'{length:03}']=(stock,'ISO 1234',[])
            states.extend('ISO1234-'+stock+'-'+state for state in ('B','S'))
        length=row['default']
        split[stem+f'{length:03}-generated']=(f'{d:g}x{length}','ISO 1234',states)
    yield '01-SPLIT',split
    linch={}
    for d,length in [(6,42),(8,42),(10,45),(12,45)]:
        stem=f'LP-DIN11023-D{d:02}x{length}'
        stock=f'{d}x{length}'
        linch[stem]=(stock,'DIN 11023',[])
        linch[stem+'-generated']=(stock,'DIN 11023',[stock+'-C',stock+'-O'])
    yield '11-LINCHPIN',linch
    for series in catalogue():
        folder=series['folder']
        prefix='t=' if folder=='08-PIN-CLIPS' else 'Ø'
        parts={r['name']:(prefix+f"{r['size']:g}",series['standard'],[]) for r in series['rows']}
        first=next(iter(parts))
        parts[first+'-generated']=(*parts[first][:2],list(parts))
        yield folder,parts


def validate_pages():
    svg=dict(diagrams())
    data=json.loads((DATA/'remaining-tables.json').read_bytes())
    pages={p['path'].split('/')[-1]:p for p in data['pages'] if p['path'].startswith(ROOT)}
    assert len(pages)==11 and len(svg)==8
    split=pages['01-SPLIT']
    sizes=json.loads((DATA/'split-pins.json').read_bytes())['sizes']
    assert len(sizes)==len(split['rows'])==16
    for s,row in zip(sizes,split['rows']):
        assert [float(v) for v in row[:-1]]==[s['nominal'],s['diameter'],s['excess'],s['head'],2*s['diameter']]
        assert list(map(int,row[-1].split(' · ')))==s['lengths']
    links=0
    for folder,page in pages.items():
        index=BASE/folder/'0000-index'
        meta=contents(index/'metadata.ini')
        if folder in svg:
            assert (index/'dimensions.svg').read_text(encoding='utf-8')==svg[folder]
            drawing=ElementTree.fromstring(svg[folder])
            assert len(drawing.findall('{*}text'))>=3 and svg[folder].count('stroke-dasharray')==1
        for code in LANGS:
            doc=html.fromstring((index/f'index_{code}.html').read_text(encoding='utf-8'))
            assert doc.get('lang')==code and doc.xpath('//table'),(folder,code)
            if folder in svg:
                title=meta['Directory']['Label\\'+code].strip('"')
                assert title==doc.xpath('//h1')[0].text_content()
                if folder=='01-SPLIT':
                    assert 'ISO 1234' in title and 'ČSN' not in title
                    assert 'ČSN 02 1781' in doc.text_content()
                views=doc.xpath('//figure/img/@src')
                assert len(views)==2 and views[0]=='dimensions.svg' and EXAMPLES[folder] in views[1]
                assert len(doc.xpath('//footer/a'))==len(page['sources'])
            for ref in doc.xpath('//@href|//@src'):
                parsed=urlsplit(ref)
                if not parsed.scheme and parsed.path:
                    assert (index/parsed.path).is_file(),(folder,code,ref)
                    links+=1
    print(len(pages)*len(LANGS),'localized pages,',links,'local links')


def validate(base=BASE):
    assert __debug__
    identifiers=set()
    for folder,expected in inventory():
        root=base/folder
        meta=contents(root/'0000-index/metadata.ini')
        assert meta['Directory']['AutoIndex']=='true'
        assert all(meta['Directory']['Label\\'+code] for code in LANGS)
        assert sorted(root.glob('*.prtz'))==sorted(root/(name+'.prtz') for name in expected),folder
        assert {k.split('\\')[0] for k in meta['Files']}==set(expected)=={k.split('\\')[0] for k in meta['Parts']}
        assert {p.stem for p in (root/'0000-index/thumbnails').glob('*.prtz.png')}=={k+'.prtz' for k in expected}
        assert sorted(k for k in expected if not k.endswith('-generated'))==[k for k in expected if not k.endswith('-generated')]
        for stem,(stock,standard,states) in expected.items():
            name=stem+'.prtz'
            doc=contents(root/name)
            identity=doc['Document']['document_id']
            assert identity and identity not in identifiers,name
            identifiers.add(identity)
            assert doc['Document']['name']==stem,name
            table=doc['Document']['family_table']
            rows=json.loads(table)['instances'] if table else []
            assert [r['name'] for r in rows]==states,name
            values=json.loads(doc['UserParameterValues']['Data'])
            assert values['stock']['']==stock and values['standard']['']==standard,name
            assert float(values['mass'][''])>0 and values['material']['']=='S235JR',name
            for key in ('stock','standard','mass','material','quantity'):
                assert meta['Parts'][stem+'\\'+key]==values[key][''],name
            for lang in LANGS:
                assert meta['Parts'][stem+'\\name\\'+lang]==values['name'][lang] and values['name'][lang],name
            assert meta['Files'][stem+'\\Path']==name
            thumbnail=meta['Files'][stem+'\\Thumbnail']
            assert thumbnail=='0000-index/thumbnails/'+name+'.png'
            image=(root/thumbnail).read_bytes()
            assert image.startswith(b'\x89PNG\r\n\x1a\n') and struct.unpack('>II',image[16:24])==(320,240),name
        print(folder,len(expected),sum(len(states) for _,_,states in expected.values()))
    names={}
    for part in LIB.rglob('*.prtz'):
        key=part.name.casefold()
        assert key not in names,(names.get(key),part)
        names[key]=part
    print(len(names),'unique engineering Part names')


if __name__=='__main__':
    if not __debug__:
        raise RuntimeError('Assertions required')
    validate()
    validate_pages()
