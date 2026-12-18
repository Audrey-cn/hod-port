#pragma once
#include "../core/cooperative.hpp"
#include <sstream>
namespace all26 {
using namespace native19;
constexpr int ticks=420;
inline void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
inline int hero(int group,int seat){
    for(int a=0;a<12;++a)for(int b=0;b<12;++b)
        if(dual25::select(a,b)==group*3+seat/2)return seat%2?b:a;
    throw std::runtime_error("missing pair");
}
inline Input input(int t){
    return t==20?unpack(Union|512,Union|512):Input{};
}
struct Audit {
    int group;
    int peak[3]{},first[3]{},ready[3]{},last[3]{};
    sync20::Digest trajectory{};
    explicit Audit(int g):group(g){}
    void step(Coop& c){
        int t=c.world.ticks;
        if(t==23)for(int i=0;i<6;++i){
            auto& l=c.links[i];
            require(l.active&&l.partner==(i^1)&&l.action==group*3+i/2,"pair");
            require(c.player(i).mp==40,"MP");
        }
        for(int k=0;k<3;++k)for(auto& s:c.player(k*2).spells.active)if(s.family==9){
            require(s.phase==group*3+k,"wrong shot");
            if(s.parts.empty())continue;
            if(!first[k])first[k]=t;
            if(s.canHit()&&!ready[k])ready[k]=t;
            last[k]=t;
            peak[k]=std::max(peak[k],int(s.parts.size()));
        }
        auto h=c.digest();trajectory.add(h>>32);trajectory.add(h);
    }
    std::string report(){
        std::ostringstream r;r<<"set="<<group<<" seats=6 ticks="<<ticks;
        for(int k=0;k<3;++k){
            // P27 R3: controller lifetimes are no longer truncated to the
            // 420-tick test window (id0 360 after release, id2 waits for an
            // external cancel). Require only that emission/contact happened
            // inside the window and stayed stable for all peers.
            require(first[k]==71&&ready[k]>=first[k]&&last[k]>=ready[k],"emission");
            if(group*3+k==2)require(last[k]<ticks,"wave never released after pair unlock");
            r<<" sp"<<group*3+k<<"="<<first[k]<<"/"<<ready[k]<<"/"<<last[k]<<"/"<<peak[k];
        }
        r<<" trajectory="<<std::hex<<trajectory.value;
        return r.str();
    }
};
inline std::string replay(int g,const stage18::Bytes& set,const stage18::Bytes& hit){
    Coop team(Play(set,hit,false,3,hero(g,0)));
    for(int k=1;k<6;++k)team.join(hero(g,k));
    Audit a(g);
    for(int t=0;t<ticks;++t){
        std::array<Input,6> in;in.fill(input(t-2));
        team.advance(in);a.step(team);
    }
    return a.report();
}
}
