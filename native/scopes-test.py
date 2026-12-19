import json,sys,urllib.request
program="""global int count = 0;
state int count = 0;
vc int count = 0;
if (input.link == "L1" && vc.count >= 0) return Route("L2", 0);
if (state.count >= 0 && global.count >= 0) return Route("L2", 0);
on_grant global.count += 1;
on_grant state.count += 1;
on_grant vc.count += 1;"""
def traffic(v,p):
    return dict(source_vc=v,destination="D",destination_vc=0,packets=p,length=2,flag=0,pattern="periodic",pace=1,burst=1)
ns=[dict(id="R",kind="router",program=program,scopeVersion=2),dict(id="A",kind="endpoint",traffic=[traffic(0,2),traffic(1,3)]),dict(id="B",kind="endpoint",traffic=[traffic(0,4)]),dict(id="D",kind="endpoint")]
ls=[{"id":"L"+str(i),"from":a,"to":b,"vc_ids":vs,"vc_depths":{str(v):4 for v in vs}} for i,(a,b,vs) in enumerate([("A","R",[0,1]),("B","R",[0]),("R","D",[0])])]
req=dict(model=dict(routers=ns,links=ls),settings=[80,1,0],source="@traffic")
for j in range(80):
    data=json.load(urllib.request.urlopen(urllib.request.Request(sys.argv[1]+"/run",json.dumps(req).encode(),{"Content-Type":"application/json"})))
    if not j:names=data["plan"]["states"]
    req=dict(session=data["session"])
print(dict(zip(names,data["states"])))
assert data["states"]==[9,5,4,2,3,4] and data["stats"][0][2]==18
