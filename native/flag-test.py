import json,sys,urllib.request,urllib.error

def call(body,path="/run"):
    req=urllib.request.Request(sys.argv[1]+path,json.dumps(body).encode(),{"Content-Type":"application/json"})
    return json.load(urllib.request.urlopen(req))

for bad in ["return 256;", "if (cycle % 0 == 1) return 1;\nreturn 0;", "if (pkt.id == 1) return 3;"]:
    try:call(dict(checkFlag=bad),"/check");raise AssertionError(bad)
    except urllib.error.HTTPError as e:assert e.code==400
flow=dict(source_vc=0,destination="B",destination_vc=0,packets=6,length=3,pattern="periodic",pace=1,burst=1,flag_program="if (pkt.id % 2 == 1) return 1;\nreturn 0;")
r=dict(id="R",kind="router",program='if (pkt.flag == 1) return Route("L1", 0);\nreturn Route("L2", 0);')
m=dict(routers=[dict(id="A",kind="endpoint",traffic=[flow]),r,dict(id="B",kind="endpoint")],links=[{"id":"L"+str(i),"from":"R" if i else "A","to":"B" if i else "R","vc_ids":[0],"vc_depths":{"0":32}} for i in range(3)])
def run():
    res=call(dict(model=m,settings=[60,1,0],source="@traffic"))
    for _ in range(59):res=call(dict(session=res["session"]))
    return res
x=run()
assert x["flows"]==[[6,6]] and [s[2] for s in x["stats"][2:]]==[9,9]
m["routers"][2]["receive"]=dict(mode="block")
flow["flag_program"]="if (cycle % 2 == 0) return 1;\nreturn 0;"
assert run()["bufferFields"]=={"1":[{"flag":1}]*9,"2":[{"flag":0}]*9}
r.pop("program")
r["vc_mappings"]=[dict(from_link="L0",in_vc=0,to_link="L1",out_vc=0)]
assert run()["bufferFields"]=={"1":([{"flag":1}]*3+[{"flag":0}]*3)*3}
print("Flag routing, snapshots and packet stability passed")
flow["fields"]={"priority":300,"kind":flow.pop("flag_program")}
r["program"]='if (pkt.priority == 300 && pkt.kind == 1 && pkt.absent == 0) return Route("L1", 0);\nreturn Route("L2", 0);'
assert run()["bufferFields"]=={"1":[{"kind":1,"priority":300}]*9,"2":[{"kind":0,"priority":300}]*9}
for bad in [{"id":3},{"src":1},{"abc":-1},{"kind":"return 2147483648;"}]:
    try:call(dict(checkFields=bad),"/check");raise AssertionError(bad)
    except urllib.error.HTTPError as e:assert e.code==400
print("Custom fields passed")
