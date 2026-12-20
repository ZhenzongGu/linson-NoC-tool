// Synchronous NoC model. One instance per run.
#ifndef __wasm__
#include <cstdio>
#endif
#include <vector>
#include <map>
struct Kernel {
static constexpr int Channels=32768, Rules=65536, Links=512+4096;
struct Merge { int out,inputs[64],size,cursor; bool rotate; };
std::vector<Merge> merges;
int winner[Channels]{};
struct Queue {
    int link, capacity, used, sent, received, blocked, source, sink;
    bool taken, pushed, routed, response, gated, stalled, shared;
};
struct Rule { int in,out,kind; }; // 0 forward, 1 input waits, 2 response
Queue q[Channels];
struct RxRule {int vc,period,phase;};
struct RxPolicy {int mode,param,pause,n;RxRule rules[64];};
RxPolicy rx[65]{};
struct RxPort {int policy,consumed,resume,sampleTick,draw;unsigned seed;};
RxPort rxPort[Links]{};
bool rxHeld[Channels]{};
bool accepts(int i){
    auto &port=rxPort[q[i].link];
    auto &policy=rx[port.policy];
    switch(policy.mode){
      case 1:return tick%policy.param==0;
      case 2:
        if(port.sampleTick!=tick+1){
            port.sampleTick=tick+1;
            port.seed=1664525u*port.seed+1013904223u;
            port.draw=int((port.seed>>8)%100);
        }
        return port.draw<policy.param;
      case 3:return tick>=port.resume;
      case 4:return false;
      case 5:
        for(int j=0;j<policy.n;j++){
            const auto& r=policy.rules[j];
            if(r.vc==-2||r.vc==vcOf[i])return r.period>0&&tick%r.period==r.phase;
        }
        return false;
      default:return true;
    }
}
// Directed traffic carries a route cursor in each occupied FIFO slot.
static constexpr int MaxFlows=4096, MaxHops=262144, MaxSlots=1048576;
struct Flow {int start, end, mode, interval, burst, target, sent, done, length, next; unsigned seed;};
Flow flows[MaxFlows];
struct FieldRule { int field,mod,mask,cmp,value,result; };
// The only time-dependent argument is the packet head's injection cycle.
// Carry it with every flit so field values remain stable through stalls.
std::map<int,std::map<int,std::vector<FieldRule>>> fieldRules;
std::vector<int> injectedAt;
int incomingAt[Channels]{},packetAt[MaxFlows]{};
int packetValue(int f,int key,int seq,int at){
    auto flow=fieldRules.find(f);
    if(flow==fieldRules.end())return 0;
    auto it=flow->second.find(key);
    if(it==flow->second.end())return 0;
    for(auto &r:it->second){
        if(!r.field)return r.result;
        int x=r.field==1?seq/flows[f].length+1:r.field==2?at:flows[f].length;
        if(r.mod)x%=r.mod;
        if(r.mask)x&=r.mask;
        int v=r.value;
        if(r.cmp==0?x==v:r.cmp==1?x!=v:r.cmp==2?x<v:r.cmp==3?x<=v:r.cmp==4?x>v:x>=v)return r.result;
    }
    return 0;
}
int route[MaxHops], owner[MaxHops], slots[MaxSlots], base[Channels], head[Channels], pending[Channels];
int nf, hops, storage, priority;
int front(int i){return slots[base[i]+head[i]];}
Rule rules[Rules];
int count, nr, tick, injected, delivered, idle;
bool busy[Links], full[Links];
bool available(int i) { return q[i].used < q[i].capacity && !full[q[i].link]; }
// Bounded instruction tables. No user text is evaluated by the host.
static constexpr int MaxOps=16384;
struct Op {int node,kind,a,b,c,d;};
Op ops[MaxOps];
int beginOp[65],endOp[65],pc, nodeOf[Channels], vcOf[Channels];
std::vector<int> reg;
struct Variable {int scope;std::map<int,int> instances;};
std::vector<Variable> variables;
int& valueOf(int var,int input){
    auto &v=variables.at(var);
    int key=v.scope==0?0:v.scope==1?q[input].link:input;
    return reg.at(v.instances.at(key));
}
int xy[64][2];
int flag[MaxFlows],src[MaxFlows],dst[MaxFlows],nextIndex[Channels],nNext;
struct Next {int flow,out,prev;};
Next routes[MaxHops+1];
int reserved[Channels],locked[Channels],serial[MaxSlots],inSerial[Channels];
bool programmed;
// Physical next hops are chosen before traversing internal storage.
std::map<int,std::map<int,int>> fabric;
std::vector<int> targetSlot;
int targetIn[Channels],targetLock[Channels];
int physical=Channels;
int localNext(int i,int target)const{
    auto row=fabric.find(i);
    if(row==fabric.end())return target;
    auto next=row->second.find(target);
    return next==row->second.end()?-1:next->second;
}
int destination(int i,int f,int id){
    return i>=physical?targetSlot[base[i]+head[i]]:decide(i,f,id,false);
}
bool possible(int i,int output){
    int n=nodeOf[i];bool match=true,dynamic=false;
    for(int j=beginOp[n];j<endOp[n];j++){
        auto &o=ops[j];
        if(o.kind>=10){
            auto known=[](int t){return t==0||t==6||t==7||t==12;};
            if(!known(o.a)||!known(o.c)){dynamic=true;continue;}
            int x=readArg(o.a,o.b,i,0,0),y=readArg(o.c,o.d,i,0,0);
            match=match&&(o.kind==10?x==y:o.kind==11?x!=y:o.kind==12?x<y:
                 o.kind==13?x<=y:o.kind==14?x>y:o.kind==15?x>=y:(x&y)!=0);
            continue;
        }
        if(match&&o.kind==1){
            if(output==o.a)return true;
            if(!dynamic)return false;
        }
        match=true;dynamic=false;
    }
    return false;
}
int readArg(int type,int arg,int i,int f,int id){
    switch(type){
      case 15:{int slot=base[i]+head[i];return injectedAt.empty()?0:packetValue(f,arg,serial[slot],injectedAt[slot]);}
      case 1:return flag[f];case 2:return src[f];case 3:return dst[f];
      case 4:return id;case 5:return flows[f].length;case 6:return q[i].link;
      case 7:return vcOf[i];case 8:return tick;case 9:return valueOf(arg,i);
      case 10:return q[arg].capacity-q[arg].used;case 11:return available(arg);
      case 12:return xy[nodeOf[i]-1][arg];
      case 13:return xy[src[f]][arg];
      case 14:return xy[dst[f]][arg];
      default:return arg;
    }
}
int decide(int i,int f,int id,bool update){
    int n=nodeOf[i];bool match=true;
    for(int j=beginOp[n];j<endOp[n];j++){
        auto &o=ops[j];
        if(o.kind>=10){
            int x=readArg(o.a,o.b,i,f,id),y=readArg(o.c,o.d,i,f,id);
            match=match && (o.kind==10?x==y:o.kind==11?x!=y:o.kind==12?x<y:
                o.kind==13?x<=y:o.kind==14?x>y:o.kind==15?x>=y:(x&y)!=0);
            continue;
        }
        if(match && !update && o.kind==1)return o.a;
        if(match && update && o.kind>=2){
            int &v=valueOf(o.a,i);
            v=o.kind==2?o.b:o.kind==3?v^o.b:int((unsigned(v)+unsigned(o.b))&0x7fffffff);
        }
        match=true;
    }
    if(!update && !n)
        for(int j=nextIndex[i];j;j=routes[j].prev)if(routes[j].flow==f)return routes[j].out;
    return -1;
}
bool grant(int i) {
    if (!available(i) || busy[q[i].link]) return false;
    busy[q[i].link]=q[i].pushed=true;
    return true;
}

int stateValue(int i){return i>=0&&size_t(i)<reg.size()?reg[i]:-1;}
int instruction(int n,int kind,int a,int b,int c,int d){
    programmed=true;
    if(n<0||n>64)return -1;
    if(kind==-1){nodeOf[a]=n;vcOf[a]=b;}
    else if(kind==-2){flag[a]=b;src[a]=c;dst[a]=d;}
    else if(kind==-3){
        if(nNext>=MaxHops)return -1;
        routes[++nNext]={a,c,nextIndex[b]};nextIndex[b]=nNext;
    }else if(kind==0)return -1;
    else{
        if(pc>=MaxOps)return -1;
        if(!endOp[n])beginOp[n]=pc;
        ops[pc++]={n,kind,a,b,c,d};endOp[n]=pc;
    }
    return 0;
}
int flow(int mode,int interval,int burst,int target,int length){
    if(nf>=MaxFlows || mode<0 || mode>2 || interval<1 || burst<1 || target<1 || length<1 || storage>MaxSlots)return -1;
    flows[nf]={hops,hops,mode,interval,burst,target,0,0,length,0,12345u+unsigned(nf)};
    return nf++;
}
int hop(int i){
    if(!nf || hops>=MaxHops || i<0 || i>=count || storage>MaxSlots)return -1;
    route[hops]=i;owner[hops]=nf-1;flows[nf-1].end=++hops;
    return 0;
}
int flowValue(int i,int deliveredCount){
    if(i<0||i>=nf)return -1;
    return (deliveredCount?flows[i].done:flows[i].sent)/flows[i].length;
}
int channel(int link,int capacity,int source,int sink,int shared) {
    if(count>=Channels || link<0 || link>=Links || capacity<1 || capacity>4096) return -1;
    auto &a=q[count];
    base[count]=storage;storage+=capacity;
    a.link=link; a.capacity=capacity; a.source=source; a.sink=sink; a.shared=shared;
    return count++;
}
int relation(int i,int o,int kind) {
    if(i<0 || o<0 || i>=count || o>=count || nr>=Rules || kind<0 || kind>2) return -1;
    rules[nr++]={i,o,kind};
    if(kind!=1) q[i].routed=true;
    if(kind==2) q[o].response=true;
    return 0;
}
// Router VCs read independently. Endpoint ejection keeps one read per link.
bool ejected[Links];
void consume(Queue& a){
    if(a.sink){
        ejected[a.link]=true;
        auto &port=rxPort[a.link];
        auto &policy=rx[port.policy];
        if(policy.mode==3 && ++port.consumed==policy.param){
            port.consumed=0;port.resume=tick+1+policy.pause;
        }
    }
    a.taken=true;
}
// Observations refer to the head before commit. No extra route evaluations.
struct Decision {int target=-1,out=-1,flow=-1,seq=-1; const char *reason="";};
Decision lastDecision[Channels];
void step(int period,int limit) {
    for(int i=0;i<count;i++){
        auto &a=q[i];
        lastDecision[i]=Decision{};
        ejected[a.link]=busy[a.link]=false;
        a.taken=a.pushed=false;
        a.gated=rxHeld[i]=a.sink&&a.used&&!accepts(i);
    }
    // Evaluate against start-of-cycle space. Returned credits become usable next tick.
    for(int j=0;j<nr;j++){
        auto r=rules[j];
        if(r.kind==1 && !available(r.out)) q[r.in].gated=true;
    }
    if(nf){
        // A registered merge has one writer. Only requesting FIFO heads compete.
        for(auto &m:merges){
            winner[m.out]=-1;
            for(int j=0;j<m.size;j++){
                int i=m.inputs[(m.cursor+j)%m.size];
                if(!q[i].used||q[i].gated)continue;
                int pos=front(i),f=owner[pos],out=-1;
                if(programmed){
                    int s=serial[base[i]+head[i]];
                    out=s%flows[f].length?locked[i]-1:localNext(i,destination(i,f,s/flows[f].length+1));
                    if(reserved[m.out]&&reserved[m.out]!=i+1)continue;
                }else if(pos+1<flows[f].end)out=route[pos+1];
                if(out==m.out){winner[m.out]=i+1;break;}
            }
        }
        auto transfer=[&](int i,int out){
            auto &d=lastDecision[i];d.out=out;
            if(winner[out]&&winner[out]!=i+1)d.reason="arbitration";
            else if(!available(out))d.reason=q[out].used>=q[out].capacity?"full":"shared_backpressure";
            else if(busy[q[out].link])d.reason="link_busy";
            else return grant(out);
            return false;
        };
        for(int j=0;j<count;j++){
            int i=(tick+j)%count;
            auto &a=q[i];
            if(!a.used)continue;
            int pos=front(i);
            auto &f=flows[owner[pos]];
            auto &d=lastDecision[i];d.flow=owner[pos];d.seq=serial[base[i]+head[i]];
            if(a.gated){d.reason=rxHeld[i]?"receiver":"dependency";continue;}
            if(a.sink&&ejected[a.link]){d.reason="sink_busy";continue;}
            if(programmed){
                int k=owner[pos],s=serial[base[i]+head[i]],id=s/f.length+1;
                bool first=s%f.length==0,last=s%f.length==f.length-1;
                if(a.sink){
                    if(i==route[f.end-1]||decide(i,k,id,false)==-2){consume(a);f.done++;delivered++;}
                    if(!a.taken)d.reason="wrong_destination";
                    continue;
                }
                int target=first?destination(i,k,id):targetLock[i];
                int out=first?localNext(i,target):locked[i]-1;
                d.target=target;d.out=out;
                if(out<0){d.reason="no_route";continue;}
                if(reserved[out]!=(first?0:i+1)){d.reason="reserved";continue;}
                if(!transfer(i,out))continue;
                consume(a);pending[out]=pos;inSerial[out]=s;
                if(!injectedAt.empty())incomingAt[out]=injectedAt[base[i]+head[i]];
                if(out>=physical)targetIn[out]=target;
                if(first){targetLock[i]=target;if(nodeOf[i])decide(i,k,id,true);}
                locked[i]=last?0:out+1;reserved[out]=last?0:i+1;
            }
            else if(pos+1==f.end){consume(a);f.done++;delivered++;}
            else if(transfer(i,route[pos+1])){
                int out=route[pos+1];
                consume(a);pending[out]=pos+1;inSerial[out]=serial[base[i]+head[i]];
                if(!injectedAt.empty())incomingAt[out]=injectedAt[base[i]+head[i]];
            }
        }
        for(auto &m:merges)if(m.rotate&&q[m.out].pushed)
            for(int j=0;j<m.size;j++)if(m.inputs[j]+1==winner[m.out])m.cursor=(j+1)%m.size;
        int nextPriority=priority;
        for(int j=0;j<nf;j++){
            int k=(priority+j)%nf;
            auto &f=flows[k];
            if(f.sent/f.length>=f.target || f.start==f.end)continue;
            f.seed=f.seed*1664525u+1013904223u;
            bool starting=f.sent%f.length==0;
            bool due=!starting || (f.mode==1 ? int((f.seed>>8)%100)<f.interval : tick>=f.next);
            int i=route[f.start];
            if(due && (!programmed || reserved[i]==(starting?0:-k-1)) && grant(i)){
                if(!injectedAt.empty()){
                    if(starting)packetAt[k]=tick;
                    incomingAt[i]=packetAt[k];
                }
                inSerial[i]=f.sent;
                if(programmed)reserved[i]=(f.sent+1)%f.length?-k-1:0;
                if(starting && f.mode==0)f.next=tick+f.interval;
                pending[i]=f.start;f.sent++;injected++;
                if(f.mode==2 && f.sent%f.length==0 && (f.sent/f.length)%f.burst==0)
                    f.next=tick+1+f.interval;
                if(nextPriority==priority)nextPriority=(k+1)%nf;
            }
        }
    } else {
    for(int j=0;j<nr;j++){
        auto r=rules[(tick+j)%nr];
        auto &a=q[r.in];
        if(r.kind!=1 && a.used && !a.taken && !a.gated && !(a.sink&&ejected[a.link])){
            auto &d=lastDecision[r.in];d.out=r.out;
            if(!grant(r.out)){d.reason=available(r.out)?"link_busy":(q[r.out].used>=q[r.out].capacity?"full":"shared_backpressure");continue;}
            d.reason="";
            consume(a);
            if(storage<=MaxSlots){
                pending[r.out]=front(r.in);
                inSerial[r.out]=serial[base[r.in]+head[r.in]];
            }
        }
    }
    for(int j=0;j<count;j++){
        int i=((period>0?tick/period:tick)+j)%count;
        auto &a=q[i];
        if(a.used && a.sink && !a.routed && !a.gated && !ejected[a.link]) { consume(a); delivered++; }
        if(period>0 && tick%period==0 && a.source && !a.response &&
           (!limit || tick<limit) && grant(i)){
            pending[i]=i;inSerial[i]=injected++;
        }
    }
    }
    // Commit simultaneously. Each transfer consumes exactly one upstream flit.
    // Only outstanding flits can stall. Empty cycles include normal injection gaps.
    idle = injected > delivered ? idle + 1 : 0;
    for(int i=0;i<count;i++){
        auto &a=q[i];
        a.stalled=a.used && !a.taken;
        if(a.stalled) a.blocked++;
        if(a.pushed || a.taken) idle=0;
        full[a.link]=false;
        if(storage<=MaxSlots && a.pushed){
            int slot=base[i]+(head[i]+a.used)%a.capacity;
            slots[slot]=pending[i];serial[slot]=inSerial[i];
            if(!injectedAt.empty())injectedAt[slot]=incomingAt[i];
            if(programmed&&i>=physical)targetSlot[slot]=targetIn[i];
        }
        if(storage<=MaxSlots && a.taken)head[i]=(head[i]+1)%a.capacity;
        a.used+=int(a.pushed)-int(a.taken);
        a.sent+=a.pushed;
        a.received+=a.taken;
    }
    for(int i=0;i<count;i++)
        if(q[i].shared && q[i].used==q[i].capacity) full[q[i].link]=true;
    tick++;
}
int statValue(int i,int field) {
    if(i<0) return field==0?tick:field==1?injected:field==2?delivered:idle;
    if(i>=count) return -1;
    if(field==7)return rxHeld[i];
    auto &a=q[i];
    return field==0?a.used:field==1?a.capacity-a.used:field==2?a.sent:
           field==3?a.received:field==4?a.blocked:field==6?int(available(i)):int(a.stalled);
}
};
