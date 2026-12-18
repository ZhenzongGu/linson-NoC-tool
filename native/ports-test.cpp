#include "kernel.hpp"
#include <cassert>
#include <memory>
int main(){
    for(int mode=0;mode<3;mode++)for(int setup=0;setup<4;setup++){
        auto sim=std::make_unique<Kernel>();
        auto& k=*sim;
        k.channel(0,4,0,0,0);
        k.channel(setup==1||setup==2?1:0,4,0,0,0);
        k.channel(2,1,0,1,0);
        k.channel(setup==2?2:3,1,0,1,0);
        for(int i=0;i<2;i++){
            k.q[i].used=1;k.injected++;
            k.relation(i,i+2,0);
            if(mode){
                k.flow(0,1,1,1,1);k.hop(i);k.hop(i+2);
                k.slots[k.base[i]]=k.flows[i].start;
                k.flows[i].sent=1;
                if(mode==2)k.instruction(0,-3,i,i,i+2,0);
            }
        }
        if(setup==3)k.full[2]=true; // first VC blocked by shared Ready
        k.step(1,0);
        assert(k.q[0].received+k.q[1].received==(setup<2?2:1));
        if(setup<2)assert(k.q[2].sent==1&&k.q[3].sent==1);
        if(setup==3)assert(k.q[1].received==1);
        k.step(1,0);
        assert(k.q[0].received+k.q[1].received==2);
    }
    puts("12 port arbitration tests passed");
}
