#pragma once
#include "../base/stage.hpp"
#include "pouch.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace p21 {

class Walls {
    struct Shape { int index,w,h; };
    inline static constexpr Shape shapes[]={
#include "../private/wall.inc"
    };
    static int field(stage18::Bytes p,size_t offset) {
        std::uint32_t n=0;
        for(int i=0;i<4;++i)n=(n<<8)|p[offset+i];
        if(n>0x7fffffffu)throw std::invalid_argument("invalid wall field");
        return int(n);
    }
public:
    struct Wall {
        // x,y and the block dimensions are aligned to HIT2 cells.
        // The DDS origin and exact damage rectangle are independent.
        int x,y,index,id,drawX,drawY,left,top,right,bottom;
        int brokenAt=-1;
        bool taken=false;
        int width() const {return ((right+15)&~15)-x;}
        int height() const {return ((bottom+15)&~15)-y;}
        int dropX() const {return left+(right-left)/2;}
        int dropY() const {return bottom;}
    };

    std::vector<Wall> list;
    explicit Walls(const stage18::Stage& stage,int mapWidth=4320,int mapHeight=2432) {
        if(mapWidth<=0||mapHeight<=0)throw std::invalid_argument("invalid map size");
        for (const auto& r : stage.requests()) {
            if (r.raw_name!="attackBreakWall" || !r.enabled(false)) continue;
            auto* pl=std::get_if<stage18::Placed>(&r.body);
            if(!pl)throw std::invalid_argument("bad wall request");
            stage18::Bytes p(pl->params);
            if(p.size()!=12&&p.size()!=28&&p.size()!=36)
                throw std::invalid_argument("invalid wall stride");
            int bank=field(p,0),local=field(p,4),id=field(p,8);
            if(bank>0xffff||local>255||(id && !Pouch::known(id)))
                throw std::invalid_argument("unknown wall bank or reward");
            int index=bank*256+local;
            auto* s=std::find_if(std::begin(shapes),std::end(shapes),[&](auto& a){return a.index==index;});
            if(s==std::end(shapes))throw std::invalid_argument("missing wall surface");
            int x=pl->origin.x,y=pl->origin.y;
            if(x<0||y<0||x+s->w>mapWidth||y+s->h>mapHeight)
                throw std::invalid_argument("wall outside map");
            int l=0,t=0,rr=s->w,b=s->h;
            if(p.size()>=28) {
                l=field(p,12);t=field(p,16);rr=field(p,20);b=field(p,24);
                if(l>=rr||t>=b||rr>s->w||b>s->h)
                    throw std::invalid_argument("invalid wall bounds");
                // The final two words of the 36-byte variant remain in SET.
            }
            list.push_back({(x+l)&~15,(y+t)&~15,index,id,x,y,x+l,y+t,x+rr,y+b});
        }
    }

    int strike(float l,float t,float w,float h,int tick) {
        if (!std::isfinite(l)||!std::isfinite(t)||!std::isfinite(w)||!std::isfinite(h)
            ||w<=0||h<=0||tick<0)throw std::invalid_argument("invalid wall strike");
        for(size_t i=0;i<list.size();++i){
            Wall& q=list[i];
            if(q.brokenAt<0 && l<q.right && q.left<double(l)+w &&
               t<q.bottom && q.top<double(t)+h){
                q.brokenAt=tick;
                return int(i);
            }
        }
        return -1;
    }

    int pickup(float x,float y,int tick) {
        if(!std::isfinite(x)||!std::isfinite(y)||tick<0)
            throw std::invalid_argument("invalid wall pickup");
        for(size_t i=0;i<list.size();++i){
            Wall& q=list[i];
            if(!q.id||q.brokenAt<0||q.taken||tick-q.brokenAt<6)continue;
            if(std::abs(double(x)-q.dropX())>24 || q.dropY()<double(y)-44 || q.dropY()>double(y)+10)continue;
            q.taken=true;
            return int(i);
        }
        return -1;
    }

    bool solid(int x,int y) const {
        for(const auto& q:list)if(q.brokenAt<0 && x>=q.x && x<q.x+q.width()
                                  && y>=q.y && y<q.y+q.height())return true;
        return false;
    }
};
}
