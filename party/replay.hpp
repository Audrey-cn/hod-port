#pragma once
#include "../lan/view.hpp"
#include <sstream>
// Host and ARM64 QA only. The manual build has no test entry point.
namespace replay25 {
using namespace native19;
using lan24::LocalView;
inline void verify(bool condition){if(!condition)throw std::runtime_error("party replay diverged");}
inline Input sample(int i,int tick){
    // Chapter 6, default SET. Both players race for the same blue coffer.
    // No state edits or interpolated positions. Other four players stay home.
    if(i>=2)return tick==50?unpack(Union|512,Union|512):Input{};
    unsigned v=tick<993?128:0;
    for(int t:{143,208,286,364,442})if(tick==t)v|=Jump;
    if(tick==992)v|=Interact;
    if(i==1&&tick==3240)v|=Strike;
    if(i==0&&tick==3260)v|=Interact;
    if(i==0&&tick==3280)v|=Union|512;
    if(i==1&&tick==3283)v|=Union;
    return unpack(v,v&~(tick&&tick<993?128u:0u));
}
struct Audit {
    int death=0,water=0,bone=0,revived=0,dual=0,release=0,casts=0,ticks=0;
    void step(Coop& team){
        auto& p=team.world;auto& q=team.player(1);int t=p.ticks;
        verify(++ticks==t&&!q.water);
        if(t==53){
            for(int i=2;i<6;++i){verify(team.links[i].active&&team.player(i).mp==40);casts+=team.player(i).spells.serial;}
            verify(casts==2);
        }
        if(p.water&&!water){water=t;verify(!p.pouch.count(0xd0016));}
        if(!q.hp&&!death){death=t;verify(team.links[1].spirit&&team.links[1].transition==120);}
        if(!q.hp&&q.spells.serial&&!bone){verify(q.skeletonHp==100);bone=t;}
        if(death&&q.hp&&!revived){revived=t;verify(q.hp==303&&!p.water&&!team.links[1].spirit);}
        if(team.links[0].active&&!dual){
            dual=t;verify(team.links[1].partner==0&&team.links[0].partner==1);
            verify(p.mp==40&&q.mp==40&&p.spells.serial==1);
        }
        if(dual&&!release){
            verify(!p.spells.active.empty());
            auto& effect=p.spells.active.front();
            if(t<dual+48)verify(!effect.canHit()&&effect.parts.empty());
            else if(!effect.parts.empty()){verify(effect.age==49);release=t;}
        }
        if(t%50==0||t==3118||t==3284||t==3286){
            auto digest=team.digest();
            for(int i=0;i<6;++i){
                std::array<int,6> hp;for(int k=0;k<6;++k)hp[k]=team.player(k).hp;
                {
                    LocalView v(team,i,i%3,false,99);
                    verify(v.size()==6&&v.slot()==i&&v.scene().hp==hp[i]);
                    for(int k=0;k<6;++k)verify(v.member(k).hp==hp[k]);
                }
                verify(digest==team.digest());
            }
        }
    }
    std::string report(const Coop& c){
        std::ostringstream out;out<<"stage=6 seats=6 tick="<<ticks<<" spawnPairs="<<casts<<" blue="<<water<<" down="<<death
                 <<" bone="<<bone<<" revived="<<revived<<" fusion="<<dual<<" release="<<release<<" digest="<<std::hex<<c.digest();
        verify(ticks==3350&&casts==2&&water==995&&death>water&&bone>death+120&&revived==3263&&dual==3286&&release==3334);
        return out.str();
    }
};
inline std::string play(Coop& c){
    for(int i=1;i<6;++i)c.join(0);
    Audit a;
    for(int i=0;i<3350;++i){
        std::array<Input,6> in;
        for(int k=0;k<6;++k)in[k]=i<2?Input{}:sample(k,i-2);
        c.advance(in);a.step(c);
    }
    return a.report(c);
}
}
