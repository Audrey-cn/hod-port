#pragma once
#include "runtime.hpp"
namespace native19 {
// Only spatial state is interpolated for high-refresh presentation. Handles,
// mutations, animation key selection and all contact tests stay at 60 Hz.
struct Motion {
    struct XY {float x,y;};
    XY hero{};
    std::vector<XY> mobs,ambient,platforms;
    int tick=-2,zoom=-1;
    void before(const Play& p) {
        hero={p.foot.x,p.foot.y};tick=p.ticks;zoom=p.zoom;
        mobs.clear();ambient.clear();platforms.clear();
        for(auto& m:p.mobs)mobs.push_back({m.foot.x,m.foot.y});
        for(auto& a:p.others.active)ambient.push_back({a.x,a.y});
        for(auto& f:p.floors.items())platforms.push_back({f.x,f.y});
    }
    float fraction(const Play& p,int64_t remainder,int hz) const {
        if(hz<=60||p.frozen()||tick+1!=p.ticks||zoom!=p.zoom)return 1.f;
        return std::clamp(float(remainder)*1.e-9f,0.f,1.f);
    }
    static XY blend(XY a,float x,float y,float t) {
        if(t>=1 || std::abs(a.x-x)>16 || std::abs(a.y-y)>16)return {x,y};
        return {a.x+(x-a.x)*t,a.y+(y-a.y)*t};
    }
    static XY sample(const std::vector<XY>& points,size_t index,float x,float y,float t) {
        return index<points.size()?blend(points[index],x,y,t):XY{x,y};
    }
};
}
