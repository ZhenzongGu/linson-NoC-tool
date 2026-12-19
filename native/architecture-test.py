import sys,json,urllib.request
def run(graph,traffic,inputs,outputs):
    routers=[dict(id="R",kind="router",architecture=dict(enabled=True,parts=graph[0],wires=graph[1]))]
    routers[0]["vc_mappings"]=[dict(from_link="L"+str(i),in_vc=0,to_link="L"+str(j),out_vc=0) for i in range(inputs) for j in range(inputs,inputs+outputs)]
    links=[]
    for i in range(inputs+outputs):
        e="E"+str(i)
        n=dict(id=e,kind="endpoint")
        if i<inputs:n["traffic"]=traffic[i]
        elif outputs>1 and i==inputs:n["receive"]=dict(mode="block")
        routers.append(n)
        links.append({"id":"L"+str(i),"from":e if i<inputs else "R","to":"R" if i<inputs else e,"vc_ids":[0],"vc_depths":{"0":8 if i<inputs else 1}})
    req=dict(model=dict(routers=routers,links=links),source="@traffic",settings=[60,1,0])
    for i in range(60):
        res=json.load(urllib.request.urlopen(urllib.request.Request(sys.argv[1]+"/run",json.dumps(req).encode(),{"Content-Type":"application/json"})))
        req={"session":res["session"]}
    return [f[1] for f in res["flows"]]
def flow(dest):return dict(source_vc=0,destination="E"+str(dest),destination_vc=0,packets=4,length=1,pattern="periodic",pace=1,burst=1)
def port(i,t):return dict(type=t,link="L"+str(i),vc=0)
a,b,c=port(0,"Input"),port(1,"Output"),port(2,"Output")
f,d=dict(type="FIFO",depth=4),dict(type="DEMUX")
traffic=[[flow(1),flow(2)]]
before=run(([a,f,d,b,c],[[0,1],[1,2],[2,3],[2,4]]),traffic,1,2)
after=run(([a,d,f,f,b,c],[[0,1],[1,2],[1,3],[2,4],[3,5]]),traffic,1,2)
print("HOL test",before,after)
assert before[1]<after[1]==4
for kind in ["MUX","Arbiter"]:
    got=run(([a,port(1,"Input"),dict(type=kind),dict(type="Register"),c],[[0,2],[1,2],[2,3],[3,4]]),[[flow(2)],[flow(2)]],2,1)
    print(kind,got)
    assert got==[4,4]
