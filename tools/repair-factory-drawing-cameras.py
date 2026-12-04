"""Stage and verify explicit factory Drawing camera repairs with the native tool.

This is an authoring tool, not a document-load migration. User files are never
enumerated. Installation requires a complete successful report and unchanged
source hashes; originals are backed up before replacement.
"""
import argparse
import configparser
import copy
import hashlib
import json
import math
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def payload(path):
    document = configparser.RawConfigParser()
    document.read(path, encoding='utf-8-sig')
    return json.loads(document['Document']['param.cpp_drawing'])


def verify_authored_content(source, repaired, report):
    before, after = payload(source), payload(repaired)
    assert before['document_id'] == after['document_id']
    assert len(before['sheets']) == len(after['sheets'])
    original_dimensions = {d['id']: copy.deepcopy(d) for s in before['sheets'] for d in s['dimensions']}
    saved_dimensions = {d['id']: d for s in after['sheets'] for d in s['dimensions']}
    old_views = {v['id']: v for s in before['sheets'] for v in s['views']}
    new_views = {v['id']: v for s in after['sheets'] for v in s['views']}
    def near(a, b):
        if isinstance(a, bool) or isinstance(b, bool):
            return a == b
        if isinstance(a, (int, float)) and isinstance(b, (int, float)):
            return math.isfinite(a) and math.isfinite(b) and abs(a-b) <= 1e-6
        if isinstance(a, dict) and isinstance(b, dict):
            return a.keys() == b.keys() and all(near(a[k], b[k]) for k in a)
        if isinstance(a, list) and isinstance(b, list):
            return len(a) == len(b) and all(near(x, y) for x, y in zip(a, b))
        return a == b
    rebindings = {}
    def reference_key(view_id, reference):
        return (view_id, json.dumps(reference, sort_keys=True))
    def saved_curve(document, view_id, reference):
        view = next(v for s in document['sheets'] for v in s['views'] if v['id'] == view_id)
        return next(c for c in document['measurement_sources'][view['measurement_source']]['curves']
                    if c['source'] == reference)
    for entry in report.get('exact_contour_rebindings', []):
        old, new = entry['before'], entry['after']
        assert old['owner'] == new['owner'] and old['instance_path'] == new['instance_path']
        old_face, old_side = old['key'].rsplit(':side:', 1)
        new_face, new_side = new['key'].rsplit(':side:', 1)
        assert old_face == new_face and {old_side, new_side} == {'1', '-1'}
        assert old_face.startswith(('drawing-contour:', 'drawing-cylinder-diameter:'))
        old_curve = saved_curve(before, entry['view_id'], old)
        new_curve = saved_curve(after, entry['view_id'], new)
        assert old_curve['line'] == new_curve['line']
        assert len(old_curve['points']) == len(new_curve['points']) >= 2
        if old_curve['line']:
            assert len(old_curve['points']) == 2
        else:
            a, b = old_curve['circle'], new_curve['circle']
            assert a and b and math.dist(a['center'], b['center']) <= 1e-7
            assert abs(a['radius']-b['radius']) <= 1e-7
            assert math.dist(a['normal'], b['normal']) <= 1e-10
            assert math.dist(a['radial'], b['radial']) <= 1e-10
        for actual, evidence in ((old_curve['points'], entry['old_points']),
                                 (new_curve['points'], entry['new_points'])):
            assert len(actual) == len(evidence)
            assert all(math.dist(a, b) <= 1e-7 for a, b in zip(actual, evidence))
        assert all(math.dist(a, b) <= 1e-7 for a, b in zip(old_curve['points'], new_curve['points']))
        key = reference_key(entry['view_id'], old)
        assert key not in rebindings or rebindings[key] == new
        rebindings[key] = new
    def rebind(reference, view_id):
        return rebindings.get(reference_key(view_id, reference), reference)
    for sheet in before['sheets']:
        for dimension in sheet['dimensions']:
            view_id = dimension['view_id']
            for attachment in dimension['attachments']:
                for field in ('reference', 'other_reference'):
                    attachment[field] = rebind(attachment[field], view_id)
            for field in ('parallel_reference', 'symmetry_axis'):
                if dimension.get(field) is not None:
                    dimension[field] = rebind(dimension[field], view_id)
        for balloon in sheet['balloons']:
            for field in ('reference', 'other_reference'):
                balloon['attachment'][field] = rebind(balloon['attachment'][field], balloon['view_id'])
    transports = {e['id']: e for e in report['dimension_layout_transports']}
    assert transports.keys() == original_dimensions.keys() == saved_dimensions.keys()
    for sheet in before['sheets']:
        for old in sheet['dimensions']:
            entry, new = transports[old['id']], saved_dimensions[old['id']]
            assert entry['before'] == original_dimensions[old['id']]
            assert entry['after'] == new, (source, old['id'], 'Saved layout differs from verified native result')
            a, b = old_views[old['view_id']]['camera'], new_views[old['view_id']]['camera']
            dot = lambda u, v: sum(x*y for x, y in zip(u, v))
            matrix = [dot(b['horizontal'], a['horizontal']), dot(b['horizontal'], a['vertical']),
                      dot(b['vertical'], a['horizontal']), dot(b['vertical'], a['vertical'])]
            assert near(matrix, entry['matrix'])
            determinant = matrix[0]*matrix[3]-matrix[1]*matrix[2]
            assert abs(abs(determinant)-1) <= 1e-8
            def mapped(point):
                return [matrix[0]*point[0]+matrix[1]*point[1],
                        matrix[2]*point[0]+matrix[3]*point[1], *point[2:]]
            def mapped_presentation(presentation):
                result = copy.deepcopy(presentation)
                for field in ('witness_first', 'witness_second', 'line_first', 'line_second', 'label', 'measurement_direction'):
                    if result[field] is not None:
                        result[field] = mapped(result[field])
                result['sweep'] *= determinant
                return result
            assert len(entry['before_presentations']) == len(entry['expected_presentations'])
            for index, (prior, expected) in enumerate(zip(entry['before_presentations'], entry['expected_presentations'])):
                assert near(mapped_presentation(prior), expected), (source, old['id'], 'Paper transform changed')
                actual = new['segments'][index]['last_presentation']
                # The physical support and complete paper presentation are
                # independently transformed from the original native result.
                for field in ('witness_first', 'witness_second', 'line_first', 'line_second', 'label',
                              'value', 'sweep', 'kind', 'prefix', 'suffix', 'text', 'arrows_reversed', 'radius_center_line_hidden'):
                    assert near(expected[field], actual[field]), (source, old['id'], field)
            if old['direction'] in (1, 2):
                axis = mapped([1, 0] if old['direction'] == 1 else [0, 1])
                assert new['direction'] == (1 if abs(axis[0]) > 1-1e-8 else 2)
                old['direction'] = new['direction']
            if old.get('chain_direction') is not None:
                assert near(mapped(old['chain_direction']), new['chain_direction'])
                old['chain_direction'] = new['chain_direction']
            assert len(old['segments']) == len(new['segments'])
            for index, (left, right) in enumerate(zip(old['segments'], new['segments'])):
                assert left['id'] == right['id']
                for field in ('line_offset', 'text_along', 'text_outward', 'radius_rotation_degrees'):
                    left['layout'][field] = right['layout'][field]
                if not entry['expected_presentations'] and left['last_presentation'] is not None:
                    assert near(mapped_presentation(left['last_presentation']), right['last_presentation'])
                left['last_presentation'] = right['last_presentation']
                for edit in left['witness_edits']:
                    edit['offset'] *= determinant
    annotations = 0
    for old_sheet, new_sheet in zip(before['sheets'], after['sheets']):
        # Camera regeneration owns view projections. Sheet anchoring, symbols,
        # title blocks, authored dimensions and text are not camera definitions.
        assert {k: v for k, v in old_sheet.items() if k != 'views'} == {
            k: v for k, v in new_sheet.items() if k != 'views'
        }, (source, old_sheet['id'], 'Sheet content changed')
        assert len(old_sheet['views']) == len(new_sheet['views'])
        for old_view, new_view in zip(old_sheet['views'], new_sheet['views']):
            for key in ('id', 'x', 'y', 'scale', 'source_document_id', 'parent_view_id',
                        'crop', 'breaks', 'display_style', 'hidden_edge_style'):
                assert old_view[key] == new_view[key], (source, old_view['id'], key)
            def identity(annotation):
                return json.dumps([annotation['kind'], annotation['source']], sort_keys=True)
            old_annotations = {identity(a): a for a in old_view['model_annotations']}
            new_annotations = {identity(a): a for a in new_view['model_annotations']}
            assert len(old_annotations) == len(old_view['model_annotations']), 'Duplicate annotation identity'
            assert old_annotations.keys() == new_annotations.keys(), (source, old_view['id'], 'Annotation identity changed')
            for key, old in old_annotations.items():
                new = new_annotations[key]
                for field in ('visible', 'dimension_kind', 'unresolved'):
                    assert old[field] == new[field], (source, key, field)
                assert abs(old['value']-new['value']) <= 1e-6, (source, key, 'Annotation value changed')
                annotations += 1
    return annotations


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--native', type=Path, default=ROOT/'build/cpp-windows-release/zima_refresh_start_templates.exe')
    parser.add_argument('--install', action='store_true')
    parser.add_argument('--limit', type=int, help='Verify an initial sample without allowing installation')
    args = parser.parse_args()
    native_sha = sha(args.native.resolve())
    stage = args.stage.resolve()
    assert stage.is_relative_to(ROOT/'build'), 'Stage must be inside the disposable repository build tree'
    manifest = stage/'manifest.json'
    if not manifest.exists():
        assert not args.install, 'No verified staging tree'
        tracked = subprocess.check_output(['git', 'ls-files', '-z', '--', 'config'], cwd=ROOT).decode().split('\0')
        native = [Path(name) for name in tracked if name and Path(name).suffix.endswith('z')]
        assert native and all(not name.as_posix().startswith('config/www/') for name in native)
        stage.mkdir(parents=True, exist_ok=True)
        hashes = {}
        for relative in native:
            source, target = ROOT/relative, stage/relative
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, target)
            hashes[relative.as_posix()] = sha(source)
            assert sha(target) == hashes[relative.as_posix()]
        drawings = [p.as_posix() for p in native if p.suffix == '.drwz' and
                    any(s['views'] for s in payload(ROOT/p)['sheets'])]
        manifest.write_text(json.dumps(dict(hashes=hashes, drawings=drawings), indent=2), encoding='utf-8')
    data = json.loads(manifest.read_text(encoding='utf-8'))
    assert all(sha(ROOT/name) == digest for name, digest in data['hashes'].items()), 'Factory sources changed since staging'
    if args.install:
        assert args.limit is None
        for name in data['drawings']:
            report = stage/'reports'/(name+'.json')
            result = json.loads(report.read_text(encoding='utf-8'))
            assert result['native_readback'] and result['repeated_regeneration'] and result['dimension_values_and_ids_preserved']
            assert result['verification_tool_sha256'] == native_sha
            assert result['output_sha256'] == sha(stage/name)
            verify_authored_content(ROOT/name, stage/name, result)
        backup = stage/'originals'
        assert not backup.exists(), 'This staging tree has already been installed'
        for name in data['drawings']:
            target = backup/name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(ROOT/name, target)
            assert sha(target) == data['hashes'][name]
        for name in data['drawings']:
            shutil.copy2(stage/name, ROOT/name)
            assert sha(ROOT/name) == sha(stage/name)
        print(f"Installed {len(data['drawings'])} verified factory Drawings; originals retained in {backup}")
        return
    drawings = data['drawings'][:args.limit] if args.limit else data['drawings']
    for index, name in enumerate(drawings):
        report = stage/'reports'/(name+'.json')
        if report.exists():
            result = json.loads(report.read_text(encoding='utf-8'))
            if result.get('output_sha256') == sha(stage/name) and result.get('verification_tool_sha256') == native_sha:
                verify_authored_content(ROOT/name, stage/name, result)
                continue
        report.parent.mkdir(parents=True, exist_ok=True)
        process = subprocess.run([str(args.native.resolve()), '--repair-drawing-cameras', str(ROOT/name),
                                  str(stage/name), str(report)], cwd=ROOT, capture_output=True, timeout=300)
        report.with_suffix('.log').write_bytes(process.stdout+process.stderr)
        assert process.returncode == 0, (name, process.returncode, process.stderr.decode(errors='replace')[-1500:])
        result = json.loads(report.read_text(encoding='utf-8'))
        result['preserved_model_annotations'] = verify_authored_content(ROOT/name, stage/name, result)
        result['sheet_content_preserved'] = True
        result['verification_tool_sha256'] = native_sha
        result['output_sha256'] = sha(stage/name)
        report.write_text(json.dumps(result, indent=2), encoding='utf-8')
        print(f"{index+1}/{len(drawings)} {name}", flush=True)
    assert all(sha(ROOT/name) == digest for name, digest in data['hashes'].items())
    print(f'Verified {len(drawings)} factory Drawings; no sources installed')


if __name__ == '__main__':
    main()
