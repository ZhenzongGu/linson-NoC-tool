import concurrent.futures as cf,urllib.request as u,urllib.error,json,time,sys
def call(body,path="/run"):
    req=u.Request(sys.argv[1]+path,json.dumps(body).encode(),{"Content-Type":"application/json"})
    return json.load(u.urlopen(req,timeout=12))
m=dict(routers=[dict(id="a",kind="endpoint"),dict(id="b",kind="endpoint")],links=[{"from":"a","to":"b","id":"L0","vc_ids":[0],"vc_depths":{"0":4}}])
def start(i):return call(dict(model=m,settings=[500,i+1,0],single=True))["session"]
def check(i):
    for t in range(2,15):
        data=call(dict(session=ids[i],single=True))
        assert data["stats"][0][:2]==[t,1+(t-1)//(i+1)],data
def reject(fn):
    try:fn()
    except urllib.error.HTTPError as e:
        assert e.code==400;print(json.load(e));return
    raise AssertionError("expected rejection")
with cf.ThreadPoolExecutor(12) as ex:
    ids=list(ex.map(start,range(12)))
    assert len(set(ids))==12
    reject(lambda:start(0))
    list(ex.map(check,range(12)))
    call(dict(session=ids[0]),"/close")
    start(0)
    time.sleep(5)
    reject(lambda:call(dict(session=ids[1])))
    start(1)
    print("12 concurrent sessions, independent counters, limit, close, expiry passed")
