"""Install the verified native Parts, localized BOM index and CAD thumbnails once."""
import argparse
import configparser
import json
from pathlib import Path
import runpy
import shutil
import struct
from datetime import datetime, timezone

pins = runpy.run_path(str(Path(__file__).with_name('generate-pin-library.py')))
update_ini = runpy.run_path(str(Path(__file__).with_name('install-fastener-library.py')))['update_ini']


def install(stage, renders):
    if not __debug__ or any(p.is_relative_to(pins['ROOT']/'config') for p in (stage, renders)):
        raise ValueError('Use staging directories with Python assertions enabled')
    records = {}
    for path in (stage/'validation').glob('*/results.jsonl'):
        for line in path.read_text(encoding='utf-8').splitlines():
            item = json.loads(line)
            assert item['model'] not in records, path
            records[item['model']] = item
    changes = {}
    copy = []
    identities = set()
    for i, folder, d, length, _ in pins['variants']():
        iso = pins['ISO'][i]
        filename = f"{pins['CODES'][i]}-ISO{iso}-D{d:g}x{length:g}.prtz"
        part = stage/folder/filename
        record = records.pop(filename)
        assert record['stock'] == f'Ø{d:g}x{length:g}'
        config = configparser.RawConfigParser()
        config.read(part, encoding='utf-8')
        identity = config['Document']['document_id']
        assert identity and identity not in identities, part
        identities.add(identity)
        values = json.loads(config['UserParameterValues']['data'])
        assert values['stock'][''] == record['stock'] and values['standard'][''] == f'ISO {iso}'
        assert abs(float(values['mass']['']) - record['mass']) < 1e-9 and record['mass'] > 0
        assert values['name'] == dict(zip(pins['LANGS'], pins['NAMES'][i].split('|')))
        target = pins['LIB']/folder
        rel = '0000-index/thumbnails/' + filename + '.png'
        image = renders/folder/rel
        data = image.read_bytes()
        assert data[:8] == b'\x89PNG\r\n\x1a\n' and struct.unpack('>II', data[16:24]) == (320, 240)
        assert not (target/filename).exists() and not (target/rel).exists(), filename
        copy.extend(((part, target/filename), (image, target/rel)))
        index = target/'0000-index/metadata.ini'
        assert index.is_file()
        ini = changes.setdefault(index, {'Directory': {'AutoIndex': 'true'}, 'Parameters': {}, 'Parts': {}, 'Files': {}})
        stem = part.stem
        for key, text in pins['LABELS'].items():
            for lang, label in zip(pins['LANGS'], text.split('|')):
                assert config['UserParameterLabels'][key+'\\'+lang] == label, (part, key)
                ini['Parameters'][key+'\\Label\\'+lang] = label
            for lang, value in values[key].items():
                ini['Parts'][stem+'\\'+key+('\\'+lang if lang else '')] = value
        modified = datetime.fromtimestamp(part.stat().st_mtime, timezone.utc).isoformat(timespec='milliseconds')
        ini['Files'].update({stem+'\\Path': filename, stem+'\\Provider': 'zima-cad',
                             stem+'\\ModifiedUtc': modified.replace('+00:00', 'Z'), stem+'\\Thumbnail': rel})
    assert not records and len(changes) == len(pins['ISO']) and len(identities) == 1755
    for src, dst in copy:
        dst.parent.mkdir(exist_ok=True, parents=True)
        shutil.copy2(src, dst)
    for index, ini in changes.items():
        update_ini(index, ini)
        text = index.read_text(encoding='utf-8')
        text = text.replace('Parameters=@Invalid()', 'Parameters=name, standard, stock, material, quantity, mass')
        index.write_text(text, encoding='utf-8', newline='\n')
    print(f'Installed {len(identities)} unique pin Parts and thumbnails in {len(changes)} directories')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--renders', type=Path)
    args = parser.parse_args()
    install(args.stage.resolve(), (args.renders or args.stage).resolve())
