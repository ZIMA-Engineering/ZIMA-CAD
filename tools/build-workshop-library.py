"""Build original static workshop props with Blender 5, in millimetres."""
from math import cos, sin, pi, tau
from pathlib import Path
import sys
import bpy
import bmesh
from mathutils import Vector

dest = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
dest.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
mats = {}
steel, dark, rubber, gold = "b6bec7", "363e47", "1f2429", "ffa50b"


def material(colour):
    if colour not in mats:
        m = bpy.data.materials.new(name=colour)
        def linear(x):
            return x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4
        m.diffuse_color = [linear(v / 255) for v in bytes.fromhex(colour)] + [1]
        m.metallic = .72 if colour in (steel, "707987") else .05
        m.roughness = .33 if m.metallic > .5 else .58
        m.use_nodes = True
        shader = m.node_tree.nodes.get("Principled BSDF")
        shader.inputs["Base Color"].default_value = m.diffuse_color
        shader.inputs["Metallic"].default_value = m.metallic
        shader.inputs["Roughness"].default_value = m.roughness
        mats[colour] = m
    return mats[colour]


def mesh(name, verts, faces, colour, bevel=0):
    data = bpy.data.meshes.new(name)
    data.from_pydata([Vector(p) * .001 for p in verts], [], faces)
    bm = bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    if bevel:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=.001 * bevel, segments=2,
                        affect='EDGES', clamp_overlap=True)
    bmesh.ops.triangulate(bm, faces=list(bm.faces))
    bm.to_mesh(data)
    bm.free()
    data.update()
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    data.materials.append(material(colour))


def prism(name, outline, start, end, colour, bevel=0, axis=2):
    n = len(outline)
    p = [(u, v, h) if axis == 2 else ((u, h, v) if axis == 1 else (h, u, v))
         for h in (start, end) for u, v in outline]
    mesh(name, p, [list(range(n)), list(range(n, 2*n))] +
         [(i, (i+1) % n, n+(i+1) % n, n+i) for i in range(n)], colour, bevel)


def box(name, p, size, colour, bevel=0):
    x, y, z = p
    a, b, c = (i / 2 for i in size)
    prism(name, [(x-a,y-b), (x+a,y-b), (x+a,y+b), (x-a,y+b)], z-c, z+c, colour, bevel)


def turned(name, profile, colour, n=32, centre=(0,0,0), axis=(0,0,1), closed=False):
    a = Vector(axis).normalized()
    b = Vector((1,0,0)) if abs(a.x) < .9 else Vector((0,1,0))
    c = a.cross(b).normalized()
    b = c.cross(a)
    pts = [Vector(centre) + h*a + r*(cos(t*tau/n)*b + sin(t*tau/n)*c)
           for r, h in profile for t in range(n)]
    faces = []
    m = len(profile)
    for j in range(m if closed else m-1):
        for i in range(n):
            l, u, k = j*n, ((j+1) % m)*n, (i+1) % n
            faces.append((l+i,l+k,u+k,u+i))
    if not closed:
        faces.extend([list(range(n)), list(range((m-1)*n,m*n))])
    mesh(name, pts, faces, colour)


def rod(name, p, q, r, colour, n=16):
    v = Vector(q) - Vector(p)
    turned(name, [(r, 0), (r, v.length)], colour, n, p, v)


def band(name, r, z, t, colour):
    turned(name, [(r + t*cos(tau*i/10), z + t*sin(tau*i/10)) for i in range(10)],
           colour, 48, closed=True)


def stool():
    # A saddle-shaped moulded seat with a contrasting bumper and gas lift.
    turned("Seat", [(125,591),(161,601),(178,612),(180,622),(177,638),
                    (170,646),(152,650),(120,648),(70,639),(28,636)], rubber, 56)
    band("Edge piping", 178, 616, 3, "09aebb")
    turned("Seat pan", [(43,570),(114,586),(131,595),(122,600)], dark)
    turned("Lift", [(38,62),(42,71),(42,120),(32,133),(31,348),(33,358),(33,368)], dark)
    turned("Ram", [(23,356),(23,568),(42,571),(42,580)], steel)
    for z in [135,351,365]:
        band("Trim", 32, z, 2.2, "737d86")
    turned("Ring clamp", [(39,212),(40,217),(40,242),(39,246)], "687381")
    band("Foot rest", 195, 230, 10, steel)
    for i in range(5):
        a = i*tau/5
        def radial(r, z):
            return r*cos(a), r*sin(a), z
        rod("Spoke", radial(32,228), radial(194,228), 7, steel)
        rod("Leg", radial(24,93), radial(241,38), 20, dark)
        turned("Glide", [(23,0),(27,5),(26,16),(15,19),(15,42),(12,47)],
               rubber, 16, radial(241,0))
        rod("Foot cap", radial(241,39), radial(241,51), 16, "687381")
    rod("Lever", (50,0,581), (166,0,564), 5, steel)
    box("Paddle", (173,0,564), (66,38,15), rubber, 6)


def pallet():
    # The long axis is X. The deck sits on three stringers and nine blocks.
    pine, light, warm, end = "cb985d", "e5b678", "dbaa69", "b98450"
    for j, y in enumerate([-350,0,350]):
        w = 145 if not y else 100
        x = 600
        low, high = y-w/2, y+w/2
        corner = 18 if y else 0
        if corner:
            side = 1 if y > 0 else -1
            shape = [(-x, y-side*50), (x,y-side*50), (x,y+side*32),
                     (582,y+side*50), (-582,y+side*50), (-x,y+side*32)]
        else:
            shape = [(-x,low),(x,low),(x,high),(-x,high)]
        prism("Runner",shape,0,22,pine,2)
        for i, x in enumerate([-527.5,0,527.5]):
            if x and y:
                a, b = (1 if x > 0 else -1), (1 if y > 0 else -1)
                shape = [(x+u*a, y+v*b) for u,v in
                         [(-72.5,-50),(72.5,-50),(72.5,32),(54.5,50),(-72.5,50)]]
                prism("Corner block",shape,22,100,end,1)
            else:
                box("Block",(x,y,61),(145,w,78),end if i else pine,1)
    for x in [-527.5,0,527.5]:
        side = 1 if x >= 0 else -1
        verts = [(-72.5,-400),(54.5,-400),(72.5,-382),(72.5,382),(54.5,400),(-72.5,400)]
        if x:
            prism("Bearer",[(x+u*side,v) for u,v in verts],100,122,pine,1)
        else:
            box("Bearer",(x,0,111),(145,800,22),warm,1)
    for j,y in enumerate([-327.5,-163.75,0,163.75,327.5]):
        w = 100 if j % 2 else 145
        if abs(y) > 300:
            side = 1 if y > 0 else -1
            prism("Deck",[(x,y+v*side) for x,v in [(-600,-72.5),(600,-72.5),(600,54.5),
                  (582,72.5),(-582,72.5),(-600,54.5)]],122,144,light,1.3)
        else:
            box("Deck",(0,y,133),(1200,w,22),[warm,pine,light,warm,light][j],1.3)
        for x in [-527.5,0,527.5]:
            for dx,dy in [(-34,-21),(32,21)]:
                rod("Nail",(x+dx,y+dy,143),(x+dx,y+dy,144),4.3,"67594b",8)


def truck():
    # The forks occupy the two clear lanes of a centred Euro pallet.
    for y in [-185,185]:
        prism("Fork", [(-600,y-75),(491,y-75),(535,y-53),(550,y-27),(550,y+27),
                       (535,y+53),(491,y+75),(-600,y+75)],75,85,gold,2)
        for side in (-1,1):
            v = y + side*65
            prism("Channel", [(-600,76),(534,76),(509,55),(480,48),(285,48),
                  (251,39),(-600,39)],v-5,v+5,gold,2,1)
            rod("Axle plate",(308,v,39),(453,v,39),10,"707987")
            for x in [331,424]:
                rod("Pin",(x,v-7,39),(x,v+7,39),7,steel)
        for x in [331,424]:
            turned("Load roller",[(34,-53),(37,-49),(37,49),(34,53)],"b55a2f",
                   24,(x,y,37),(0,1,0))
            rod("Axle",(x,y-68,37),(x,y+68,37),12,steel)
    box("Cross beam",(-633,0,88),(66,520,96),gold,8)
    for side in (-1,1):
        p = side*201
        prism("Lift frame",[(-752,262),(-663,305),(-606,104),(-606,85),(-665,85)],
              p-32,p+32,gold,6,1)
        rod("Pivot",(-672,p-37,173),(-672,p+37,173),20,dark)
        rod("Pivot cap",(-672,p-38,173),(-672,p+38,173),12,steel)
        y = side*66
        turned("Steer wheel",[(86,-24),(90,-19),(90,19),(86,24)],rubber,32,(-848,y,90),(0,1,0))
        rod("Rim",(-848,y-26,90),(-848,y+26,90),62,"697683",28)
        rod("Bearing",(-848,y-30,90),(-848,y+30,90),29,"929da9")
        rod("Bolt",(-848,y-32,90),(-848,y+32,90),13,steel,6)
    box("Head",(-720,0,278),(120,454,76),gold,9)
    box("Saddle",(-768,0,288),(156,164,50),gold,7)
    box("Guard",(-620,0,182),(20,363,111),"e18b08",5)
    box("Label",(-610,0,188),(2,157,48),dark,1)
    for y in [-63,-43,-23,-3]:
        rod("Stripe",(-607,y,171),(-607,y+18,205),4,"ffd336")
    turned("Pump",[(30,80),(34,94),(34,135),(51,145),(51,232),(44,243),
                   (35,246),(35,298)],dark,24,(-848,0,0))
    rod("Plunger",(-848,0,230),(-848,0,310),24,steel)
    rod("Hinge",(-912,-56,235),(-912,56,235),24,dark)
    rod("Hinge pin",(-912,-59,235),(-912,59,235),13,steel)
    box("Pump link",(-880,0,212),(112,69,57),dark,8)
    rod("Tiller",(-913,0,238),(-987,0,928),20,dark,20)
    rod("Sleeve",(-970,0,775),(-987,0,932),25,rubber)
    for side in [-1,1]:
        pts=[(-987,0,910),(-990,side*103,969),(-994,side*127,1008),
             (-1003,side*127,1148),(-1005,side*114,1176),(-1006,side*87,1186),(-1006,0,1186)]
        for a,b in zip(pts,pts[1:]):
            rod("Handle",a,b,17,rubber)
            turned("Bend",[(17*cos(i*pi/8),17*sin(i*pi/8)) for i in range(-3,4)],rubber,12,b)
    rod("Release",(-994,63,986),(-1002,42,1103),9,"e97124")
    box("Release lever",(-1002,12,1103),(17,77,20),"e97124",6)


def bin_klt():
    blue, edge, shade = "1751ae", "2062c7", "123c86"
    box("Base",(0,0,28),(375,278,10),blue,3)
    for i in [-1,0,1]:
        for j in [-1,1]:
            box("Stacking foot",(i*123,j*68,12),(107,118,24),shade,4)
    for s in [-1,1]:
        box("Wall",(0,s*137,84),(369,7,111),blue,2)
        box("End",(s*182,0,84),(7,275,111),blue,2)
        for x in [-180,-145,-112,-80,-46,46,80,112,145,180]:
            box("Long rib",(x,s*143,77),(4,10,102),edge,1)
        for y in [-134,-101,-70,70,101,134]:
            box("End rib",(s*190,y,77),(12,4,102),edge,1)
        for z in [29,49,116,132,144]:
            w=8 if z in (29,132) else 4
            box("Rail",(0,s*142,z),(390,12,w),edge,1)
            box("End rail",(s*189,0,z),(15,286,w),edge,1)
        box("Label recess",(0,s*142,83),(90,6,58),shade,2)
        box("Label",(0,s*145,86),(82,2,43),"e9eef4",.7)
        for i in range(13):
            box("Barcode",(-30+i*3,s*146.25,85),(1+i%2,.6,19),dark)
        box("Hand recess",(s*186,0,98),(6,136,35),shade,2)
        box("Grip",(s*191,0,114),(14,135,13),edge,4)
        box("Rim",(0,s*141,141),(384,15,13),edge,3)
        box("Rim",(s*190,0,141),(16,287,13),edge,3)
        for t in [-1,1]:
            box("Corner",(s*187,t*137,82),(18,19,112),blue,4)


def export(name, build):
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete(use_global=False)
    build()
    bpy.ops.object.select_all(action='SELECT')
    bpy.context.view_layer.objects.active = bpy.context.selected_objects[0]
    bpy.ops.object.join()
    obj = bpy.context.active_object
    obj.name = name
    bpy.ops.export_scene.gltf(filepath=str(dest / (name + ".glb")), export_format='GLB',
                              use_selection=True, export_animations=False, export_yup=True)
    if "--preview" not in sys.argv:
        return
    scene = bpy.context.scene
    bpy.ops.object.camera_add()
    camera = bpy.context.object
    scene.camera = camera
    camera.data.type = 'ORTHO'
    mid = sum((Vector(v) for v in obj.bound_box), Vector())/8
    camera.location = mid + Vector((2.2,-3.3,2.1))
    camera.rotation_euler = (mid-camera.location).to_track_quat('-Z','Y').to_euler()
    camera.data.ortho_scale = max(obj.dimensions)*1.44
    scene.render.engine = 'BLENDER_WORKBENCH'
    shade = scene.display.shading
    shade.light = 'STUDIO'
    shade.color_type = 'MATERIAL'
    shade.show_cavity = True
    shade.cavity_type = 'BOTH'
    shade.show_object_outline = False
    scene.render.film_transparent = True
    scene.render.resolution_x = scene.render.resolution_y = 600
    scene.render.resolution_percentage = 100
    scene.render.filepath = str(dest / (name + ".png"))
    bpy.ops.render.render(write_still=True)


export("Stool-650", stool)
export("Euro-Pallet-1200x800", pallet)
export("Pallet-Truck-1150x520", truck)
export("R-KLT-4315", bin_klt)
