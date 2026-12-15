"""Maintain sortable stock filenames and the shared native CAD parameter index."""
import argparse
import configparser
from datetime import datetime, timezone
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
LIBRARY = ROOT / 'config/lib/02-ENGINEERING-TABLES/15-SEMI-FINISHED'
LANGUAGES = ('cs', 'en', 'de', 'fr', 'ru')
PARAMETERS = {
    'name': ('Název', 'Name', 'Name', 'Nom', 'Наименование'),
    'standard': ('Norma', 'Standard', 'Norm', 'Norme', 'Стандарт'),
    'stock': ('Polotovar', 'Stock', 'Halbzeug', 'Demi-produit', 'Заготовка'),
    'material': ('Materiál', 'Material', 'Werkstoff', 'Matériau', 'Материал'),
    'quantity': ('Množství', 'Quantity', 'Menge', 'Quantité', 'Количество'),
    'mass': ('Hmotnost [kg]', 'Mass [kg]', 'Masse [kg]', 'Masse [kg]', 'Масса [kg]'),
}
spec = importlib.util.spec_from_file_location('stock_ini', ROOT / 'tools/install-fastener-library.py')
ini = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ini)


def sortable_name(name):
    match = re.fullmatch(r'(SHS|RHS|IPN|IPE|UPN|UPE|T|EA|UA)-(EN\d+(?:-\d+)?)-(.+)-L(\d+)\.prtz', name)
    if not match:
        return name
    family, standard, size, length = match.groups()
    sizes = []
    for dimension in size.split('x'):
        assert re.fullmatch(r'\d+(?:\.\d+)?', dimension), name
        whole, dot, fraction = dimension.partition('.')
        sizes.append(whole.zfill(3) + dot + fraction)
    return f'{family}-{standard}-{"x".join(sizes)}-L{length}.prtz'


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--angles-only', action='store_true', help='Limit metadata refresh to equal and unequal angles.')
    args = parser.parse_args()
    library = LIBRARY.resolve()
    scope = library/'09-ANGLES' if args.angles_only else library
    before = {p: digest(p) for p in scope.rglob('*.prtz')}
    plans = [(p, p.with_name(sortable_name(p.name))) for p in before]
    for source, target in plans:
        assert source.parent == target.parent and target.is_relative_to(library)
        assert source == target or not target.exists(), target
    names = [target.name.casefold() for _, target in plans]
    other = {p.name.casefold() for p in library.parent.rglob('*.prtz') if not p.is_relative_to(scope)}
    assert len(set(names)) == len(names) and not (set(names) & other), 'Duplicate factory filename'
    renames = {str(source.relative_to(library)): str(target.relative_to(library))
               for source, target in plans if source != target}
    if args.check:
        assert not renames, renames
    else:
        for source, target in plans:
            if source == target:
                continue
            old_preview = source.parent / '0000-index/thumbnails' / (source.name + '.png')
            new_preview = target.parent / '0000-index/thumbnails' / (target.name + '.png')
            assert not new_preview.exists(), new_preview
            source.rename(target)
            if old_preview.exists():
                old_preview.rename(new_preview)
    data_path = ROOT / 'tools/data/stock-sections.json'
    data = json.loads(data_path.read_text(encoding='utf-8'))
    def update(value):
        if isinstance(value, dict):
            for key, child in value.items():
                if key == 'filename' and isinstance(child, str):
                    value[key] = sortable_name(child)
                else:
                    update(child)
        elif isinstance(value, list):
            for child in value:
                update(child)
    update(data)
    serialized = json.dumps(data, ensure_ascii=False, indent=2) + '\n'
    if args.check:
        assert data_path.read_text(encoding='utf-8') == serialized
    else:
        data_path.write_text(serialized, encoding='utf-8')
    for metadata in sorted(scope.rglob('metadata.ini')):
        folder = metadata.parent.parent
        changes = {'Directory': {'AutoIndex': 'true'}, 'Parts': {}, 'Files': {}}
        if folder == library:
            changes['Directory']['Parameters'] = ', '.join(PARAMETERS)
            changes['Parameters'] = {key + '\\Label\\' + language: label
                for key, labels in PARAMETERS.items() for language, label in zip(LANGUAGES, labels)}
        else:
            changes['Directory'].update(Parameters='', IncludeParameters=os.path.relpath(library, folder).replace('\\', '/'))
        for part in sorted(folder.glob('*.prtz')):
            native = configparser.RawConfigParser()
            native.read(part, encoding='utf-8-sig')
            values = json.loads(native['UserParameterValues']['data'])
            assert float(values['mass']['']) > 0 and set(values['name']) == set(LANGUAGES), part
            for key in PARAMETERS:
                for language, value in values[key].items():
                    changes['Parts'][part.stem + '\\' + key + ('\\' + language if language else '')] = value
            modified = datetime.fromtimestamp(part.stat().st_mtime, timezone.utc).isoformat(timespec='milliseconds').replace('+00:00', 'Z')
            changes['Files'].update({part.stem + '\\Path': part.name, part.stem + '\\Provider': 'zima-cad',
                part.stem + '\\ModifiedUtc': modified})
            preview = folder / '0000-index/thumbnails' / (part.name + '.png')
            if preview.is_file():
                changes['Files'][part.stem + '\\Thumbnail'] = preview.relative_to(folder).as_posix()
        changes = {section: items for section, items in changes.items() if items}
        if args.check:
            current = configparser.RawConfigParser()
            current.optionxform = str
            current.read(metadata, encoding='utf-8-sig')
            for section, items in changes.items():
                for key, value in items.items():
                    # Preserve QSettings scalar escaping and its Parameters list syntax.
                    expected = str(value) if key == 'Parameters' else ini.qvalue(value)
                    assert current[section][key] == expected, (metadata, section, key)
        else:
            # Keep each Part's existing key group (including custom values)
            # attached to its new filename instead of appending a duplicate.
            moved = {a.stem: b.stem for a, b in plans if a != b and a.parent == folder}
            if moved:
                lines = metadata.read_text(encoding='utf-8').splitlines(keepends=True)
                for i, line in enumerate(lines):
                    stem, slash, suffix = line.partition('\\')
                    if slash and stem in moved:
                        lines[i] = moved[stem] + slash + suffix
                metadata.write_text(''.join(lines), encoding='utf-8')
            ini.update_ini(metadata, changes)
            text = metadata.read_text(encoding='utf-8')
            text = text.replace('Parameters="' + ', '.join(PARAMETERS) + '"', 'Parameters=' + ', '.join(PARAMETERS))
            metadata.write_text(text, encoding='utf-8')
    for source, target in plans:
        assert digest(target) == before[source], target
    if args.receipt:
        args.receipt.parent.mkdir(parents=True, exist_ok=True)
        args.receipt.write_text(json.dumps({'renames': renames,
            'sha256': {str(target.relative_to(library)): before[source] for source, target in plans}}, indent=2) + '\n')
    print(f'{len(plans)} native models unchanged; {len(renames)} filenames padded; shared CAD metadata verified')


if __name__ == '__main__':
    main()
