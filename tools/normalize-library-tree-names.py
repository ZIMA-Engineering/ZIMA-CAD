"""Audit and stage English Tree names in tracked factory Parts.

The audit reads authored name fields. Staging copies each source unchanged,
then uses native Tree rename, save and reopen, preserving the calculated packet.
Independent regeneration is compared with the unrenamed source using the same
kernel; it is not saved over the metadata-only staged result.
This utility never writes the factory library or a user document.
"""
import argparse
import collections
import json
from pathlib import Path
import re
import subprocess
import hashlib
import importlib.util
import math
import shutil
import sys

ROOT = Path(__file__).resolve().parents[1]
LIBRARY = ROOT / 'config/lib'
NAMES = {
    'Těleso': 'Body', 'Skica': 'Sketch', 'Vytažení': 'Extrude',
    'Tažení': 'Extrude', 'Sražení': 'Chamfer', 'Zaoblení': 'Fillet',
    'Otvor': 'Hole', 'Závit': 'Thread', 'Vnější závit': 'External thread',
    'Pole': 'Pattern', '2D tažení': '2D sweep',
    'Plochy z tělesa': 'Surfaces from solid', 'Pojistný otvor': 'Locking hole',
}
# automatic_name records the generator's previous default, not the current Tree
# label. Native rename intentionally retains it so a later edit preserves the
# explicit authored English name instead of replacing it with a UI-language name.
JSON_NAME = re.compile(r'("name"\s*:\s*)("(?:[^"\\]|\\.)*")')


def english(name):
    for source, target in NAMES.items():
        if name == source:
            return target
        if name.startswith(source + ' ') and name[len(source) + 1:].isdigit():
            return target + name[len(source):]
    return name


def translated(data):
    # Audit only. Never write this text replacement as a native document: doing
    # so bypasses native history-boundary signatures and invalidates caches.
    section = ''
    edits = collections.Counter()
    output = []
    def replace(match):
        old = json.loads(match[2])
        new = english(old)
        if old == new:
            return match[0]
        edits[(old, new)] += 1
        return match[1] + json.dumps(new, ensure_ascii=False)
    for line in data.decode('utf-8-sig').splitlines(keepends=True):
        if line.startswith('['):
            section = line.strip()[1:-1]
        key, separator, value = line.partition('=')
        if separator:
            if section.startswith(('Container.', 'Entity.')) and key == 'name':
                old = value.rstrip('\r\n')
                new = english(old)
                if new != old:
                    edits[(old, new)] += 1
                    line = key + separator + new + value[len(old):]
            elif ((section.startswith('Container.') and key == 'param.cpp_history')
                  or (section.startswith('Entity.') and key == 'param.feature')
                  or (section.startswith('Sketch.') and key == 'data')
                  or (section == 'Document' and key in ('body_history', 'sections'))):
                changed = JSON_NAME.sub(replace, value)
                # The operation is deliberately limited to JSON name tokens.
                if changed != value:
                    def without_names(obj):
                        if isinstance(obj, dict):
                            return {k: without_names(v) for k, v in obj.items()
                                    if k not in ('name', 'automatic_name')}
                        if isinstance(obj, list):
                            return [without_names(v) for v in obj]
                        return obj
                    if without_names(json.loads(changed)) != without_names(json.loads(value)):
                        raise RuntimeError('A non-name JSON value changed')
                    line = key + separator + changed
        output.append(line)
    prefix = b'\xef\xbb\xbf' if data.startswith(b'\xef\xbb\xbf') else b''
    return prefix + ''.join(output).encode('utf-8'), edits


def definition(data):
    """Compare authored input, excluding derived caches and permitted names."""
    result = {}
    section = ''
    def unnamed(value):
        if isinstance(value, dict):
            return {k: unnamed(v) for k, v in value.items() if k not in ('name', 'automatic_name')}
        if isinstance(value, list):
            return [unnamed(v) for v in value]
        return value
    for line in data.decode('utf-8-sig').splitlines():
        if line.startswith('['):
            section = line[1:-1]
            continue
        key, separator, value = line.partition('=')
        if not separator or section == 'CachedBodies' or (section == 'Document' and key == 'calculated_definition'):
            continue
        authored = section.startswith(('Container.', 'Entity.', 'Sketch.')) or (section == 'Document' and key in ('body_history', 'sections'))
        if authored and key == 'name':
            continue
        try:
            parsed = json.loads(value)
            value = unnamed(parsed) if authored else parsed
        except (ValueError, TypeError):
            pass
        result[(section, key)] = value
    # Current native writers spell out this optional unset default.
    result.setdefault(('Document', 'bending_tool_default'), None)
    return result


def native_stage(cli, source, destination, evidence):
    spec = importlib.util.spec_from_file_location('factory_native', ROOT / 'tools/generate-fastener-library.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, destination)
    original = source.read_bytes()
    native = module.Native(cli, evidence)
    types = {'body': 'part-body', 'body-boolean': 'part-body-boolean',
             'history-container': 'part-container', 'sketch': 'part-sketch',
             'section': 'document-section', 'construction': 'part-construction'}
    def renameable(row):
        return row['type'] in types
    def tree():
        value = native.run('tree')
        if value['truncated']:
            raise RuntimeError('Native Tree is truncated')
        return value['items']
    def references():
        values = []
        offset = 0
        while True:
            page = native.run('reference.list', offset=offset, limit=1000)
            values.extend(page['items'])
            offset += len(page['items'])
            if offset >= page['total']:
                return values
            if not page['items']:
                raise RuntimeError('Reference pagination did not advance')
    def physical():
        return native.run('document.relations.get')['model_values']
    def compare_physical(expected):
        actual = physical()
        if actual.keys() != expected.keys() or any(not math.isclose(actual[k], v, rel_tol=1e-9, abs_tol=1e-9) for k, v in expected.items()):
            raise RuntimeError(f'Native physical values changed: {expected} -> {actual}')
    resolved_planes = []
    def same_definition(a, b, path=()):
        if a == b:
            return True
        # Native reference resolution can choose another orthonormal frame on
        # the same Thread start plane. The reference stores no UV coordinates:
        # require the same oriented plane equation, identity and all other data.
        if path[-2:] == ('start', 'surface') or (path[-1:] == ('surface',) and
                len(path) == 2 and path[0][1] == 'param.start'):
            if isinstance(a, dict) and isinstance(b, dict) and a.get('kind') == b.get('kind') == 0:
                ignored = {'origin', 'radial'}
                if {k: v for k, v in a.items() if k not in ignored} != {k: v for k, v in b.items() if k not in ignored}:
                    return False
                normal = a['axis']
                dot = lambda u, v: sum(x*y for x, y in zip(u, v))
                if abs(dot(normal, normal)-1) > 1e-10 or abs(dot(normal, [x-y for x, y in zip(a['origin'], b['origin'])])) > 1e-10:
                    return False
                if any(abs(dot(v['radial'], v['radial'])-1) > 1e-10 or abs(dot(normal, v['radial'])) > 1e-10 for v in (a, b)):
                    return False
                resolved_planes.append(str(path))
                return True
        if isinstance(a, dict) and isinstance(b, dict) and a.keys() == b.keys():
            return all(same_definition(a[k], b[k], path+(k,)) for k in a)
        if isinstance(a, list) and isinstance(b, list) and len(a) == len(b):
            return all(same_definition(x, y, path+(i,)) for i, (x, y) in enumerate(zip(a, b)))
        return False
    try:
        native.run('open', path=str(destination.resolve()))
        before_tree, before_references, before_physical = tree(), references(), physical()
        expected = {(row['type'], row['id']): english(row['label']) if renameable(row) else row['label'] for row in before_tree}
        changed = 0
        for row in before_tree:
            if not renameable(row) or english(row['label']) == row['label']:
                continue
            native.run('tree.rename', kind=types[row['type']], object=row['id'], name=english(row['label']))
            changed += 1
        compare_physical(before_physical)
        if references() != before_references:
            raise RuntimeError('Native rename changed exact reference identities')
        native.run('save')
        if not same_definition(definition(original), definition(destination.read_bytes())):
            raise RuntimeError('Native rename/regeneration changed a non-name authored definition')
        def cached_packet(data):
            section = ''
            for line in data.decode('utf-8-sig').splitlines():
                if line.startswith('['):
                    section = line[1:-1]
                elif section == 'CachedBodies' and line.startswith('data='):
                    return json.loads(line[5:])
            raise RuntimeError('Native Part has no calculated packet')
        if cached_packet(destination.read_bytes()) != cached_packet(original):
            raise RuntimeError('Native rename changed the persisted calculated packet')
        native.run('close')
        native.run('open', path=str(destination.resolve()))
        actual = {(row['type'], row['id']): row['label'] for row in tree()}
        if any(actual.get(key) != value for key, value in expected.items() if key[0] in types):
            raise RuntimeError('Native reopen changed renamed Tree objects')
        if references() != before_references:
            raise RuntimeError('Native reopen changed exact reference identities')
        compare_physical(before_physical)
        native.run('regenerate')
        renamed_regenerated_references, renamed_regenerated_physical = references(), physical()
        native.run('close', discard=True)
        native.run('open', path=str(source.resolve()))
        native.run('regenerate')
        baseline_regenerated_references = references()
        if renamed_regenerated_references != baseline_regenerated_references:
            raise RuntimeError('Renaming changed regeneration reference identities relative to the unrenamed source')
        compare_physical(renamed_regenerated_physical)
        compare_physical(before_physical)
        native.run('close', discard=True)
        return {'native_tree_renames': changed, 'source_sha256': hashlib.sha256(original).hexdigest(),
                'staged_sha256': hashlib.sha256(destination.read_bytes()).hexdigest(),
                'physical_values': before_physical, 'references': len(before_references),
                'regeneration_references': len(baseline_regenerated_references),
                'existing_regeneration_reference_difference': before_references != baseline_regenerated_references,
                'equivalent_resolved_start_planes': resolved_planes,
                'persisted_geometry_unchanged': True, 'verified': True}
    finally:
        failed = sys.exc_info()[0] is not None
        try:
            native.close()
        except Exception:
            if not failed:
                raise
        if source.read_bytes() != original:
            raise RuntimeError('Factory source was modified')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=Path, help='New isolated staging directory')
    parser.add_argument('--report', type=Path, required=True)
    parser.add_argument('--cli', type=Path, help='Current native command host, required for staging')
    parser.add_argument('--limit', type=int, help='Limit changed Parts for a native pilot')
    parser.add_argument('--select', default='*', help='Repository-relative glob for an isolated pilot')
    parser.add_argument('--keep-going', action='store_true', help='Record failures and continue auditing other Parts')
    args = parser.parse_args()
    if args.stage:
        if not args.cli:
            parser.error('--stage requires --cli; raw native text staging is forbidden')
        stage = args.stage.resolve()
        if stage == LIBRARY.resolve() or LIBRARY.resolve() in stage.parents:
            parser.error('Staging must be outside the factory library')
        stage.mkdir(parents=True, exist_ok=False)
    files = subprocess.check_output(['git', 'ls-files', '-z', 'config/lib/*.prtz'],
                                   cwd=ROOT).decode('utf-8').split('\0')
    result = {'checked': 0, 'changed': [], 'name_fields': 0, 'failed': 0}
    def save_report():
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    for relative in filter(None, files):
        source = ROOT / relative
        if not Path(relative).match(args.select):
            continue
        original = source.read_bytes()
        updated, edits = translated(original)
        result['checked'] += 1
        if not edits:
            if updated != original:
                raise RuntimeError(f'Unexpected byte change: {relative}')
            continue
        result['name_fields'] += sum(edits.values())
        result['changed'].append({'file': relative, 'names': [
            {'before': a, 'after': b, 'fields': count} for (a, b), count in edits.items()]})
        if args.stage:
            destination = stage / source.relative_to(LIBRARY)
            try:
                result['changed'][-1].update(native_stage(args.cli.resolve(), source, destination,
                    stage / '_evidence' / (source.stem[:32]+'-'+hashlib.sha256(relative.encode()).hexdigest()[:12])))
            except Exception as error:
                result['changed'][-1].update(verified=False, error=str(error))
                result['failed'] += 1
                save_report()
                if not args.keep_going:
                    raise
            save_report()
            print(json.dumps({'file': relative, 'verified': result['changed'][-1]['verified']}), flush=True)
        if args.limit and len(result['changed']) >= args.limit:
            break
    save_report()
    print(json.dumps({**result, 'changed': len(result['changed'])}))
    if result['failed']:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
