#pragma once
// Only linked by "build.sh trial" and host verification.
// The fixture places the player in a room and accelerates the tail of
// each health pool. The production step owns damage, forms, death,
// collision, chest eligibility, award, UI, audio and persistence.
#include "../app/runtime.hpp"
namespace trial23 {
using namespace native19;
inline topology19::Body gold(const Play& p){
    for(auto& a:p.props.list)if(a.kind==stage20::Kind::Chest&&a.type==4)return {a.x,a.y+32,0,0,true};
    throw std::logic_error("no gold");
}
inline void enter(Play& p){
    auto& r=p.raid;
    int y=int(r.baseY),dir=r.dir;
    float best=1e6;
    for(int dx=-175;dx<=175;dx+=4){
        int x=int(r.x)+dx;
        auto floor=p.map.floor(x,y-48,y+16);
        if(!floor||!r.inRoom(p.map,x,*floor)||p.map.wall(x,*floor-20))continue;
        float dist=std::abs(dx-dir*125)+std::abs(*floor-y);
        if(dist<best){best=dist;p.foot={float(x),float(*floor),0,0,true};}
    }
    if(best==1e6)p.foot=gold(p);
    p.dir=p.foot.x>r.x?-1:1;p.camera();
}
inline Input input(Play& p){
    int t=p.ticks;
    auto& r=p.raid;
    if(r.dead()){
        p.foot=gold(p);
        return unpack(Interact,Interact);
    }
    unsigned k=t==18||t==125?Skill:t==32?Jump:t==48||t==97?Strike:0u;
    if(t>225&&r.vulnerable()){
        auto hit=r.target();
        if(!hit.w)hit=r.limb();
        r.damage(hit,r.maxHp,0,-1);
    }
    if(t>500)throw std::logic_error("trial timeout");
    return unpack(k,k);
}
}
