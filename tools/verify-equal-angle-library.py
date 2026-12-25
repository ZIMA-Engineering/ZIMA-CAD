"""Check native angle parameter edits, constrained points and stable centroid axes.

Source files stay read-only; edited/reopened copies and all native command
receipts are written below the requested output directory.
"""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('angles', ROOT/'tools/generate-equal-angle-library.py')
angles = importlib.util.module_from_spec(spec)
spec.loader.exec_module(angles)


def points(native, values):
    a, t = values['a'], values['t']
    expected = {'2d91': (0, 0), '2d92': (0, a), '2d97': (a, 0),
                '2da8': (a, t), '2dab': (t, a), '2daf': (t, t)}
    for suffix, position in expected.items():
        value = native.run('sketch.entity.get', sketch=angles.SKETCH,
                           entity='01a247d6689572bda71c88e9c461'+suffix)['entity']
        assert abs(value['x']-position[0]) < 1e-8 and abs(value['y']-position[1]) < 1e-8, value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--cli', type=Path, default=ROOT/'build/cpp-windows-release/command-audit-runtime/zima-cad-cli.exe')
    args = parser.parse_args()
    stage, output = args.stage.resolve(), args.output.resolve()
    results = []
    for row in json.loads((stage/'manifest.json').read_text(encoding='utf-8')):
        source = stage/row['filename']
        digest = hashlib.sha256(source.read_bytes()).hexdigest()
        base = dict(a=row['a'], t=row['t'], r1=row['r1'], L=200)
        native = angles.api.Native(args.cli.resolve(), output/'evidence'/source.stem, keep_going=True)
        expected_rejection = False
        try:
            native.run('open', path=str(source))
            original_axes = angles.verify(native, base)['axes']
            points(native, base)
            # Repeated changes include each independent driving parameter,
            # both growth and shrinkage, and a return to the catalogue size.
            edits = [dict(base, L=250), dict(base, L=1250), dict(base, L=500),
                     dict(base, a=base['a']+1), dict(base, t=base['t']+.2),
                     dict(base, r1=base['r1']+.2), base]
            for values in edits:
                angles.api.extent(native, angles.FEATURE, 1, values['L']-base['L']/2)
                angles.parameters(native, values)
                native.run('regenerate')
                result = angles.verify(native, values)
                points(native, values)
                assert result['axes'] == original_axes
            native.run('undo')
            native.run('redo')
            assert angles.verify(native, base)['axes'] == original_axes
            points(native, base)
            # Unlocked dimensions are deliberately editable by dragging.
            # Relations restore the parameter-driven section on Regenerate.
            native.run('sketch.point.move', sketch=angles.SKETCH,
                       point='01a247d6689572bda71c88e9c4612d92', position=[1, base['a']+1])
            points(native, dict(base, a=base['a']+1))
            native.run('regenerate')
            points(native, base)
            assert angles.verify(native, base)['axes'] == original_axes
            # Locked dimensions are not Relation targets. Exercise that
            # separate Sketch state only on the private unsaved candidate.
            native.run('document.relations.set', relations='')
            for identity in ('01a247d6689572bda71c88e9c4612da7', '01a247d6689572bda71c88e9c4612dc0'):
                native.run('sketch.dimension.set', sketch=angles.SKETCH, dimension=identity, locked=True)
            before = native.run('documents')
            try:
                native.run('sketch.point.move', sketch=angles.SKETCH,
                           point='01a247d6689572bda71c88e9c4612d92', position=[1, base['a']+1])
            except RuntimeError as error:
                assert 'constrained_geometry' in str(error), error
                expected_rejection = True
            else:
                raise AssertionError('Fully constrained angle point moved')
            assert native.run('documents') == before
            points(native, base)
            for identity in ('01a247d6689572bda71c88e9c4612da7', '01a247d6689572bda71c88e9c4612dc0'):
                native.run('sketch.dimension.set', sketch=angles.SKETCH, dimension=identity, locked=False)
            native.run('document.relations.set', relations=angles.RELATIONS)
            native.run('regenerate')
            target = output/source.name
            native.run('save_as', path=str(target))
            native.run('close', discard=True)
            native.run('open', path=str(target))
            native.run('regenerate')
            assert angles.verify(native, base)['axes'] == original_axes
            points(native, base)
            native.run('save')
            native.run('close')
        finally:
            try:
                native.close()
            except RuntimeError as error:
                if not expected_rejection or str(error) != 'Native CLI exited with code 1':
                    raise
        assert hashlib.sha256(source.read_bytes()).hexdigest() == digest
        results.append(dict(filename=source.name, parameter_edits=len(edits),
                            centroid_axis_identity=True, locked_drag_rejected=True,
                            unlocked_drag_and_relation_restore=True,
                            undo_redo=True, native_reopen=True, source_sha256=digest))
        print('Verified edits '+source.name, flush=True)
    (output/'verification.json').write_text(json.dumps(results, indent=2)+'\n', encoding='utf-8')


if __name__ == '__main__':
    main()
