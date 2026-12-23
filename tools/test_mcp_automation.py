# SPDX-License-Identifier: GPL-3.0-or-later
"""Run from the repository root with the CLI executable as the first argument."""
from benchmark_mcp import Client, flange
import math, tempfile
from pathlib import Path

def split_faces():
    with tempfile.TemporaryDirectory() as d:
        c=Client(d)
        try:
            c.cmd("new",type="part",name="Sample")
            s=c.cmd("sketch.create",plane="XY",name="Profile")["sketch"]
            c.cmd("sketch.circle.create",sketch=s,center=[0,0],radius_mm=50)
            f=c.cmd("feature.create",sketch=s)
            s2=c.cmd("sketch.create",plane="XY",name="Slot")["sketch"]
            c.cmd("sketch.rectangle.create",sketch=s2,first=[-5,-70],second=[5,70])
            cut=c.cmd("feature.create",sketch=s2,combine="subtract")
            query=dict(type='plane',normal=[0,0,1])
            original=c.call('cad_topology',dict(query,boundary=0))['items'][0]['native_reference']
            assert original and original['owner']==f['container']
            def verify():
             result=c.call("cad_topology",dict(query,**original))
             assert result['total']==2 and result['ambiguous'],result
             a,b=result['items']
             assert a['native_reference']==b['native_reference']==original and a['fragment']!=b['fragment']
             assert a['centroid'][0]*b['centroid'][0]<0
             for row in (a,b):
              assert c.call("cad_topology",dict(fragment=row["fragment"]))["total"]==1
              assert abs(row["area_mm2"]-(2500*math.acos(0.1)-5*math.sqrt(2475)))<1e-5
             assert c.cmd('reference.get',**original)['owner']==f['container']
            verify()
            c.cmd("undo")
            assert c.call("cad_topology",query)["items"][0]["native_reference"]==original
            c.cmd("redo")
            verify()
            c.cmd("regenerate")
            verify()
            for h in (28,43,50):
             params=c.cmd('feature.get',container=f['container'])['parameters']
             params['sides'][0]['length']=h
             c.cmd('feature.set',container=f['container'],parameters=params)
             verify()
             assert all(abs(item['centroid'][2]-h)<1e-8 for item in c.call('cad_topology',query)['items'])
            c.cmd("save")
            c.close()
            c=Client(d)
            c.cmd("open",path=str(next(Path(d).rglob("*.prtz"))))
            verify()
            print("Two distinct fragments, one original after Undo/Redo, Regenerate and save/reopen")
        finally:
            c.close()

def geometry():
    with tempfile.TemporaryDirectory() as d:
        c=Client(d)
        try:
            c.cmd("new",type="part",name="Sample")
            s=c.cmd("sketch.create",plane="XY",name="Profile")["sketch"]
            c.cmd("sketch.circle.create",sketch=s,center=[0,0],radius_mm=50)
            f=c.cmd("feature.create",sketch=s)
            import base64
            p=c.call("cad_topology",dict(type="cylinder",diameter_mm=100,axis=[0,0,1],adjacent=True))
            assert p["total"]==1 and p["items"][0]["native_reference"] and p["items"][0]["edges"],p
            end=c.call("cad_topology",dict(type="plane",normal=[0,0,1],nearest=[0,0,60]))["items"]
            assert len(end)==1 and abs(end[0]["distance_mm"]-10)<1e-6
            edges=c.call("cad_topology",dict(kind="edge",type="circle"))
            assert edges["total"]==2 and edges["ambiguous"]
            assert c.call("cad_dependencies",dict(object=f['container']))["ancestors"]==[]
            view=c.rpc("tools/call",dict(name="cad_snapshot",arguments=dict(views=["ISO","TOP"],width=320,height=240)))
            assert len(view["content"])==3,view["content"][0]
            data=base64.b64decode(view["content"][1]["data"])
            assert data.startswith(b"\x89PNG") and len(data)>900
            edge=edges["items"][0]["native_reference"]
            edge.pop("kind")
            trial=c.call("cad_diagnose",dict(command="fillet.create",arguments=dict(routes=[dict(edges=[edge])],radius_mm=150),max_trials=6))
            assert not trial["committed"] and trial["trials"]<=6 and len(c.cmd("history.list")["items"])==1
            print("Explicit measurements, snapshot, dependencies and isolated fillet trials passed")
        finally:
            c.close()

def script_and_sweep():
    with tempfile.TemporaryDirectory() as d:
        c=Client(d)
        try:
            mathop=lambda *args:{"$math":list(args)}
            program=dict(functions={"hole":[
             {"set":"a","value":mathop("*","$i",math.pi/4)},
             {"command":"sketch.circle.create","arguments":dict(sketch="$profile.sketch",
              center=[mathop("*",32,mathop("cos","$a")),mathop("*",32,mathop("sin","$a"))],radius_mm=3)}]},
             commands=[
             {"command":"new","arguments":{"type":"part","name":"Flange"}},
             {"id":"profile","command":"sketch.create","arguments":dict(plane="XY",name="Profile")},
             {"command":"sketch.circle.create","arguments":dict(sketch="$profile.sketch",center=[0,0],radius_mm=50)},
             {"repeat":8,"index":"i","do":[{"call":"hole"}]},
             {"command":"feature.create","arguments":dict(sketch="$profile.sketch")},
             {"id":"faces","command":"cad_topology","arguments":dict(type="cylinder",diameter_mm=6)},
             {"assert":{"$compare":["==","$faces.total",8]}},
             {"if":True,"then":[{"assert":{"$at":[[False,True],1]}}]}],
             expect={"valid":True,"solid_count":1,"volume_mm3":math.pi*50*(2500-8*9),"volume_tolerance_mm3":0.001})
            assert not c.call("cad_script",dict(program,dry_run=True))["committed"] and not c.cmd("documents")
            assert c.call("cad_script",program)["committed"]
            before=c.call("cad_validate")
            for bad in [[{"repeat":9999,"do":[{"command":"save"}]}],[{"call":"loop"}],[{"assert":False}],[{"command":"save"}]]:
             assert not c.call("cad_script",dict(commands=bad,functions=dict(loop=[{"call":"loop"}])),True)["committed"]
             assert c.call("cad_validate")==before
            sweep=c.call("cad_parametric_test",dict(parameters={"parameter:side0_length":list(range(1,51))},limit=50,expect={"solid_count":1}))
            assert sweep["passed"]==50 and not sweep["committed"]
            for i,row in enumerate(sweep['cases'],start=1):
             assert row['stable_references'] and abs(row['volume_mm3']-math.pi*i*(2500-8*9))<1e-4
            assert c.call("cad_validate")==before
            assert c.call("cad_parametric_test",dict(parameters={"unknown":[1,2]}),True)["code"]=="unknown_dimension"
            print("Script, 8-hole flange, 50 variants and rollback passed",sweep["elapsed_ms"])
        finally:
            c.close()

def catalogue():
    with tempfile.TemporaryDirectory() as d:
        c=Client(d)
        try:
            bearing=c.call("cad_catalog",dict(kind="bearing",search="6205-2RS",bore_mm=25,outside_mm=52,width_mm=15))
            assert bearing["total"]==1 and bearing['items'][0]['instance']=='6205-2RS',bearing
            bolt=c.call("cad_catalog",dict(kind="fastener",search="ISO4018",thread_mm=10,length_mm=40))
            assert any("M10x040" in x["name"] for x in bolt["items"]),bolt
            material=c.call("cad_catalog",dict(kind="material",search="S235JR"))["items"][0]
            assert material["properties"]["YIELD_STRENGTH"]=="235"
            assert c.call("cad_catalog",dict(kind="bearing",bore_mm=99999))["total"]==0
            assert c.call("cad_help",dict(search="extrude",offset=0))['commands'][0]['name'].startswith("feature.")
            c.cmd("open",path=bearing["items"][0]["path"])
            assert c.call("cad_context",dict(detail="detailed"))["model"]["type"]=="part"
            assert c.call("cad_parametric_test",dict(instances=["6205-2RS"]))["passed"]==1
            print("Catalog, context, help and Family Table passed")
        finally:
            c.close()

def assembly():
    with tempfile.TemporaryDirectory() as d:
        c=Client(d)
        try:
            c.cmd("new",type="part",name="Sample")
            s=c.cmd("sketch.create",plane="XY",name="Profile")["sketch"]
            c.cmd("sketch.circle.create",sketch=s,center=[0,0],radius_mm=50)
            f=c.cmd("feature.create",sketch=s)
            c.cmd("save")
            src=next(Path(d).rglob("*.prtz"))
            assert c.call("cad_components",dict(collisions=True),True)["code"]=="assembly_required"
            volume=c.call("cad_validate")["volume_mm3"]
            c.cmd("new",type="assembly",name="Assembly")
            c.cmd("component.insert",source=f['document'])
            c.cmd("component.insert",source=f['document'])
            rows=c.call("cad_components")["items"]
            assert len(rows)==2 and rows[0]["source"]==rows[1]["source"] and rows[0]["instance_path"]!=rows[1]["instance_path"]
            key=rows[1]["instance_path"]
            a=c.call("cad_components",dict(instance_path=key,point=[1,2,3]))
            b=c.call("cad_components",dict(instance_path=key,point=a['point'],inverse=True))
            assert all(abs(x-y)<1e-8 for x,y in zip(b["point"],[1,2,3]))
            assert len(a["local_to_scene"])==4
            before=c.call("cad_components")
            report=c.call("cad_components",dict(collisions=True))
            assert report["complete"] and report["objects"]==2 and report["total"]==1,report
            pair=report["items"][0]
            assert {pair["first"],pair["second"]}=={row["instance_path"] for row in rows}
            assert math.isclose(pair["volume_mm3"],volume,rel_tol=1e-8),pair
            assert not report["more"] and not c.call("cad_components",dict(collisions=True,offset=1))["items"]
            for options in [dict(limit=0),dict(offset=-1),dict(search="Sample"),dict(instance_path=key)]:
                c.call("cad_components",dict(collisions=True,**options),True)
            assert c.call("cad_components")==before
            print("Distinct occurrences, transforms and read-only collision report passed")
        finally:
            c.close()

def batch_and_checkpoint():
    with tempfile.TemporaryDirectory() as d:
     c=Client(d)
     try:
      assert "cad_batch" in [x["name"] for x in c.rpc("tools/list",{"cursor":"model"})["tools"]]
      steps=[{"command":"new","arguments":{"type":"part","name":"Flange"}}]+flange(8)
      trial=c.call("cad_dry_run",dict(commands=steps,level="deep"))
      assert not trial["committed"] and trial["validation"]["solid_count"]==1 and not c.cmd("documents"),trial
      made=c.call("cad_batch",dict(commands=steps,expect={"valid":True,"solid_count":1,"bounding_box_mm":[100,100,50]}))
      assert made["committed"] and len(c.cmd("history.list")["items"])==1,made
      baseline=c.call("cad_validate")
      checkpoint=c.call("cad_checkpoint",{"name":"base"})
      assert c.call("cad_checkpoint_list")["checkpoints"][0]["name"]=="base"
      suppress={"command":"history.suppress","arguments":{"object":made["results"]["f"]["container"],"suppressed":True}}
      for options in [dict(commands=[suppress,{"command":"save"}]),dict(commands=[suppress],expect={"solid_count":1}),dict(commands=[suppress,{"command":"nope"}]),dict(commands=[suppress],expected_revision=999)]:
       failure=c.call("cad_batch",options,True)
       assert c.call("cad_validate")==baseline and not list(Path(d).glob("*.prtz")),failure
      sample=c.call("cad_dry_run",suppress)
      assert sample["validation"]["solid_count"]==0 and c.call("cad_validate")==baseline,sample
      c.call("cad_batch",dict(commands=[suppress]))
      diff=c.call("cad_delta",dict(checkpoint="base"))
      assert diff["changed"],diff
      c.call("cad_restore",dict(name="base"))
      assert c.call("cad_validate")["volume_mm3"]==baseline["volume_mm3"]
      c.cmd("undo")
      assert c.call("cad_validate")["solid_count"]==0
      c.cmd("redo")
      c.call("cad_checkpoint_delete",dict(name="base"))
      c.call("cad_restore",dict(name="base"),True)
      c.cmd("save")
      print("Batch, trial, BRep, rollback, restore, delta, Undo/Redo passed")
     finally:c.close()
     c=Client(d,False)
     try:
      c.call("cad_batch",{"commands":steps},True)
      assert not c.cmd("documents")
     finally:c.close()

if __name__=="__main__":
    batch_and_checkpoint()
    split_faces()
    geometry()
    script_and_sweep()
    catalogue()
    assembly()
