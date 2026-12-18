#pragma once
#include "dual_motion.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dual25 {

// P27 R2/R3 original controller stop/emit ticks (P14 fixtures):
//   id 0 sub_82524380/24208: state1 t1..16, state2 t17 opens eight children,
//        state3 t258..358, state4 sets byte23=1 at t360 (fixture byte688=1
//        at t18). Non-empty child handles block state3 until all byte409=1;
//        byte688 seen at T gives state3=max(258,T+240) unless byte365 cancel
//        is pending, which starts state3 immediately once children are done.
//   id 1 sub_82510768: state2 t30, state3 t211, byte23 t223; byte365 cancel
//        starts state3 at max(31,cancel tick), stop state3+12.
//   id 3 sub_8254F790: last spawn t150, controller byte23 at t153; the last
//        child expires at t192 (independent child lifetime).
//   id 4 sub_8254FDB0: timer392>3.5 s (0x821ca2ac) first at t211.
//   id 5 sub_8254B7F0: timer396>4.0 s (0x821c070c) first at t241; at t181
//        four children get +532=1.  sub_8254CE38 field480 curves: child0
//        quadratic 1-(k(k+1)/2-1)/60 to zero at t192, children1..3 linear
//        1-k/60 to zero at t241 (all children live to that endpoint).
//   id 6 sub_82518290: spawns one child at t1; original stop waits on child
//        controller (lock 180 retained as recorded approximation).
//   id 7 sub_8252E750: state1 t1, state2 t39, empty-list stop t40; state2->3
//        at t39+300 while lists stay non-empty, state3 waits until both node
//        lists empty to set byte23; byte365 starts state3, 60 s fallback
//        (0x821c3000) stops after t3601.  Node distances/terrain broadcast
//        are evaluated by the list update helpers (sub_82530138/30748).
//   id 8 sub_8250A450/0A690: byte23=1 at t104; children expire independently.
inline constexpr int clockFallbackTicks=3601;
inline constexpr int indefiniteTicks=108000;
inline int lastTick(int id,int lock){
    switch(id){
    case 0:return 360;
    case 1:return 223;
    case 2:return indefiniteTicks;
    case 3:return 150+42;
    case 4:return 211;
    case 5:return 241;
    case 6:return lock;
    case 7:return clockFallbackTicks;
    case 8:return 104;
    default:return lock;
    }
}
// sub_8254B7F0: timer396>3.0 s (0x821be748) first at update tick 181 writes
// +532=1 on the four child shot objects. The child update sub_8254CE38 then
// shrinks field480: child0 (field488=1) follows a quadratic 1-(k(k+1)/2-1)/60
// curve to zero in 11 updates (ticks 182..192); children 1..3 (field488=0)
// overwrite field480 to 1 and subtract 1/60 per update, reaching zero at tick
// 241, the same tick the controller requests stop through vtable+88
// (sub_8249C270 sets byte364=1).
inline constexpr int hammerEndTick=181;
inline float hammerShrink(int t,int index){
    if(t<=hammerEndTick)return 1.f;
    const int k=t-hammerEndTick;
    if(index==0){
        const float used=float(k*(k+1)/2-1)/60.f;
        return std::clamp(1.f-used,0.f,1.f);
    }
    return std::clamp(1.f-float(k)/60.f,0.f,1.f);
}
inline float sample(int seed,int j){
    // Deterministic substitute for the original object-handle RNG.
    auto w=std::uint32_t(seed)*0x9e3779b9u+std::uint32_t(j)*0x85ebca6bu;
    w^=w>>16;w*=0x7feb352du;w^=w>>15;
    return (w&0xffff)/65535.f;
}
inline float rise(int t,int ticks){return std::clamp(float(t)/ticks,0.f,1.f);}
// Shared original resource keys used by party/graphics.inc.  These are the
// SP00 mesh (0) and SP01..08 clip keys derived by party/art.py from the
// supplied OPD/archive assets; they are not redrawn or chapter-specific.
inline int resourceKey(int phase,const Part& b){
    switch(phase){
    case 0:return 0; // SP00 holy cross mesh
    case 1:return 100; // SP01 layers 100/101/102/103
    case 2:return b.index==0?201:200; // 200 wave surface, 201 core
    case 3:return 300; // p_uy00 frame 15
    case 4:return b.kind<0?402:400; // 400..413 charge/arms
    case 5:return b.kind<0?502:500; // 500..523 charge/rays
    case 6:return b.kind<0?602:600; // 600..611 ice/shards
    case 7:return b.kind?700:704;
    case 8:
        if(b.age<5)return 800;
        if(b.age<b.ttl-15)return 801;
        return 802;
    default:return -1;
    }
}
inline int resourceFrame(int phase,const Part& b){
    if(phase==8){
        const int id=resourceKey(phase,b);
        return id==800?b.age:id==801?b.age-5:b.age+15-b.ttl;
    }
    if(phase==3)return 15;
    return b.age;
}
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
// Controller/child/damage/visual state are all independent:
//   s.ctrlState / ctrlStateAt / ctrlStop  controller state and destroy tick
//   Part::ttl                             child visual/object lifetime
//   Part::damageOpen / hitEnd / hits      damage window
template<class Field>void advance(Field& s){
    const int t=s.age-releaseTick;
    if(t<0)return;
    auto& parts=s.parts;
    for(auto& p:parts)++p.age;
    std::erase_if(parts,[](const Part& p){return !p.live();});
    const float foot=s.originY+20;

    auto trimParts=[&](int stopTick){
        const int remaining=std::max(0,stopTick-t);
        for(auto& p:parts){
            if(!p.live())continue;
            const int maxTtl=p.age+remaining;
            if(p.ttl>maxTtl)p.ttl=maxTtl;
            if(stopTick<=t)p.destroy();
        }
    };
    auto closeAllDamage=[&](){
        for(auto& p:parts)p.closeDamage();
    };
    auto enterState=[&](int state,int at,int stopTick){
        s.ctrlState=state;s.ctrlStateAt=at;s.ctrlStop=stopTick;
        s.ttl=releaseTick+stopTick;
        closeAllDamage();
        trimParts(stopTick);
    };
    auto stopController=[&](int at){
        s.ctrlStop=at;s.ctrlState=std::max(s.ctrlState,4);
        s.ttl=0;
    };
    auto listsEmpty=[&](){
        for(auto& p:parts)if(p.kind>=0&&p.live())return false;
        return true;
    };

    // ---- controller state updates (before this tick's spawns) ----
    if(s.phase==0){
        if(t==0){s.ctrlState=1;s.ctrlStateAt=1;}
        if(t==17&&s.ctrlState<2){s.ctrlState=2;s.ctrlStateAt=17;}
        if(t>=18&&s.ctrlState==2&&!s.ctrlReady){
            int arms=0;
            for(const auto& p:parts)if(p.kind==1&&p.live())++arms;
            if(arms>=16){s.ctrlReady=true;s.ctrlReadyAt=t;}
        }
        if(s.ctrlState==2&&s.ctrlReady){
            if(s.cancelPending){
                if(s.cancelAt<0)s.cancelAt=t;
                enterState(3,t,t+102);
            }else{
                const int due=std::max(258,s.ctrlReadyAt+240);
                if(t>=due)enterState(3,due,due+102);
            }
        }
        if(s.ctrlState==3&&t>=s.ctrlStateAt+101){s.ctrlState=4;s.ctrlStateAt=t;}
    }else if(s.phase==1){
        if(t==30&&s.ctrlState==1){s.ctrlState=2;s.ctrlStateAt=30;}
        if(s.ctrlState==2&&s.cancelPending&&t>30&&t<211){
            if(s.cancelAt<0)s.cancelAt=t;
            enterState(3,t,t+12);
        }else if(s.ctrlState==2&&t>=211&&t<223){
            enterState(3,211,223);
        }
    }else if(s.phase==2){
        if(t==0)s.ctrlState=0;
        if(s.ctrlState==0&&t>=61){s.ctrlState=1;s.ctrlStateAt=61;}
        if(s.ctrlState==1&&t>=62&&s.cancelPending){
            if(s.cancelAt<0)s.cancelAt=t;
            enterState(2,t,t+120);
        }
        if(s.ctrlState==2&&s.ctrlStop&&t>=s.ctrlStop-1){/* last active tick */}
    }else if(s.phase==3){
        if(s.ctrlStop!=153)s.ctrlStop=153;
    }else if(s.phase==7){
        if(t==0){s.ctrlState=1;s.ctrlStateAt=1;}
        if(s.ctrlState<3&&s.cancelPending){
            if(s.cancelAt<0)s.cancelAt=t;
            s.ctrlState=3;s.ctrlStateAt=t;
        }else if(s.ctrlState==1&&t>=39){
            s.ctrlState=2;s.ctrlStateAt=39;
        }else if(s.ctrlState==2){
            if(t>s.ctrlStateAt&&listsEmpty())stopController(t);
            else if(t>=339){s.ctrlState=3;s.ctrlStateAt=t;}
        }else if(s.ctrlState==3){
            if((t>s.ctrlStateAt&&listsEmpty())||t>=clockFallbackTicks)stopController(t);
        }
    }

    // ---- spawns and per-side geometry ----
    for(int n=0;n<2;++n){
        const int v=n?1-s.lane:s.lane;
        const int dir=n?-s.dir:s.dir;
        const float x=s.originX+(n?s.dir*24:0);
        auto add=[&](int kind,int index,int ttl,float px,float py,float rx,float ry)->Part&{
            auto& p=parts.emplace_back();
            p.kind=kind;p.variant=v;p.index=index;p.ttl=ttl;
            p.x=p.ox=px;p.y=p.oy=py;p.rx=rx;p.ry=ry;
            p.hits=kind<0?0:s.bounces;
            p.hitEnd=0x3fffffff;p.damageOpen=true;p.destroyed=false;
            return p;
        };
        auto charge=[&](int until){
            if(!t)add(-1,0,until,x,s.originY,0,0);
        };
        const int stop=s.ttl-releaseTick;
        switch(s.phase){
        case 0: // Grand Cross. Parent state 2 opens eight handles at +724.
            if(!t)add(0,0,360,x,foot-50,0,0).hits=0;
            if(t==17)for(int i=0;i<8;++i){
                auto& p=add(1,i,360-17,x+90,foot,30,65);
                p.nextHit=12;
            }
            break;
        case 1: // Bloody Cross, vertical and horizontal strokes of the model.
            if(!t){
                const int life=std::max(1,s.ctrlStop-t);
                add(0,0,life,x,s.originY,12,24).nextHit=30;
                add(1,1,life,x,s.originY,24,12).nextHit=30;
            }
            break;
        case 2: // 8251E978 supplies three circles from the 96-wide controller.
            if(!t)for(int i=0;i<3;++i){
                const int life=s.ctrlState==2?0:indefiniteTicks;
                add(i?1:0,i,life?life:1,x,foot+16,0,0);
            }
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
            if(t==62&&s.ctrlState<4)for(int i=0;i<4;++i){
                auto& p=add(1,i,std::max(1,211-62),x,foot,15,15);
                p.vx=i==0?1.f:i==2?-1.f:0;
                p.vy=i==1?1.f:i==3?-1.f:0;
            }
            break;
        case 5: // 8254B7F0, hammer shaft and three rays 120 degrees apart.
            charge(62);
            if(t==62&&s.ctrlState<4)for(int i=0;i<4;++i){
                auto& p=add(i?1:0,i,241-62,x,foot-16,0,0);
                p.vx=i==1?1.f:(i==0?0:-.5f);
                p.vy=i==0?-1.f:i==2?.8660254f:i==3?-.8660254f:0;
                p.nextHit=15;
            }
            break;
        case 6: // 82518290 creates one SP06 controller, once.
            charge(1);
            if(t==1)add(0,0,std::max(1,stop-1),x+dir*12,foot-12,12,12).nextHit=12;
            break;
        case 7: // Phlegethon, independently advancing strips on each side.
            if(s.ctrlState<3){
                if(!t)add(0,0,210,x,foot-15,15,15);
                if(t>0&&t<=210&&t%9==0){
                    int k=t/9;
                    add(1,k,90,x+dir*k*15.f,foot-15,15,15);
                }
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

    // id5: +532=1 at tick181 on the four child shot objects ends their hit
    // window while the shrink curves continue to the tick241 endpoint.
    if(s.phase==5&&t>=hammerEndTick)
        for(auto& p:parts)if(p.kind>=0){p.hits=0;p.damageOpen=false;}

    // id7 node distance/terrain/cleanup: the original list helpers update
    // nodes every controller frame; expired child ttl removes them and empty
    // lists are detected by the state machine above.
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
            float scale=1.f;
            if(s.phase==5)scale=hammerShrink(t,p.index);
            float length=(s.phase==4?168:144)*rise(a+1,24)*scale;
            float thick=(s.phase==4?15:15*rise(a,30)*scale);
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
