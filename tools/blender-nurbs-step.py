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
    if len(obj.data.splines) != 1:
        raise ValueError('single-patch')
    return patch_net(scene, obj, obj.data.splines[0])


def patch_net(scene, obj, spline):
    if obj.modifiers or obj.data.shape_keys:
        raise ValueError('modified-or-multiple-patches')
    if obj.data.bevel_depth or obj.data.extrude or obj.data.bevel_object:
        raise ValueError('profile')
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


def scene_geometry():
    """Export visible source objects in world millimetres. Never facet a SURFACE."""
    scene = bpy.context.scene
    depsgraph = bpy.context.evaluated_depsgraph_get()
    scale = scene.unit_settings.scale_length * 1000.0
    if not math.isfinite(scale) or scale <= 0:
        raise ValueError('invalid-scale')
    objects = []
    remaining = 100000
    for obj in bpy.context.visible_objects:
        if obj.type in {'LIGHT', 'CAMERA', 'EMPTY'} and obj.instance_type == 'NONE':
            continue
        if obj.instance_type != 'NONE':
            raise ValueError('instances')
        if obj.type == 'SURFACE':
            patches = [patch_net(scene, obj, patch) for patch in obj.data.splines]
            if not patches:
                raise ValueError('empty-surface')
            objects.append({'patches': patches})
        elif obj.type == 'MESH':
            evaluated = obj.evaluated_get(depsgraph)
            mesh = evaluated.to_mesh()
            try:
                world = evaluated.matrix_world.copy()
                determinant = world.to_3x3().determinant()
                if not determinant or not mesh.polygons or len(mesh.vertices) > 300000:
                    raise ValueError('empty-or-singular-mesh')
                mesh.calc_loop_triangles()
                remaining -= len(mesh.loop_triangles)
                if remaining < 0:
                    raise ValueError('mesh-limit')
                def position(point):
                    x, y, z = point.co
                    return [math.fsum((r[0]*x, r[1]*y, r[2]*z, r[3])) * scale for r in world[:3]]
                triangles = [list(t.vertices) for t in mesh.loop_triangles]
                if determinant < 0:
                    for triangle in triangles:
                        triangle.reverse()
                objects.append({'vertices': [position(v) for v in mesh.vertices],
                                'triangles': triangles})
            finally:
                evaluated.to_mesh_clear()
        else:
            raise ValueError('unsupported-object-' + obj.type)
    if not objects:
        raise ValueError('empty-scene')
    return {'schema': 'zc-blender-scene/1', 'objects': objects}


def local_limits(bone):
    """Intersect supported local limits in the authored bone axes, in radians."""
    lower = [-math.pi] * 3
    upper = [math.pi] * 3
    enabled = False
    for i, axis in enumerate('xyz'):
        if getattr(bone, 'lock_ik_' + axis):
            lower[i] = upper[i] = 0.0
            enabled = True
        elif getattr(bone, 'use_ik_limit_' + axis):
            lower[i] = getattr(bone, 'ik_min_' + axis)
            upper[i] = getattr(bone, 'ik_max_' + axis)
            enabled = True
    for rule in bone.constraints:
        if rule.mute or not rule.enabled or rule.influence == 0:
            continue
        if (rule.type != 'LIMIT_ROTATION' or rule.owner_space != 'LOCAL'
                or rule.influence != 1.0 or rule.euler_order not in {'AUTO', 'XYZ'}
                or (rule.euler_order == 'AUTO' and bone.rotation_mode not in {'QUATERNION', 'XYZ', 'AXIS_ANGLE'})):
            print('ZC: unsupported constraint', bone.name, rule.type)
            continue
        for i, axis in enumerate('xyz'):
            if getattr(rule, 'use_limit_' + axis):
                lower[i] = max(lower[i], getattr(rule, 'min_' + axis))
                upper[i] = min(upper[i], getattr(rule, 'max_' + axis))
                enabled = True
    if any(a > b for a, b in zip(lower, upper)):
        raise ValueError('conflicting-limits')
    return (lower, upper) if enabled else None


def export_rig(rig, path):
    """Use Blender's rest bind matrices. Retain the evaluated local pose separately."""
    from mathutils import Quaternion
    import struct
    scene = bpy.context.scene
    bpy.context.view_layer.update()
    poses = {}
    for bone in rig.pose.bones:
        # Blender's glTF Y-up export cancels the joint basis rotation on the
        # right. Delta rotations are therefore already in bone-local XYZ.
        rest = bone.bone.matrix_local.copy()
        local = bone.matrix.copy()
        if bone.parent:
            rest = bone.parent.bone.matrix_local.inverted() @ rest
            local = bone.parent.matrix.inverted() @ local
        delta = rest.inverted() @ local
        if delta.translation.length > 1e-5 or any(abs(s-1) > 1e-5 for s in delta.to_scale()):
            raise ValueError('translated-or-scaled-bone')
        poses[bone.name] = (delta.to_quaternion(), local_limits(bone))
    eyes = any(obj.type == 'CAMERA' and obj.name == 'Eyes' and obj.parent == rig
               and obj.parent_type == 'BONE' for obj in bpy.context.visible_objects)
    result = bpy.ops.export_scene.gltf(
        filepath=str(path), export_format='GLB', use_visible=True, use_active_scene=True,
        export_cameras=eyes,
        export_skins=True, export_animations=False, export_yup=True, export_normals=True,
        export_rest_position_armature=True, export_def_bones=False, export_morph=False)
    if 'FINISHED' not in result or path.stat().st_size > 128 * 1024**2:
        raise ValueError('rig-export')
    content = path.read_bytes()
    length, kind = struct.unpack_from('<II', content, 12)
    root = json.loads(content[20:20+length])
    joints = {index for skin in root['skins'] for index in skin['joints']}
    if not joints or len(joints) > 1024:
        raise ValueError('missing-skin')
    for index in joints:
        node = root['nodes'][index]
        delta, limits = poses[node['name']]
        rest = node.get('rotation', [0, 0, 0, 1])
        q = Quaternion((rest[3], *rest[:3])) @ delta
        node['rotation'] = [q.x, q.y, q.z, q.w]
        if limits:
            node.setdefault('extras', {})['zcLocalXYZ'] = [rest, *limits]
    scale = scene.unit_settings.scale_length
    if not math.isfinite(scale) or scale <= 0:
        raise ValueError('invalid-scale')
    if scale != 1:
        active = root['scenes'][root.get('scene', 0)]
        root['nodes'].append({'scale': [scale] * 3, 'children': active['nodes']})
        active['nodes'] = [len(root['nodes']) - 1]
    packet = json.dumps(root, allow_nan=False, separators=(',', ':')).encode('ascii')
    packet += b' ' * (-len(packet) % 4)
    tail = content[20+length:]
    path.write_bytes(struct.pack('<4sIIII', b'glTF', 2, 20+len(packet)+len(tail),
                                 len(packet), kind) + packet + tail)


def export_scene(source, output):
    # Start with factory settings. Explicitly disable scripts when loading, too.
    result = bpy.ops.wm.open_mainfile(filepath=source, load_ui=False, use_scripts=False)
    if 'FINISHED' not in result:
        raise ValueError('open-failed')
    rigs = [obj for obj in bpy.context.visible_objects if obj.type == 'ARMATURE']
    if rigs:
        if len(rigs) != 1 or any(obj.type not in {'MESH', 'ARMATURE', 'LIGHT', 'CAMERA', 'EMPTY'}
                                 or obj.instance_type != 'NONE' for obj in bpy.context.visible_objects):
            raise ValueError('unsupported-rig-scene')
        return export_rig(rigs[0], Path(output).with_suffix('.glb'))
    with Path(output).open('x', encoding='ascii') as stream:
        json.dump(scene_geometry(), stream, allow_nan=False, separators=(',', ':'))


def export():
    args = sys.argv[sys.argv.index('--') + 1:]
    if len(args) == 3 and args[0] == '--scene':
        return export_scene(args[1], args[2])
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
