"""Check filename order, Family rows and preview links in the installed pin and key libraries."""
from collections import defaultdict
from pathlib import Path
import json
import re
import runpy

ROOT = Path(__file__).resolve().parents[1]
TABLES = ROOT / 'config/lib/02-ENGINEERING-TABLES'


def check_order(files):
    groups = defaultdict(list)
    for path in sorted(files):
        if path.name.endswith('-generated.prtz'):
            continue
        prefix, dimensions = path.stem.rsplit('-', 1)
        groups[prefix].append(tuple(map(float, dimensions.removeprefix('D').split('x'))))
    for series, sizes in groups.items():
        assert sizes == sorted(set(sizes)), f'Sizes out of order or duplicated in {series}'


def verify():
    if not __debug__:
        raise RuntimeError('Run the library checks with assertions enabled')
    names = set()
    for path in TABLES.rglob('*.prtz'):
        name = path.name.casefold()
        assert name not in names, path
        names.add(name)
    pins = runpy.run_path(str(ROOT / 'tools/generate-pin-library.py'))
    keys = runpy.run_path(str(ROOT / 'tools/generate-key-library.py'))
    singles = set()
    families = defaultdict(list)
    for i, folder, d, length, _ in pins['variants']():
        part = pins['LIB'] / folder / pins['pin_filename'](i, d, length)
        generic = part.with_name(part.stem.rsplit('x', 1)[0] + '-generated.prtz')
        singles.add(part)
        families[generic].append(part.stem)
    for generic, members in families.items():
        table = next(line for line in generic.read_bytes().splitlines() if line.startswith(b'family_table='))
        instances = json.loads(table.split(b'=', 1)[1])['instances']
        assert [row['name'] for row in instances] == sorted(members), generic
    dowels = singles | set(families)
    assert dowels == set(pins['LIB'].rglob('*.prtz'))
    root = TABLES / '08-KEYS-KEYWAYS'
    key_files = {root / ('04-WOODRUFF' if row['woodruff'] else '02-PARALLEL') / row['filename']
                 for row in keys['variants']() + keys['variants'](True)}
    assert key_files == set(root.rglob('*.prtz'))
    check_order(dowels | key_files)
    indexes = {}
    for part in dowels | key_files:
        assert b'name=' + part.stem.encode() in part.read_bytes().splitlines(), part
        index = part.parent / '0000-index'
        thumb = 'thumbnails/' + (part.name if part in dowels else part.stem) + '.png'
        assert (index / thumb).is_file(), thumb
        if part in dowels:
            if index not in indexes:
                indexes[index] = set((index / 'metadata.ini').read_text(encoding='utf-8-sig').splitlines())
            assert part.stem + '\\Path=' + part.name in indexes[index], part
            assert part.stem + '\\Thumbnail=0000-index/' + thumb in indexes[index], part
    for page in root.rglob('index_*.html'):
        for link in re.findall(r'src="(thumbnails/[^"]+)"', page.read_text(encoding='utf-8')):
            assert (page.parent / link).is_file(), (page, link)
    print(f'{len(singles)} pins, {len(families)} families and {len(key_files)} keys in numeric order')


if __name__ == '__main__':
    verify()
