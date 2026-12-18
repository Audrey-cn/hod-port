#pragma once
#include "dual_motion.hpp"
#include <algorithm>
#include <cmath>
namespace dual25 {
// A non-owning narrow-phase filter. Bound only for the duration of a query
// on one live Part. No pointers are stored in a scene or its rollback data.
struct Filter {
    const Part* p=nullptr;
    int phase=-1;
    template<class Spell> static Filter from(const Spell& s){
        if(s.family!=9||s.partIndex<0||s.partIndex>=int(s.parts.size()))return {};
        return {&s.parts[s.partIndex],s.phase};
    }
    bool allows(float x,float y,float w,float h)const {
        // The caller has already checked the world X and Y intervals.
        if(!p)return true;
        if(phase==2){
            const float dx=p->x-std::clamp(p->x,x,x+w);
            const float dy=p->y-std::clamp(p->y,y,y+h);
            return dx*dx+dy*dy<p->rx*p->rx;
        }
        if(phase!=5||!p->vx||!p->vy)return true;
        // Remaining two separating axes for a finite tilted lightning ray.
        // The half length is the vector from its emitter to its centre.
        const float dx=x+w*.5f-p->x,dy=y+h*.5f-p->y;
        const float ax=std::abs(p->vx),ay=std::abs(p->vy);
        float len=std::abs(p->x-p->ox)*ax+std::abs(p->y-p->oy)*ay;
        float thick=(p->rx-std::abs(p->x-p->ox))/ay;
        return thick>0&&std::abs(dx*p->vx+dy*p->vy)<len+.5f*(w*ax+h*ay)&&
               std::abs(dx*p->vy-dy*p->vx)<thick+.5f*(w*ay+h*ax);
    }
};
} // namespace dual25
