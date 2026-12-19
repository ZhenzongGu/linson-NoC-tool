import json,sys,urllib.request,urllib.error
root=sys.argv[1]
def post(path,**body):
    req=urllib.request.Request(root+path,json.dumps(body).encode(),{"Content-Type":"application/json"})
    return json.load(urllib.request.urlopen(req,timeout=12))
for url in ["/simulator.cpp","/simulator.wasm","/main.cpp","/kernel.hpp","/model.hpp","/.git/config"]:
    try:urllib.request.urlopen(root+url);raise AssertionError(url)
    except urllib.error.HTTPError as e:assert e.code==404
program='state turn = 0;\nif (pkt.flag == 1 && state.turn == 0) return Route("L1", single);\nreturn Route("L2", single);\non_grant if (pkt.flag == 1) state.turn ^= 1;'
routers=[dict(id=x,kind="endpoint" if x.startswith("E") else "router") for x in ["E0","R0","E1"]]
links=[dict(id="L0",**{"from":"E0"},to="R0",vc_ids=[0],vc_depths={"0":4})]+[dict(id="L"+str(i),**{"from":"R0"},to="E1",vc_ids=[],flow_control="ready_valid") for i in (1,2)]
m=dict(routers=routers,links=links)
routers[0]["traffic"]=[dict(destination="E1",source_vc=0,destination_vc=None,pattern="periodic",pace=2,burst=1,packets=5,length=2,flag=1)]
routers[1]["program"]=program
post("/check",model=m,id="R0",program=program)
try:post("/check",model=m,id="R0",program='return Route("L0", 0);');raise AssertionError()
except urllib.error.HTTPError as e:assert e.code==400
a,b=[post("/run",model=m,settings=[80,1,0],source="@traffic",single=True) for _ in range(2)]
assert a["session"]!=b["session"]
for i in range(79):a=post("/run",session=a["session"])
assert post("/run",session=b["session"])["stats"][0][0]==2
post("/close",session=b["session"])
print(a)
assert a["states"]==[1] and a["flows"]==[[5,5]] and [r[2] for r in a["stats"][1:]]==[10,6,4]
routers[0].update(gridX=1,gridY=2)
routers[1].update(gridX=3,gridY=4,program='if (pkt.src.x < node.x && pkt.src.y < node.y && pkt.dst.x > node.x && pkt.dst.y == node.y) return Route("L1", single);\nreturn Route("L2", single);')
for x,y,expected in [(5,4,[10,0]),(3,6,[0,10])]:
    routers[2].update(gridX=x,gridY=y)
    a=post("/run",model=m,settings=[40,1,0],source="@traffic")
    for _ in range(39):a=post("/run",session=a["session"])
    assert [row[2] for row in a["stats"][2:]]==expected and a["flows"]==[[5,5]]
    print("Coordinates",x,y,expected)
routers[1].pop("program")
routers[1]["vc_mappings"]=[dict(from_link="L0",in_vc=0,to_link="L1",out_vc=None)]
a=post("/run",model=m,settings=[12,2,6],source="")
for i in range(11):a=post("/run",session=a["session"])
assert a["stats"][0]==[12,3,3,0]
routers[0]["traffic"][0].update(packets=200,length=1)
a=post("/run",model=m,settings=[1000,2,0],source="@traffic")
for i in range(99):a=post("/run",session=a["session"])
print(a["stats"][0])
assert a["stats"][0]==[1000,200,200,0]
routers[1]["vc_mappings"]=[]
a=post("/run",model=m,settings=[20,1,1],source="")
for i in range(19):a=post("/run",session=a["session"])
print(a["stats"][0])
assert a["stats"][0]==[20,1,0,19]
rx=dict(routers=[dict(id="A",kind="endpoint"),dict(id="B",kind="endpoint")],
        links=[{"id":"L","from":"A","to":"B","vc_ids":[1],"vc_depths":{"1":4}}])
def receive(cfg,source=""):
    rx["routers"][1]["receive"]=cfg
    a=post("/run",model=rx,settings=[12,1,0],source=source)
    for _ in range(11):a=post("/run",session=a["session"])
    return a["stats"][0][1:3]
assert receive(dict(mode="always"))==[12,11]
assert receive(dict(mode="block"))==[4,0]
assert receive(dict(mode="periodic",value=3))[1]==3
assert receive(dict(mode="burst",value=2,pause=3))[1]==5
assert receive(dict(mode="random",value=0))==[4,0]
assert receive(dict(mode="random",value=100))==[12,11]
assert receive(dict(mode="program",code="if (input.vc == 1) return cycle % 5 == 0;\nreturn false;"))[1]==2
rx["routers"][0]["traffic"]=[dict(destination="B",source_vc=1,destination_vc=1,pattern="periodic",pace=1,burst=1,packets=20,length=1,flag=0)]
assert receive(dict(mode="block"),"@traffic")==[4,0]
rx["links"][0]["flow_control"]="ready_valid"
assert receive(dict(mode="block"),"@traffic")==[4,0]
print("Receiver checks passed")
rx["routers"][0]["traffic"][0].update(length=3,flag=17)
a=post("/run",model=rx,settings=[8,1,0],source="@traffic")
for _ in range(4):a=post("/run",session=a["session"])
b=post("/run",session=a["session"],inspect=True,watch=0)
assert b["stats"]==a["stats"] and b["buffers"]["0"]==[0,0,0,1,0,2,0,3]
for _ in range(3):a=post("/run",session=a["session"])
assert a["buffers"]==b["buffers"]
print("FIFO snapshot passed")
rx["links"][0].update(vc_ids=[],vc_depths={},single_depth=7)
assert receive(dict(mode="block"))==[7,0]
del rx["links"][0]["single_depth"]
assert receive(dict(mode="block"))==[1,0]
print("Single-channel FIFO depths passed")
