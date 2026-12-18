#pragma once

#include "spells.hpp"

namespace dual25 {

// P14 sub_8244FBC0 and sub_8244FD40 index by persistent game IDs.
// Keep the initiator first. In particular, 6+7 and 7+6 differ.
inline constexpr int select(int heroA,int heroB){
    constexpr int count=std::size(roster22::heroes);
    if(heroA<0||heroA>=count||heroB<0||heroB>=count)return -1;
    int a=roster22::heroes[heroA].id,b=roster22::heroes[heroB].id;
    if(a<1||a>9||b<1||b>9)return 8;
    if(a==6)return 6;
    if(a==7)return b==3?3:7;
    if(a==8)return 5;
    if(b==6)return a>=3&&a<=5?4:6;
    if(b==7)return a==3?3:(a==4||a==5?4:7);
    if(b==8)return a>=3&&a<=5?4:5;
    if(a==9||b==9)return 8;
    if(a<=2&&b<=2)return a==b?8:2;
    return a<=2||b<=2?1:0;
}

struct Program {int power,mp,hits,interval,ticks;};
#include "../roster/private/dual.inc"
static_assert(std::size(programs)==9);

inline constexpr bool valid(int id){return id>=0&&id<9;}
inline constexpr int cost(int id){return valid(id)?programs[id].mp:0;}
inline constexpr int duration(int id){return valid(id)?programs[id].ticks:0;}

// Only the lead owns the shared attack. Coop pays the two players after the
// cast succeeds. Reusing ordinary skill art never consumes a solo instance.
inline bool cast(world22::Spells& spells,int id,float x,float y,int dir,int heroA=-1){
    if(!valid(id)||!spells.room()||spells.serial>=108000||
       !std::isfinite(x)||!std::isfinite(y)||(dir!=1&&dir!=-1))return false;
    if(heroA< -1||heroA>=int(std::size(roster22::heroes)))return false;
    auto p=programs[id];
    const int first=heroA<0?3:roster22::heroes[heroA].id;
    auto shot=dispatch(id,true,first);
    world22::Spell s;
    s.serial=++spells.serial;s.family=9;s.phase=id;s.dir=dir;
    s.effect=shot.skill;s.lane=shot.variant;
    s.nextHit=releaseTick;s.damage=p.power;s.repeat=p.interval;
    // P27 R3: UNON character action lock is stored separately from the
    // effect controller lifetime (which can outlive the lock or, for id2,
    // wait indefinitely for an external cancel signal).
    s.lockTicks=p.ticks;
    s.ctrlState=1;s.ctrlStateAt=0;s.ctrlReady=false;s.cancelPending=false;s.cancelAt=-1;
    s.ctrlStop=lastTick(id,p.ticks);
    if(id==2){s.ctrlState=0;s.ctrlStop=indefiniteTicks;}
    if(id==3){s.ctrlStop=153;} // controller stops at153; children live to192
    s.ttl=releaseTick+(id==3?lastTick(id,p.ticks):s.ctrlStop);
    s.bounces=p.hits;
    s.x=s.originX=x;s.y=s.originY=y;
    spells.active.push_back(std::move(s));
    return true;
}
} // namespace dual25
