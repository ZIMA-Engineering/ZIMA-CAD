"""Send one unmodified Blender NURBS control net to the optional ZC STEP tool.

Run inside Blender in background mode. Everything after -- is supplied by the
caller. No input file is saved and no programs are selected by scene data.
"""
import json
import math
from pathlib import Path
import subprocess
import sys

import bpy


def control_net(scene):
    selected = [obj for obj in bpy.context.selected_objects if obj.type == 'SURFACE']
    if not selected:
        selected = [obj for obj in scene.objects if obj.type == 'SURFACE']
    if len(selected) != 1:
        raise ValueError('surface-selection')
    obj = selected[0]
    if obj.modifiers or obj.data.shape_keys or len(obj.data.splines) != 1:
        raise ValueError('modified-or-multiple-patches')
    if obj.data.bevel_depth or obj.data.extrude or obj.data.bevel_object:
        raise ValueError('profile')
    spline = obj.data.splines[0]
    if spline.type != 'NURBS' or spline.point_count_v < 2:
        raise ValueError('nurbs-surface')
    if spline.use_cyclic_u or spline.use_cyclic_v or spline.use_bezier_u or spline.use_bezier_v:
        raise ValueError('knot-mode')
    bpy.context.view_layer.update()
    world = obj.matrix_world.copy()
    scale = scene.unit_settings.scale_length * 1000.0
    if not math.isfinite(scale) or scale <= 0 or world.to_3x3().determinant() == 0:
        raise ValueError('units-or-transform')
    xyzw = []
    for point in spline.points:
        x, y, z, weight = point.co
        # Keep the authored single-precision inputs but accumulate in double
        # precision before scaling. Translation never acts on the weight.
        pos = [math.fsum((row[0]*x, row[1]*y, row[2]*z, row[3])) * scale for row in world[:3]]
        xyzw.append([*pos, weight])
    return {
        'schema': 'zc-blender-net/1',
        'u': [spline.point_count_u, spline.order_u, spline.use_endpoint_u],
        'v': [spline.point_count_v, spline.order_v, spline.use_endpoint_v],
        'xyzw_mm': xyzw,
    }


def export():
    helper, output, thickness = sys.argv[sys.argv.index('--') + 1:]
    program = Path(helper)
    destination = Path(output)
    if not program.is_absolute() or not program.is_file() or program.stem != 'zima-blender-nurbs':
        raise ValueError('absolute-helper-path')
    if not destination.is_absolute() or destination.exists():
        raise ValueError('new-absolute-step-path')
    payload = json.dumps(control_net(bpy.context.scene), allow_nan=False).encode('ascii')
    subprocess.run([str(program), str(destination), thickness], input=payload, check=True)


if __name__ == '__main__':
    export()
