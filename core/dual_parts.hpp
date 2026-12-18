#pragma once
#include "dual_motion.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dual25 {

// Each index is local to its subtype. A part owns its age, hit latch and
// origin even when another effect in the same activation ends early.
inline int lastTick(int id,int lock){
    switch(id){
    case 3:return 150+42;
    case 4:return 210;
    case 5:return 240;
    case 7:return 300;
    case 8:return 102;
    default:return lock;
    }
}
inline float sample(int seed,int j){
    // Deterministic substitute for the original object-handle RNG.
    auto w=std::uint32_t(seed)*0x9e3779b9u+std::uint32_t(j)*0x85ebca6bu;
    w^=w>>16;w*=0x7feb352du;w^=w>>15;
    return (w&0xffff)/65535.f;
}
inline float rise(int t,int ticks){return std::clamp(float(t)/ticks,0.f,1.f);}
inline float swell(int ticks){
    // Deterministic first-second sine samples, one per simulation step.
    constexpr float q[]={
        0.000000000f,0.026176948f,0.052335956f,0.078459096f,0.104528463f,0.130526192f,
        0.156434465f,0.182235525f,0.207911691f,0.233445364f,0.258819045f,0.284015345f,
        0.309016994f,0.333806859f,0.358367950f,0.382683432f,0.406736643f,0.430511097f,
        0.453990500f,0.477158760f,0.500000000f,0.522498565f,0.544639035f,0.566406237f,
        0.587785252f,0.608761429f,0.629320391f,0.649448048f,0.669130606f,0.688354576f,
        0.707106781f,0.725374371f,0.743144825f,0.760405966f,0.777145961f,0.793353340f,
        0.809016994f,0.824126189f,0.838670568f,0.852640164f,0.866025404f,0.878817113f,
        0.891006524f,0.902585284f,0.913545458f,0.923879533f,0.933580426f,0.942641491f,
        0.951056516f,0.958819735f,0.965925826f,0.972369920f,0.978147601f,0.983254908f,
        0.987688341f,0.991444861f,0.994521895f,0.996917334f,0.998629535f,0.999657325f,1.f};
    return q[std::clamp(ticks,0,60)];
}

// One entry for each of the two P14 class-11 events. Timing starts with the
// first update after release. The two sides may create different children.
template<class Field>void advance(Field& s){
    const int t=s.age-releaseTick;
    if(t<0)return;
    auto& parts=s.parts;
    for(auto& p:parts)++p.age;
    std::erase_if(parts,[](const Part& p){return !p.live();});
    const int stop=s.ttl-releaseTick;
    const float foot=s.originY+20;
    for(int n=0;n<2;++n){
        const int v=n?1-s.lane:s.lane;
        const int dir=n?-s.dir:s.dir;
        const float x=s.originX+(n?s.dir*24:0);
        auto add=[&](int kind,int index,int ttl,float px,float py,float rx,float ry)->Part&{
            auto& p=parts.emplace_back();
            p.kind=kind;p.variant=v;p.index=index;p.ttl=std::min(ttl,stop-t);
            p.x=p.ox=px;p.y=p.oy=py;p.rx=rx;p.ry=ry;
            p.hits=kind<0?0:s.bounces;
            return p;
        };
        auto charge=[&](int until){
            if(!t)add(-1,0,until,x,s.originY,0,0);
        };
        switch(s.phase){
        case 0: // Grand Cross. Parent state 2 opens the eight handles at +724.
            if(!t)add(0,0,stop,x,foot-50,0,0).hits=0;
            if(t==17)for(int i=0;i<8;++i){
                auto& p=add(1,i,stop-t,x+90,foot,30,65);
                p.nextHit=12;
            }
            break;
        case 1: // Bloody Cross, vertical and horizontal strokes of the model.
            if(!t){
                add(0,0,stop,x,s.originY,12,24).nextHit=30;
                add(1,1,stop,x,s.originY,24,12).nextHit=30;
            }
            break;
        case 2: // 8251E978 supplies three circles from the 96-wide controller.
            if(!t)for(int i=0;i<3;++i)add(i?1:0,i,stop,x,foot+16,0,0);
            break;
        case 3: // 8254F790, 50 subweapon launches per controller.
            charge(3);
            if(t>0&&t<=150&&t%3==0){
                const int j=t/3-1,k=2*(50*v+j);
                auto& p=add(1,j,42,x+dir*(8+16*sample(s.serial,k)),
                            foot-18+13*sample(s.serial,k+1),8,3);
                p.vx=dir*10.f;p.hits=1;
            }
            break;
        case 4: // 8254FDB0, countdown then four 90-degree arms.
            charge(62);
            if(t==62)for(int i=0;i<4;++i){
                auto& p=add(1,i,stop-t,x,foot,15,15);
                p.vx=i==0?1.f:i==2?-1.f:0;
                p.vy=i==1?1.f:i==3?-1.f:0;
            }
            break;
        case 5: // 8254B7F0, hammer shaft and three rays 120 degrees apart.
            charge(62);
            if(t==62)for(int i=0;i<4;++i){
                auto& p=add(i?1:0,i,stop-t,x,foot-16,0,0);
                p.vx=i==1?1.f:(i==0?0:-.5f);
                p.vy=i==0?-1.f:i==2?.8660254f:i==3?-.8660254f:0;
                p.nextHit=15;
            }
            break;
        case 6: // 82518290 creates one SP06 controller, once.
            charge(1);
            if(t==1)add(0,0,stop-t,x+dir*12,foot-12,12,12).nextHit=12;
            break;
        case 7: // Phlegethon, independently advancing strips on each side.
            if(!t)add(0,0,210,x,foot-15,15,15);
            if(t>0&&t<=210&&t%9==0){
                int k=t/9;
                add(1,k,90,x+dir*k*15.f,foot-15,15,15);
            }
            break;
        case 8:{ // 8250A450, 12 symmetric pairs and a single last ray.
            charge(1);
            constexpr int at[]={1,5,8,12,15,19,22,26,29,33,36,40,43};
            constexpr float cs[]={.7071068f,.8314696f,.9238795f,.9807853f,1,
                 .9807853f,.9238795f,.8314696f,.7071068f,.5555702f,.3826834f,.1950903f,0};
            constexpr float sn[]={-.7071068f,-.5555702f,-.3826834f,-.1950903f,0,
                 .1950903f,.3826834f,.5555702f,.7071068f,.8314696f,.9238795f,.9807853f,1};
            for(int j=0;j<13;++j)if(t==at[j])for(int i=0;i<(j==12?1:2);++i){
                auto& p=add(1,j*2+i,36,x+dir*12,foot,6,6);
                p.vx=(i?1:-1)*cs[j]*4;p.vy=sn[j]*4;
            }
            break;
        }
        }
    }
    for(auto& p:parts){
        if(p.kind<0)continue;
        const int a=p.age;
        switch(s.phase){
        case 0:
            if(p.kind){
                constexpr float q[]={1,.7071068f,0,-.7071068f,-1,-.7071068f,0,.7071068f};
                int j=(p.index+a/12)%8;
                float u=(a%12)/12.f;
                auto wave=[&](int k){return q[k%8]*(1-u)+q[(k+1)%8]*u;};
                p.x=p.ox-90+90*wave(j);p.y=p.oy-50+32*wave(j+6);
            }
            break;
        case 1:{
            float r=rise(a,30)*rise(p.ttl-a,12);
            float facing=(p.variant==s.lane?s.dir:-s.dir);
            p.x=p.ox+facing*std::min(50.f,std::max(0,a-30)*250.f/60);
            p.y=p.oy-64*rise(a,60);
            p.rx=(p.index?64:14)*r;p.ry=(p.index?14:88)*r;
            break;
        }
        case 2:{
            const float scale=swell(a+1);
            p.x=p.ox+(p.index==1?24:p.index==2?-24:0);
            p.y=p.oy-(p.index?12:24)-16*scale;
            p.rx=p.ry=72*scale;
            break;
        }
        case 3:case 8:
            p.x=p.ox+a*p.vx;p.y=p.oy+a*p.vy;
            break;
        case 4:case 5:{
            float length=(s.phase==4?168:144)*rise(a+1,24);
            float thick=s.phase==4?15:15*rise(a,30);
            p.x=p.ox+.5f*p.vx*length;p.y=p.oy+.5f*p.vy*length;
            p.rx=.5f*std::abs(p.vx)*length+std::abs(p.vy)*thick;
            p.ry=.5f*std::abs(p.vy)*length+std::abs(p.vx)*thick;
            break;
        }
        case 6:
            p.rx=12+72*rise(a,30);p.ry=12+48*rise(a,30);
            p.y=p.oy+12-p.ry;
            break;
        default:break;
        }
    }
}
} // namespace dual25
