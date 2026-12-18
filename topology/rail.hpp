#pragma once
#include "../base/stage.hpp"
#include <cmath>
#include <cstdint>
namespace topology19 {
// TU2 8239BEB8, 8239C918, 8239CA60. A rail owns a current node and a
// destination. Reversal is applied at the node, not at a guessed period.
struct RailMotion {
    float x=0,y=0,speed=0;
    int target=-1,direction=1;
    bool loop=false,active=true;
    void next(int at,int count){
        if(at<0||count<2){target=-1;return;}
        target=at+direction;
        if(target<0||target==count){
            if(loop)target=target<0?count-1:0;
            else{direction=-direction;target=at+direction;}
        }
    }
    void init(std::span<const stage18::Point> points,stage18::Point fallback,int n,bool cyc,bool motion){
        speed=std::abs(float(n));direction=n<0?-1:1;loop=cyc;active=motion;
        int at=points.empty()?-1:direction<0&&!loop?int(points.size())-1:0;
        auto p=at<0?fallback:points[at];x=float(p.x);y=float(p.y);
        next(at,int(points.size()));
    }
    void receive(int event,bool level){
        if(event==521)active=!active;
        else if(event==522)active=level;
    }
    // 8239C2D0, 82454930: preserve single precision at the same boundaries
    // as ReX. One reciprocal-square-root correction and two reciprocal
    // corrections precede normalizing the vector. Compute its length once.
    void step(std::span<const stage18::Point> points){
        if(target<0||!active)return;
        float remaining=speed*(1.f/60);
        while(remaining>0){
            const auto& to=points[target];
            float dx=to.x-x,dy=to.y-y;
            float squared=dx*dx+dy*dy,dist=0;
            if(squared>0){
                float r=1.f/std::sqrt(squared);
                r+=r*(.5f-(squared*.5f)*(r*r));
                dist=squared*r;
            }
            if(dist>remaining){
                float f=1.f/dist;
                f+=f*(1.f-dist*f);f+=f*(1.f-dist*f);
                x+=(dx*f)*remaining;y+=(dy*f)*remaining;
                break;
            }
            x=to.x;y=to.y;remaining-=dist;
            next(target,int(points.size()));
        }
    }
};
}
