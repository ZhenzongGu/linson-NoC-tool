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
int channel(int link,int capacity,int source,int sink,int shared) {
    if(count>=Channels || link<0 || link>=Links || capacity<1 || capacity>4096) return -1;
    auto &a=q[count];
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
    // Commit simultaneously. Each transfer consumes exactly one upstream flit.
    idle++;
    for(int i=0;i<count;i++){
        auto &a=q[i];
        a.stalled=a.used && !a.taken;
        if(a.stalled) a.blocked++;
        if(a.pushed || a.taken) idle=0;
        full[a.link]=false;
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
