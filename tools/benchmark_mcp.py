from pathlib import Path
import tempfile,subprocess,sys,json,time,math,os
root=Path.cwd()
exe=Path(sys.argv[1]).absolute()
class Client:
 def __init__(self,project,writable=True):
  self.proc=subprocess.Popen([exe,"--config",root/"config/config.ini","--working-directory",project,"--mcp"]+(["--mcp-write"] if writable else []),stdin=subprocess.PIPE,stdout=subprocess.PIPE)
  self.count=self.rx=self.tx=0
  self.rpc("initialize",dict(protocolVersion="2025-11-25",capabilities={},clientInfo={"name":"contract","version":"1"}))
  self.rpc("notifications/initialized",{},False)
  self.count=self.rx=self.tx=0
 def rpc(self,method,params,answer=True):
  self.count+=1
  data=dict(jsonrpc="2.0",method=method,params=params)
  if answer:data["id"]=self.count
  msg=json.dumps(data,ensure_ascii=False,separators=(',',':')).encode()+b"\n"
  self.proc.stdin.write(msg);self.proc.stdin.flush();self.tx+=len(msg)
  if not answer:return
  out=self.proc.stdout.readline();self.rx+=len(out)
  r=json.loads(out)
  assert "result" in r,r
  return r["result"]
 def call(self,name,args={},fail=False):
  out=self.rpc("tools/call",dict(name=name,arguments=args))
  data=json.loads(out["content"][0]["text"])
  assert out["isError"]==fail,(name,data)
  return data
 def cmd(self,command,**args):
  return self.call("cad_command",dict(command=command,arguments=args,reason="Regression"))["data"]
 def close(self):
  self.proc.stdin.close()
  assert self.proc.wait(timeout=20)==0

def flange(n):
    steps=[{"id":"s","command":"sketch.create","arguments":{"plane":"XY","name":"Flange"}}]
    for x,y,r in [(0,0,50),(0,0,11)]+[(38*math.cos(2*math.pi*i/n),38*math.sin(2*math.pi*i/n),2) for i in range(n)]:
        steps.append({"command":"sketch.circle.create","arguments":{"sketch":"$s.sketch","center":[x,y],"radius_mm":r}})
    steps.append({"id":"f","command":"feature.create","arguments":{"sketch":"$s.sketch"}})
    return steps

def bench(batch,n):
    with tempfile.TemporaryDirectory() as d:
        c=Client(d)
        try:
            c.cmd("new",type="part",name="Flange")
            steps=flange(n)
            c.tx=c.rx=c.count=0
            start=time.perf_counter()
            if batch:
                reply=c.call("cad_batch",dict(commands=steps,atomic=True,response="compact"))
            else:
                for step in steps:
                    args=step["arguments"].copy()
                    if args.get("sketch"):args["sketch"]=sketch
                    result=c.cmd(step["command"],**args)
                    if step.get("id")=="s":sketch=result["sketch"]
            elapsed=time.perf_counter()-start
            measures=dict(holes=n,requests=c.count,sent=c.tx,received=c.rx,ms=round(elapsed*1000,2))
            history=c.cmd("history.list")
            assert len(history["items"])==1 and not history["calculation_errors"],history
            if batch:
                c.call("cad_validate",{"expect":{"solid_count":1,"valid":True,"volume_mm3":math.pi*(50**2-11**2-n*4)*50,"volume_tolerance_mm3":0.001}})
                c.cmd("undo")
                assert not c.cmd("history.list")["items"]
                c.cmd("redo")
                assert len(c.cmd("history.list")["items"])==1
            return measures
        finally:c.close()
if __name__=="__main__":
    for n in (8,24):
        for i in range(3):print(json.dumps(bench("--batch" in sys.argv,n)))
