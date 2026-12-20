"""Run with python3 native/snapshot-test.py http://127.0.0.1:8765"""
import sys,json,urllib.request

def run(**kwargs):
    req=urllib.request.Request(sys.argv[1]+"/run",json.dumps(kwargs).encode(),{"Content-Type":"application/json"})
    return json.load(urllib.request.urlopen(req))

flow=dict(source_vc=0,destination="B",destination_vc=0,packets=100,length=2,pattern="periodic",pace=1,burst=1,flag=1)
model=dict(routers=[dict(id="A",kind="endpoint",traffic=[flow]),dict(id="B",kind="endpoint",receive=dict(mode="block"))],
           links=[{"id":"L0","from":"A","to":"B","vc_ids":[0],"vc_depths":{"0":4}}])
a=run(model=model,source="@traffic",settings=[5000,1,0],stall=4)
assert a["trigger"]=="stall" and a["stats"][0][3]==4
b=run(session=a["session"],dump=True,inspect=True)
assert a["diagnostic"]==b["diagnostic"] and a["buffers"]==b["buffers"]
assert b["diagnostic"]["lastStep"][0]["blockedBy"]=="receiver"
c=run(session=a["session"],stopAt=37)
assert c["trigger"]=="cycle"
assert [f["cycle"] for f in c["diagnostic"]["history"]]==list(range(18,38))
assert len(c["buffers"]["0"])==8
urllib.request.urlopen(urllib.request.Request(sys.argv[1]+"/close",json.dumps({"session":a["session"]}).encode(),{"Content-Type":"application/json"})).close()
print("Snapshot triggers and non-advancing inspection passed")
