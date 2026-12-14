"""Author original, clothed reference mannequins with Blender 5 in background mode.

Run blender --background --factory-startup --python tools/build-figure-library.py -- OUTPUT
to write the four self-contained GLBs into an empty output directory.
This is asset authoring only. The desktop application reads GLB in C++.
"""
from pathlib import Path
import math
import sys
import bpy
from mathutils import Vector

OUT = Path(sys.argv[sys.argv.index('--') + 1])
OUT.mkdir(parents=True, exist_ok=True)
TAU = 2 * math.pi


def build(name, height, young, female, jacket, trim, hair, skin):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.scale_length = 1.0
    armature = bpy.data.armatures.new('Skeleton')
    rig = bpy.data.objects.new(name, armature)
    scene.collection.objects.link(rig)
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode='EDIT')
    # Normalized height, Z up, looking along -Y. Limb lengths differ by age.
    head = .169 if young else .134
    jaw = 1 - head
    shoulder = jaw - .056
    hip = .475 if young else .515
    chest = hip + (shoulder - hip) * .63
    knee = .269 if young else .288
    width = (.104 if female else .115) if not young else .105
    elbow = shoulder - (.135 if young else .149)
    wrist = elbow - (.133 if young else .142)
    ankle = .052

    def bone(label, a, b, parent=None):
        obj = armature.edit_bones.new(label)
        obj.head = Vector(a) * height
        obj.tail = Vector(b) * height
        if parent:
            obj.parent = armature.edit_bones[parent]

    bone('Hips', (0, 0, hip), (0, 0, hip+.056))
    bone('Spine', (0, 0, hip+.056), (0, 0, chest), 'Hips')
    bone('Chest', (0, 0, chest), (0, 0, shoulder+.016), 'Spine')
    bone('Neck', (0, 0, shoulder+.016), (0, 0, jaw+.012), 'Chest')
    bone('Head', (0, 0, jaw+.012), (0, 0, 1), 'Neck')
    for s, suffix in [(1,'.L'), (-1,'.R')]:
        bone('UpperArm'+suffix, (s*width,0,shoulder), (s*(width+.063),.008,elbow), 'Chest')
        bone('Forearm'+suffix, (s*(width+.063),.008,elbow), (s*(width+.112),-.023,wrist), 'UpperArm'+suffix)
        bone('Hand'+suffix, (s*(width+.112),-.023,wrist), (s*(width+.14),-.038,wrist-.088), 'Forearm'+suffix)
        bone('Thigh'+suffix, (s*.052,0,hip), (s*.066,-.016,knee), 'Hips')
        bone('Shin'+suffix, (s*.066,-.016,knee), (s*.076,0,ankle), 'Thigh'+suffix)
        bone('Foot'+suffix, (s*.076,0,ankle), (s*.076,-.084,.019), 'Shin'+suffix)
    bpy.ops.object.mode_set(mode='OBJECT')

    colors = dict(jacket=jacket, trim=trim, hair=hair, skin=skin, shirt='f1eee1',
                  denim='314258' if not young else '3b5272', seam='25354a', shoe='243447',
                  sole='bac7cd', lips='a05043', eye='293246', white='fffcf4', metal='a7bbca')
    mats = {}
    for key, color in colors.items():
        mat = bpy.data.materials.new(key)
        mat.diffuse_color = [pow(int(color[i:i+2],16)/255,2.2) for i in [0,2,4]]+[1.]
        mat.roughness = .78
        mat.use_nodes = True
        shader = mat.node_tree.nodes.get('Principled BSDF')
        shader.inputs['Base Color'].default_value = mat.diffuse_color
        shader.inputs['Roughness'].default_value = .78
        mats[key] = mat
    verts, faces, weights, slots = [], [], [], []

    def blend(z, chain):
        for at, low, high, radius in chain:
            if z < at-radius:
                return {low:1.}
            if z <= at+radius:
                t = (z-at+radius)/(2*radius)
                t = t*t*(3-2*t)
                return {low:1-t, high:t}
        return {chain[-1][2]:1.}

    def vertex(x, y, z, binding):
        verts.append((x*height, y*height, z*height))
        weights.append({binding:1.} if isinstance(binding,str) else binding(z))
        return len(verts)-1

    def face(corners, label):
        faces.append(corners)
        slots.append(label)

    def shell(rings, label, binding, n=20, power=1.):
        # Each ring is z, center x/y, radii x/y. End caps are small triangle fans.
        start = len(verts)
        for z, x, y, rx, ry in rings:
            for j in range(n):
                u, v = math.cos(j*TAU/n), math.sin(j*TAU/n)
                vertex(x+rx*math.copysign(abs(u)**power,u), y+ry*math.copysign(abs(v)**power,v), z, binding)
        for k in range(len(rings)-1):
            for j in range(n):
                a = start+k*n+j
                b = start+k*n+(j+1)%n
                face((a,b,b+n,a+n),label)
        for k in (0,len(rings)-1):
            z,x,y,_,_ = rings[k]
            center = vertex(x,y,z,binding)
            for j in range(n):
                a = start+k*n+j
                b = start+k*n+(j+1)%n
                face((center,a,b) if k else (center,b,a),label)

    def oval(x,y,z,rx,ry,rz,label,binding,n=16):
        rings=[]
        for i in range(-4,5):
            phi=i*math.pi/8.2
            rings.append((z+rz*math.sin(phi), x, y, rx*math.cos(phi), ry*math.cos(phi)))
        shell(rings,label,binding,n)

    torso = lambda z:blend(z,[(hip+.055,'Hips','Spine',.04),(chest,'Spine','Chest',.048)])
    waist=hip+.054
    shell([(hip-.04,0,0,.063,.042),(hip-.025,0,0,.092,.057),(hip+.018,0,.004,.098,.064),
           (waist+.015,0,0,.084,.056)],'denim',torso,28,.87)
    body = [(hip+.009,.092,.061),(hip+.019,.100,.067),(hip+.048,.098,.067),
            (waist+.025,.094,.065),(chest-.02,width-.008,.069),(chest+.026,width+.001,.071),
            (shoulder-.034,width+.006,.069),(shoulder-.005,width+.008,.060),
            (shoulder+.013,width-.004,.052),(shoulder+.027,.063,.041),(shoulder+.031,.036,.034)]
    shell([(z,0,0,w,d) for z,w,d in body],'jacket',torso,32,.87)
    shell([(z,0,-d-.0004,.0022,.0014) for z,w,d in body],'trim',torso,8)
    shell([(hip+.011,0,0,.095,.063),(hip+.014,0,0,.099,.066),(hip+.024,0,0,.101,.068)],
          'trim',torso,32,.87)
    # Collar, zipper pull and small two-tone chest badge.
    shell([(shoulder+.012,0,0,.047,.046),(shoulder+.026,0,0,.042,.042),
           (shoulder+.04,0,0,.039,.037)],'trim','Chest',24)
    oval(0,-.061,shoulder-.003,.004,.003,.011,'metal','Chest')
    shell([(shoulder-.062,.052,-.066,.018,.002),(shoulder-.053,.052,-.066,.018,.002)],'shirt','Chest',12,.46)
    shell([(shoulder-.063,.052,-.067,.018,.002),(shoulder-.060,.052,-.067,.018,.002)],'trim','Chest',12,.46)
    shell([(shoulder+.02,0,0,.035,.035),(jaw+.023,0,0,.029,.03)],'skin','Neck')
    for s,suf in [(1,'.L'),(-1,'.R')]:
        legs=lambda z:blend(z,[(ankle,'Foot'+suf,'Shin'+suf,.024),
                               (knee,'Shin'+suf,'Thigh'+suf,.04),(hip,'Thigh'+suf,'Hips',.04)])
        leg=[(.043,.076,0,.032,.039),(.06,.076,0,.035,.042),(.077,.075,0,.032,.039),
             (knee*.6,.071,.003,.035,.044),(knee-.056,.069,-.001,.041,.046),
             (knee-.025,.067,-.012,.04,.044),(knee,.066,-.016,.039,.044),
             (knee+.025,.065,-.013,.041,.046),(knee+.06,.061,-.008,.044,.052),
             (hip-.08,.055,0,.049,.056),(hip-.034,.052,0,.051,.06),(hip+.016,.05,0,.049,.058)]
        shell([(z,s*x,y,rx,ry) for z,x,y,rx,ry in leg],'denim',legs,24,.87)
        shell([(.055,s*.076,0,.036,.043),(.064,s*.076,0,.036,.043)],'seam',legs,20,.89)
        def boot(rows,label):
            shell([(z,s*.076,y,rx,ry) for z,y,rx,ry in rows],label,'Foot'+suf,24,.75)
        boot([(0,-.032,.034,.07),(.005,-.032,.037,.075),(.013,-.032,.037,.075)],'sole')
        boot([(.011,-.032,.037,.075),(.024,-.034,.036,.072),(.034,-.025,.034,.062),
              (.052,-.006,.032,.042),(.065,0,.03,.035)],'shoe')
        for k in range(3):
            oval(s*.076,-.071+k*.009,.036+k*.004,.02,.002,.0016,'sole','Foot'+suf,12)
        arms=lambda z:blend(z,[(wrist,'Hand'+suf,'Forearm'+suf,.018),
                                (elbow,'Forearm'+suf,'UpperArm'+suf,.036),
                                (shoulder+.007,'UpperArm'+suf,'Chest',.037)])
        sleeve=[(wrist,.112,-.023,.022),(wrist+.024,.106,-.019,.025),
                (elbow-.065,.086,-.005,.03),(elbow-.033,.075,.002,.032),
                (elbow,.063,.008,.031),(elbow+.033,.05,.006,.034),
                (shoulder-.067,.029,.001,.038),(shoulder-.024,.01,0,.043),
                (shoulder-.002,0,0,.04),(shoulder+.015,-.009,0,.031),(shoulder+.022,-.019,0,.019)]
        shell([(z,s*(width+x),y,r,r*1.12) for z,x,y,r in sleeve],'jacket',arms,20)
        shell([(wrist-.002,s*(width+.112),-.023,.023,.026),
               (wrist+.016,s*(width+.109),-.02,.025,.028)],'trim',arms)
        hand='Hand'+suf
        x=width+.12
        shell([(wrist-.056,s*(x+.007),-.035,.012,.022),(wrist-.035,s*x,-.031,.018,.026),
               (wrist-.015,s*(x-.004),-.027,.018,.02),(wrist+.003,s*(x-.009),-.022,.016,.018)],'skin',hand)
        for k in range(4):
            y=-.052+.011*k
            length=[.029,.035,.032,.026][k]
            shell([(wrist-.049-length,s*(x+.008),y-.003,.004,.004),
                   (wrist-.042-length,s*(x+.012),y,.006,.0053),
                   (wrist-.047,s*(x+.008),y,.007,.006)],'skin',hand,10)
        oval(s*(x-.009),-.052,wrist-.038,.008,.011,.021,'skin',hand)

    # A softly tapered face, separate eyes, nose, ears and hair.
    face_rings = [(.0,.11,.14,-.143),(.045,.209,.211,-.100),(.13,.272,.290,-.055),
                  (.275,.326,.355,-.025),(.43,.354,.391,-.002),(.56,.36,.404,.013),
                  (.70,.346,.392,.023),(.82,.31,.353,.023),(.91,.22,.262,.015),(.955,.06,.12,0)]
    shell([(jaw+t*head,0,cy*head,rx*head,ry*head) for t,rx,ry,cy in face_rings],'skin','Head',32)
    def detail(x,y,z,rx,ry,rz,key):
        oval(head*x,head*y,jaw+head*z,head*rx,head*ry,head*rz,key,'Head')
    for s in (-1,1):
        detail(.35*s,.005,.402,.067,.067,.109,'skin')
        detail(.144*s,-.355,.449,.065,.016,.034,'white')
        detail(.143*s,-.371,.448,.029,.013,.034,'eye')
        detail(.143*s-.009,-.384,.458,.008,.004,.008,'white')
        detail(.142*s,-.367,.527,.082,.014,.016,'hair')
        detail(.315*s,.047,.622,.058,.24,.155,'hair')
    detail(0,-.39,.38,.04,.039,.096,'skin')
    detail(0,-.417,.315,.054,.041,.039,'skin')
    for k in range(-4,5):
        detail(k*.021,-.367-.009*(1-(k/4)**2),.204+.013*(k/4)**2,.018,.018,.009,'lips')
    detail(0,.134,.62,.365,.326,.35,'hair')
    detail(0,.018,.792,.36,.421,.21,'hair')
    detail(-.118,-.235,.76,.213,.186,.155,'hair')
    detail(.185,-.218,.742,.16,.154,.118,'hair')
    if female:
        detail(0,.226,.414,.322,.218,.268,'hair')
        if young:
            for s in (-1,1):
                detail(.336*s,.197,.49,.11,.104,.09,'trim')
                detail(.44*s,.246,.382,.123,.16,.222,'hair')
        else:
            for s in (-1,1):
                detail(.336*s,.156,.443,.097,.225,.343,'hair')
                detail(.33*s,.148,.255,.084,.173,.155,'hair')
            detail(-.268,-.211,.645,.084,.135,.172,'hair')
            detail(0,.406,.662,.135,.16,.14,'trim')
            detail(0,.503,.447,.177,.142,.3,'hair')

    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(verts,[],faces)
    mesh.update()
    obj=bpy.data.objects.new(name+' • skin',mesh)
    scene.collection.objects.link(obj)
    for m in mats.values():
        mesh.materials.append(m)
    indexes = {key:i for i,key in enumerate(mats)}
    for poly,label in zip(mesh.polygons,slots):
        poly.material_index=indexes[label]
        poly.use_smooth=True
    groups={b.name:obj.vertex_groups.new(name=b.name) for b in armature.bones}
    for i,binding in enumerate(weights):
        for label, weight in binding.items():
            if weight>0:
                groups[label].add([i],weight,'REPLACE')
    obj.parent=rig
    modifier=obj.modifiers.new('Pose','ARMATURE')
    modifier.object=rig
    out=OUT/(name+'.glb')
    if out.exists():
        raise FileExistsError(out)
    result=bpy.ops.export_scene.gltf(filepath=str(out), export_format='GLB', export_skins=True,
                                     export_animations=False, export_yup=True, export_normals=True)
    assert 'FINISHED' in result and out.stat().st_size>10000
    print(name,len(verts),len(faces),len(groups))


build('Man-1800', 1.80, False, False, '3478a8','173652','342620','bd825c')
build('Woman-1680', 1.68, False, True, '17847e','095258','512f27','e4ad85')
build('Boy-1360', 1.36, True, False, 'e89038','97402b','452f22','ce9065')
build('Girl-1260', 1.26, True, True, '9562ae','552e71','7d412b','e9b18a')
