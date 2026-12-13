"""Verify ring Parts, index and thumbnails before a one-time catalogue installation."""
import argparse
import configparser
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import runpy
import shutil

pages = runpy.run_path(str(Path(__file__).with_name('ring-tables.py')))
rings = pages['rings']
update_ini = runpy.run_path(str(Path(__file__).with_name('install-fastener-library.py')))['update_ini']
LIB = rings['LIB']
LANGS = rings['LANGS']


def validate(stages):
    records = {}
    for stage in stages:
        if stage.is_relative_to(rings['ROOT']/'config') or not __debug__:
            raise ValueError('Use separate staging directories and enable assertions')
        for log in stage.glob('validation/*/results.jsonl'):
            for line in log.read_text(encoding='utf-8').splitlines():
                record = json.loads(line)
                assert record['model'] not in records, record['model']
                records[record['model']] = (stage, record)
    filenames = {p.name.casefold() for p in LIB.parents[1].rglob('*.prtz')}
    identities = set()
    rows = list(rings['variants']())
    changes = {}
    copies = []
    for row in rows:
        filename = row.stem+'.prtz'
        stage, record = records.pop(filename)
        assert filename.casefold() not in filenames, filename
        filenames.add(filename.casefold())
        part = stage/row.folder/filename
        rel = '0000-index/thumbnails/'+filename+'.png'
        image = stage/row.folder/rel
        assert hashlib.sha256(part.read_bytes()).hexdigest()==record['sha256']
        assert hashlib.sha256(image.read_bytes()).hexdigest()==record['png']
        assert record['volume']>0 and abs(record['volume']*7.85e-6-record['mass'])<1e-9
        config = configparser.RawConfigParser()
        config.read(part, encoding='utf-8')
        identity = config['Document']['document_id']
        assert identity and identity not in identities
        identities.add(identity)
        values = json.loads(config['UserParameterValues']['data'])
        assert all(values[key]==field for key,field in row.fields().items())
        assert values['stock']['']==record['stock']==f'Ø{row.size:g}x{row.s:g}'
        assert abs(float(values['mass'][''])-record['mass']) < 1e-9 and float(values['mass'][''])>0
        target = LIB/row.folder
        assert not (target/rel).exists() and not (target/filename).exists()
        copies.extend(((part,target/filename),(image,target/rel)))
        index = target/'0000-index/metadata.ini'
        ini = changes.setdefault(index, {'Directory':{'AutoIndex':'true'},'Parameters':{},'Parts':{},'Files':{}})
        for key,text in rings['PINS']['LABELS'].items():
            for lang,label in zip(LANGS,text.split('|')):
                assert config['UserParameterLabels'][key+'\\'+lang]==label
                ini['Parameters'][key+'\\Label\\'+lang] = label
            for lang,value in values[key].items():
                ini['Parts'][row.stem+'\\'+key+('\\'+lang if lang else '')] = value
        modified = datetime.fromtimestamp(part.stat().st_mtime, timezone.utc).isoformat(timespec='milliseconds')
        ini['Files'].update({row.stem+'\\Path':filename, row.stem+'\\Provider':'zima-cad',
            row.stem+'\\ModifiedUtc':modified.replace('+00:00','Z'), row.stem+'\\Thumbnail':rel})
    assert not records and len(identities)==293 and len(changes)==3
    return rows, copies, changes


def install(stages, diagrams):
    rows, copies, changes = validate(stages)
    contents = {}
    drawing = runpy.run_path(str(Path(__file__).with_name('draw-ring-library.py')))
    for folder, (din, _, _, _) in rings['FAMILIES'].items():
        group = [r for r in rows if r.folder==folder]
        dest = LIB/folder/'0000-index'
        svg = diagrams/(din+'.svg')
        jpeg = diagrams/(din+'.svg.jpg')
        sample = next(r for r in group if r.series==din and r.size==(5 if din=='6799' else 20))
        assert svg.read_text(encoding='utf-8')==drawing['diagram'](sample)
        assert jpeg.read_bytes().startswith(b'\xff\xd8') and jpeg.stat().st_size>10000
        copies.extend(((svg,dest/'ring.svg'),(jpeg,dest/'01.jpg')))
        for lang in LANGS:
            changes[dest/'metadata.ini']['Directory']['Label\\'+lang] = pages['title'](group,lang)
            contents[dest/f'index_{lang}.html'] = pages['page'](group,lang)
            copies.append((jpeg,dest/f'01_{lang}.jpg'))
    for src,dst in copies:
        dst.parent.mkdir(exist_ok=True, parents=True)
        shutil.copy2(src,dst)
    for index,ini in changes.items():
        update_ini(index,ini)
        text = index.read_text(encoding='utf-8').replace('Parameters=@Invalid()',
            'Parameters=name, standard, stock, material, quantity, mass')
        index.write_text(text,encoding='utf-8',newline='\n')
    for path,text in contents.items():
        path.write_text(text,encoding='utf-8',newline='\n')
    print(f'Installed {len(rows)} Parts with thumbnails and {len(contents)} reference pages')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=Path, action='append', required=True)
    parser.add_argument('--diagrams', type=Path, required=True)
    args = parser.parse_args()
    install([p.resolve() for p in args.stage],args.diagrams.resolve())
