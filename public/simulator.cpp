// Single-flit synchronous NoC model. One instance per run.
#ifndef __wasm__
#include <cstdio>
#endif
namespace {
constexpr int Channels=32768, Rules=65536, Links=512;
struct Queue {
    int link, capacity, used, sent, received, blocked, source, sink;
    bool taken, pushed, routed, response, gated, stalled, shared;
};
struct Rule { int in,out,kind; }; // 0 forward, 1 input waits, 2 response
Queue q[Channels];
// Directed traffic carries a route cursor in each occupied FIFO slot.
constexpr int MaxFlows=4096, MaxHops=262144, MaxSlots=1048576;
struct Flow {int start, end, mode, interval, burst, target, sent, done, length, next; unsigned seed;};
Flow flows[MaxFlows];
int route[MaxHops], owner[MaxHops], slots[MaxSlots], base[Channels], head[Channels], pending[Channels];
int nf, hops, storage, priority;
int front(int i){return slots[base[i]+head[i]];}
Rule rules[Rules];
int count, nr, tick, injected, delivered, idle;
bool busy[Links], full[Links];
bool available(int i) { return q[i].used < q[i].capacity && !full[q[i].link]; }
bool grant(int i) {
    if (!available(i) || busy[q[i].link]) return false;
    busy[q[i].link]=q[i].pushed=true;
    return true;
}
}
extern "C" {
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
void step(int period,int limit) {
    for(int i=0;i<count;i++){
        auto &a=q[i];
        busy[a.link]=false;
        a.taken=a.pushed=a.gated=false;
    }
    // Evaluate against start-of-cycle space. Returned credits become usable next tick.
    if(nf){
        for(int j=0;j<count;j++){
            int i=(tick+j)%count;
            auto &a=q[i];
            if(!a.used || a.gated)continue;
            int pos=front(i);
            auto &f=flows[owner[pos]];
            if(pos+1==f.end){a.taken=true;f.done++;delivered++;}
            else if(grant(route[pos+1])){a.taken=true;pending[route[pos+1]]=pos+1;}
        }
        int nextPriority=priority;
        for(int j=0;j<nf;j++){
            int k=(priority+j)%nf;
            auto &f=flows[k];
            if(f.sent/f.length>=f.target || f.start==f.end)continue;
            f.seed=f.seed*1664525u+1013904223u;
            bool starting=f.sent%f.length==0;
            bool due=!starting || (f.mode==1 ? int((f.seed>>8)%100)<f.interval : tick>=f.next);
            int i=route[f.start];
            if(due && grant(i)){
                if(starting && f.mode==0)f.next=tick+f.interval;
                pending[i]=f.start;f.sent++;injected++;
                if(f.mode==2 && f.sent%f.length==0 && (f.sent/f.length)%f.burst==0)
                    f.next=tick+1+f.interval;
                if(nextPriority==priority)nextPriority=(k+1)%nf;
            }
        }
    } else {
    for(int j=0;j<nr;j++){
        auto r=rules[j];
        if(r.kind==1 && !available(r.out)) q[r.in].gated=true;
    }
    for(int j=0;j<nr;j++){
        auto r=rules[(tick+j)%nr];
        auto &a=q[r.in];
        if(r.kind!=1 && a.used && !a.taken && !a.gated && grant(r.out)) a.taken=true;
    }
    for(int j=0;j<count;j++){
        int i=((period>0?tick/period:tick)+j)%count;
        auto &a=q[i];
        if(a.used && a.sink && !a.routed && !a.gated) { a.taken=true; delivered++; }
        if(period>0 && tick%period==0 && a.source && !a.response &&
           (!limit || tick<limit) && grant(i)) injected++;
    }
    }
    // Commit simultaneously. Each transfer consumes exactly one upstream flit.
    idle++;
    for(int i=0;i<count;i++){
        auto &a=q[i];
        a.stalled=a.used && !a.taken;
        if(a.stalled) a.blocked++;
        if(a.pushed || a.taken) idle=0;
        full[a.link]=false;
        if(nf && a.pushed)slots[base[i]+(head[i]+a.used)%a.capacity]=pending[i];
        if(nf && a.taken)head[i]=(head[i]+1)%a.capacity;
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
    auto &a=q[i];
    return field==0?a.used:field==1?a.capacity-a.used:field==2?a.sent:
           field==3?a.received:field==4?a.blocked:field==6?int(available(i)):int(a.stalled);
}
}
