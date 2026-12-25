"""Verify native stock parameter edits, constrained dragging and durable axes.

Run against isolated candidates. Originals remain read-only. This is native
verification; actual GUI mouse interactions are a separate publication gate.
"""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('stock', ROOT/'tools/generate-stock-section-library.py')
stock = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stock)


def point(native, ids, identity):
    entity = native.run('sketch.entity.get', sketch=ids['sketch'], entity=identity)['entity']
    return entity['x'], entity['y']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--cli', type=Path, default=ROOT/'build/cpp-windows-release/command-audit-runtime/zima-cad-cli.exe')
    args = parser.parse_args()
    stage, output = args.stage.resolve(), args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    results = []
    for row in json.loads((stage/'manifest.json').read_text(encoding='utf-8')):
        source, ids = stage/row['filename'], row['identities']
        source_hash = hashlib.sha256(source.read_bytes()).hexdigest()
        native = stock.angles.api.Native(args.cli.resolve(), output/'evidence'/source.stem, keep_going=True)
        rejected = False
        try:
            native.run('open', path=str(source))
            baseline = stock.verify(native, row, ids)
            axes = baseline['axes']
            relations = native.run('document.relations.get')['relations']
            edits = [dict(row, L=250), dict(row, L=1250)]
            for key in stock.FAMILY_PARAMETERS[row['family']]:
                if key == 'L':
                    continue
                for direction in (1, -1):
                    edits.append(dict(row, **{key: row[key]+direction*min(.1, row[key]*.01)}))
            edits.append(row)
            for changed in edits:
                stock.angles.api.extent(native, ids['feature'], 0, changed['L']-row['L']/2)
                stock.set_parameters(native, changed)
                native.run('regenerate')
                assert stock.verify(native, changed, ids)['axes'] == axes
            native.run('undo')
            native.run('redo')
            assert stock.verify(native, row, ids) == baseline
            # Move one authored point along an unconstrained coordinate. The
            # ordinary unlocked driving dimensions must follow the actual drag.
            identity = next(p for p in ids['points'] if any(abs(v) > 1e-8 for v in point(native, ids, p)))
            original = point(native, ids, identity)
            coordinate = next(i for i, v in enumerate(original) if abs(v) > 1e-8)
            for delta in (.05, -.05, .025):
                desired = list(original)
                desired[coordinate] += delta
                native.run('sketch.point.move', sketch=ids['sketch'], point=identity, position=desired)
                actual = point(native, ids, identity)
                assert all(abs(a-b) < 1e-7 for a, b in zip(actual, desired)), (actual, desired)
            native.run('regenerate')
            assert stock.verify(native, row, ids) == baseline
            native.run('document.relations.set', relations='')
            for dimension, _ in ids['dimensions']:
                native.run('sketch.dimension.set', sketch=ids['sketch'], dimension=dimension, locked=True)
            before = native.run('documents')
            try:
                native.run('sketch.point.move', sketch=ids['sketch'], point=identity, position=desired)
            except RuntimeError as error:
                assert 'constrained_geometry' in str(error), error
                rejected = True
            else:
                raise AssertionError('Locked section point moved')
            assert native.run('documents') == before
            assert all(abs(a-b) < 1e-8 for a, b in zip(point(native, ids, identity), original))
            for dimension, _ in ids['dimensions']:
                native.run('sketch.dimension.set', sketch=ids['sketch'], dimension=dimension, locked=False)
            native.run('document.relations.set', relations=relations)
            native.run('regenerate')
            assert stock.verify(native, row, ids) == baseline
            native.run('save_as', path=str(output/source.name))
            # Save As writes an independent copy; the read-only source tab
            # intentionally retains its private unsaved editing history.
            native.run('close', discard=True)
            native.run('open', path=str(output/source.name))
            native.run('regenerate')
            assert stock.verify(native, row, ids) == baseline
            native.run('save')
            native.run('close')
        finally:
            try:
                native.close()
            except RuntimeError as error:
                if not rejected or str(error) != 'Native CLI exited with code 1':
                    raise
        assert hashlib.sha256(source.read_bytes()).hexdigest() == source_hash
        results.append(dict(filename=source.name, parameter_edits=len(edits),
            unlocked_drags=3, relation_restore=True, locked_drag_rejected=rejected,
            stable_axes=True, undo_redo=True, native_reopen=True, source_sha256=source_hash))
        (output/'verification.json').write_text(json.dumps(results, indent=2)+'\n', encoding='utf-8')
        print('Verified edits '+source.name, flush=True)


if __name__ == '__main__':
    main()
