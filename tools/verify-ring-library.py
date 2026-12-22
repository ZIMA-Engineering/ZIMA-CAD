"""Read back installed retaining ring models, tables, thumbnails and catalogue metadata."""
from collections import Counter
import configparser
import json
from pathlib import Path
import runpy
import struct

pages = runpy.run_path(str(Path(__file__).with_name('ring-tables.py')))
drawing = runpy.run_path(str(Path(__file__).with_name('draw-ring-library.py')))
rings = pages['rings']
LIB, LANGS = rings['LIB'], rings['LANGS']


def read_ini(path):
    ini = configparser.RawConfigParser()
    ini.optionxform = str
    with path.open(encoding='utf-8') as stream:
        ini.read_file(stream)
    return ini


def verify():
    if not __debug__:
        raise ValueError('Enable assertions to verify the catalogue')
    rows = list(rings['variants']())
    assert Counter(row.series for row in rows) == {
        '471': 58, '472': 54, '6799': 17, '022929': 11, '022930': 76, '022931': 77}
    names = Counter(p.name.casefold() for p in LIB.parents[1].rglob('*.prtz'))
    archive = Path(__file__).with_name('data')/'remaining-tables.json'
    protected = json.loads(archive.read_text(encoding='utf-8'))['native_catalogue_pages']
    for series in {r.series for r in rows}:
        ordered = sorted((r for r in rows if r.series == series), key=lambda r: r.stem)
        assert [r.size for r in ordered] == sorted(r.size for r in ordered), series
    identities = set()
    for folder, (din, _, _, _) in rings['FAMILIES'].items():
        assert (LIB/folder).relative_to(LIB.parents[1]).as_posix() in protected, folder
        group = [r for r in rows if r.folder == folder]
        index = LIB/folder/'0000-index'
        ini = read_ini(index/'metadata.ini')
        files = ini['Files']
        families = {r.stem.rsplit('-D', 1)[0]+'-generated.prtz' for r in group}
        assert len(families) == 2
        for name in families:
            part = read_ini(index.parent/name)
            identity = part['Document']['document_id']
            assert identity and identity not in identities and names[name.casefold()] == 1
            identities.add(identity)
            key = name[:-5]
            prefix = key+'\\'
            assert part['Document']['name'] == key and files[prefix+'Path'] == name
            instances = json.loads(part['Document']['family_table'])['instances']
            series = key.removesuffix('-generated')+'-D'
            members = sorted(r.stem for r in group if r.stem.startswith(series))
            assert [i['name'] for i in instances] == members, name
            original = read_ini(index.parent/(members[0]+'.prtz'))
            assert part['UserParameterValues']['Data'] == original['UserParameterValues']['Data']
            thumb = index.parent/files[prefix+'Thumbnail']
            assert thumb.name == name+'.png'
            assert thumb.read_bytes() == (index.parent/files[members[0]+'\\Thumbnail']).read_bytes()
        expected = {r.stem+'.prtz' for r in group} | families
        assert {file.name for file in index.parent.glob('*.prtz')} == expected
        assert {v for key, v in files.items() if key.endswith('\\Path')} == expected
        assert {p.name for p in (index/'thumbnails').glob('*.prtz.png')} == {n+'.png' for n in expected}
        sample = next(r for r in group if r.series == din and r.size == (5 if din == '6799' else 20))
        assert (index/'ring.svg').read_text(encoding='utf-8') == drawing['diagram'](sample)
        jpeg = (index/'01.jpg').read_bytes()
        assert jpeg.startswith(b'\xff\xd8') and len(jpeg) > 10000
        for lang in LANGS:
            assert ini['Directory']['Label\\'+lang] == pages['title'](group, lang)
            assert (index/f'01_{lang}.jpg').read_bytes() == jpeg
            html = (index/f'index_{lang}.html').read_text(encoding='utf-8')
            assert html == pages['page'](group, lang), (folder, lang)
            assert html.count('<tr title="') == len(group)
        for key, labels in rings['PINS']['LABELS'].items():
            for lang, label in zip(LANGS, labels.split('|'), strict=True):
                assert ini['Parameters'][key+'\\Label\\'+lang] == label
        for row in group:
            prefix = row.stem+'\\'
            name = row.stem+'.prtz'
            assert names[name.casefold()] == 1 and files[prefix+'Path'] == name, name
            assert files[prefix+'Thumbnail'] == '0000-index/thumbnails/'+name+'.png'
            image = (index.parent/files[prefix+'Thumbnail']).read_bytes()
            assert image[:8] == b'\x89PNG\r\n\x1a\n' and struct.unpack('>II', image[16:24]) == (320, 240)
            part = read_ini(index.parent/name)
            assert part['Document']['name'] == row.stem, name
            assert row.stem.split('-D')[-1].split('x')[0].split('.')[0] == f'{int(row.size):03d}', name
            identity = part['Document']['document_id']
            assert identity and identity not in identities, name
            identities.add(identity)
            values = json.loads(part['UserParameterValues']['Data'])
            for key, value in row.fields().items():
                assert values[key] == value, (name, key)
            assert values['stock'][''] == f'Ø{row.size:g}x{row.s:g}', name
            edges, holes = rings['circlip' if row.hole else 'e_clip'](row)
            mass = rings['section_area'](edges, holes)*row.s*7.85e-6
            assert mass > 0 and abs(float(values['mass'][''])-mass) < 1e-9, name
            for key in rings['PINS']['LABELS']:
                for lang in LANGS:
                    assert part['UserParameterLabels'][key+'\\'+lang] == ini['Parameters'][key+'\\Label\\'+lang]
                for lang, value in values[key].items():
                    assert ini['Parts'][prefix+key+('\\'+lang if lang else '')] == value, (name, key)
    print(f'Checked {len(identities)} installed retaining ring Parts including six Family Tables in {len(LANGS)} languages.')


if __name__ == '__main__':
    verify()
