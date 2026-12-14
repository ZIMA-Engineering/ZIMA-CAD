"""Blender background test of the control-net extractor and the optional OCCT bridge."""
import json
import math
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

import bpy

control_net = runpy.run_path(str(Path(__file__).with_name('blender-nurbs-step.py')))['control_net']
helper = Path(sys.argv[sys.argv.index('--') + 1])
assert helper.is_file() and helper.is_absolute()


def convert(net, output, thickness, expect_success=True):
    result = subprocess.run([str(helper), str(output), str(thickness)], capture_output=True,
                            input=json.dumps(net).encode('ascii'), timeout=45)
    if expect_success:
        assert result.returncode == 0, (result.stderr, result.stdout)
        assert output.read_bytes().startswith(b'ISO-10303-21;')
        return json.loads(result.stdout.splitlines()[-1])
    assert result.returncode != 0, result.stdout


def verify(tmp):
    # Test in a new scene, including the actual Blender spline evaluator.
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.scale_length = .1
    bpy.ops.surface.primitive_nurbs_surface_surface_add()
    obj = bpy.context.object
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.curve.select_all(action='SELECT')
    bpy.ops.curve.subdivide(number_cuts=1)
    bpy.ops.object.mode_set(mode='OBJECT')
    obj.location = (.4, .005, -.1)
    obj.rotation_euler = (.31, -.11, .26)
    obj.scale = (.7, 1.1, 1.6)
    patch = obj.data.splines[0]
    assert patch.point_count_u == patch.point_count_v == 7
    obj.data.resolution_u = obj.data.resolution_v = 3
    for i, point in enumerate(patch.points):
        u, v = i % 7, i // 7
        point.co = (.4*u, .25*v, .015*u*v + .003*u*u, 1. + (u+v) % 4 * .2)
    for name, end_u, end_v, order_u, order_v in [
        ('uniform', False, False, 4, 4),
        ('clamped', True, True, 4, 4),
        ('mixed', True, False, 3, 5),
        ('mixed2', False, True, 5, 3),
    ]:
        patch.use_endpoint_u = end_u
        patch.use_endpoint_v = end_v
        patch.order_u = order_u
        patch.order_v = order_v
        path = tmp / (name + '-plocha.step')
        net = control_net(scene)
        data = convert(net, path, 0)
        assert b'RATIONAL_B_SPLINE_SURFACE' in path.read_bytes()
        ev = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
        mesh = ev.to_mesh()
        verts = [tuple((ev.matrix_world @ p.co) * (1000*scene.unit_settings.scale_length))
                 for p in mesh.vertices]
        ev.to_mesh_clear()
        assert len(verts) == 21 * 21
        error = max(min(math.dist(sample, vertex) for vertex in verts)
                    for sample in data['samples_mm'])
        print(name, 'maximum sample error in mm', error, flush=True)
        assert error < .001
        before = path.read_bytes()
        convert(net, path, 0, False)
        assert path.read_bytes() == before
        if name == 'clamped':
            for t in (2, -2):
                info = convert(net, tmp / f'wall-{t}.step', t)
                assert abs(info['step_measure'] / (2 * data['area_mm2']) - 1) < .02
    invalid = tmp / 'invalid.step'
    net['xyzw_mm'][5][3] = 0
    convert(net, invalid, 0, False)
    assert not invalid.exists()
    patch.use_cyclic_u = True
    try:
        control_net(scene)
    except ValueError as exc:
        assert str(exc) == 'knot-mode'
    else:
        raise AssertionError('cyclic spline accepted')


with tempfile.TemporaryDirectory() as folder:
    verify(Path(folder))
    print('Blender surface bridge verification passed')
