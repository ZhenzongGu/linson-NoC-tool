import sys,json,urllib.request,urllib.error
def call(req,path="/run"):
    return json.load(urllib.request.urlopen(urllib.request.Request(sys.argv[1]+path,json.dumps(req).encode(),{"Content-Type":"application/json"})))
r=dict(id="R",kind="router")
flow=dict(source_vc=0,destination="B",destination_vc=0,packets=5,length=2,pattern="periodic",pace=1,burst=1,flag=1)
m=dict(routers=[dict(id="A",kind="endpoint",traffic=[flow]),r,dict(id="B",kind="endpoint")],links=[{"id":"L"+str(i),"from":"R" if i else "A","to":"B" if i else "R","vc_ids":[0],"vc_depths":{"0":4}} for i in range(3)])
parts=[dict(type="Output" if i else "Input",link="L"+str(i),vc=0) for i in range(3)]+[dict(type="FIFO",depth=4),dict(type="DEMUX"),dict(type="Register")]
r["architecture"]=dict(enabled=True,parts=parts,wires=[[0,3],[3,4],[4,1],[4,5],[5,2]])
r["vc_mappings"]=[dict(from_link="L0",in_vc=0,to_link="L2",out_vc=0)]
def run():
    a=call(dict(model=m,settings=[80,1,0],source="@traffic"))
    for _ in range(79):a=call(dict(session=a["session"]))
    return [x[2] for x in a["stats"][1:]]
def reject(path,req):
    try:call(req,path);raise AssertionError("Unexpected route accepted")
    except urllib.error.HTTPError as e:
        error=json.load(e)["error"]
        assert "L0" in error and "L1" in error,error
reject("/check",dict(model=m,id="R",graph=r["architecture"]))
reject("/run",dict(model=m,settings=[80,1,0],source="@traffic"))
r["program"]='state turn = 0;\nif (state.turn == 0) return Route("L1", 0);\nreturn Route("L2", 0);\non_grant state.turn ^= 1;'
assert run()==[10,6,4,10,4]
full=r["architecture"]
r["architecture"]=dict(enabled=True,parts=[parts[0],parts[2]],wires=[[0,1]])
reject("/check",dict(model=m,id="R",graph=r["architecture"]))
reject("/run",dict(model=m,settings=[80,1,0],source="@traffic"))
assert call(dict(model=m,preview="R",effective=True),"/check")==[["L0",0,"L2",0]]
r["architecture"]=full
r["program"]='if (input.link == "L0") return Route("L2", 0);\nreturn Route("L1", 0);'
assert call(dict(model=m,preview="R"),"/check")==[["L0",0,"L2",0]]
reject("/check",dict(model=m,id="R",graph=r["architecture"]))
r["architecture"]["parts"]=parts[:1]+parts[1:2]
r["architecture"]["wires"]=[[0,1]]
try:run();raise AssertionError("Policy bypass")
except urllib.error.HTTPError as e:assert "没有对应路由" in json.load(e)["error"]
print("Policy intersection passed")

r.pop("architecture")
m["links"][0].update(flow_control="credit",vc_ids=[0,2],vc_depths={"0":4,"2":7},depth=11)
call(dict(model=m,preview="R"),"/check")
m["links"][0]["depth"]=12
try:call(dict(model=m,preview="R"),"/check");raise AssertionError("Invalid Credit depth")
except urllib.error.HTTPError as e:assert "11" in json.load(e)["error"]
print("Credit depth passed")
