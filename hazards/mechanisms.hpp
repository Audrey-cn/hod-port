#pragma once
#include <bit>
#include "pillar.hpp"
#include <array>
#include <limits>
#include "../base/stage.hpp"
#include "../topology/topology.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace stage20 {
using topology19::Body;
enum class Kind {Chest, Lever, Plate, Mirror, Hook, Bell, Gear, Pendulum, Floor, Fire, Rotor, Cog, Gate,
                  Horizontal, EnemyLock, Turn, Crumble, Crate, Painting, Frame, Mask,
                  SwingBlade, CeilingBlade, CeilingSpike, FallingCeiling, Maiden,
                  Lamp, Hand, Hammer, HitSwitch, Projector, Decoration, Cells, Rock};
// TU2 input 522 is a level, not an instruction to restart an animation.
// Advance once per simulation frame even when several seats touch a gate.
struct GateDrive {
    static constexpr float dt=1.f/60;
    int through=-1, signal=-1;
    float elapsed=0,position=0;
    uint8_t mode=1;
    bool direction=false,queued=false,requested=false;
    void send(bool on,int tick){requested=on;signal=tick;}
    void receive(bool boss,bool on){
        if(boss)direction=on;
        else if(direction!=on)queued=true;
    }
    void move(bool boss,float seconds,int origin,int travel,bool horizontal){
        if(boss){ // 823805C8, position is the remaining fraction, NOT pixels.
            if(mode==3){
                position=std::min(1.f,std::fma(dt,2.f,position));
                if(direction){elapsed=0;mode=2;}
            }else{
                position=std::max(0.f,std::fma(dt,-2.f,position));
                if(mode==2&&!direction){elapsed=0;mode=4;}
                else if(mode==4){
                    elapsed+=dt;
                    if(elapsed>=seconds){elapsed=0;mode=3;}
                }
            }
        }else{ // 823A55B0 (V), 823BC620 + 823BC700 (H).
            if(mode==1){
                if(queued){direction=!direction;queued=false;mode=2;elapsed=0;}
            }else if(mode==2){
                elapsed+=dt;
                float ratio=elapsed/(seconds>0?seconds:.05f);
                if(ratio>=1){ratio=1;elapsed=0;mode=horizontal?1:3;}
                position=std::fma(float(travel),direction?ratio:1-ratio,float(origin));
            }else{mode=1;elapsed=0;}
        }
    }
    void advance(int tick,bool boss,float seconds,int origin,int travel,bool horizontal){
        while(through<tick){
            bool resting=boss?((mode==3&&!direction&&position==1)||(mode==2&&direction&&position==0))
                             :(mode==1&&!queued);
            if(resting){
                if(signal<0||signal>tick){through=tick;return;}
                through=std::max(through,signal-1);
            }
            ++through;if(signal>=0&&signal<=through){receive(boss,requested);signal=-1;}
            move(boss,seconds,origin,travel,horizontal);
        }
    }
};
// 823A7E18, 82392850: switch throws in 0.2s with 0.1s lockout,
// foot plates press in 0.1s. The child signal is sent at full travel.
struct SwitchDrive {
    static constexpr float pose(bool plate,int age){
        float elapsed=0;
        for(int i=0;i<age;++i){
            elapsed+=GateDrive::dt;
            if(elapsed*(plate?10:5)>=1)return 1;
        }
        return elapsed*(plate?10:5);
    }
    static constexpr int delay(bool plate){
        int n=0;while(pose(plate,n)<1)++n;return n;
    }
};
// 823AAF48 reads the delay from SET. 823AB2A0 waits for the supporting
// body, then holds the collision disabled until action 0 finishes.
struct TurnDrive {
    static constexpr int animation=50; // p_yuka0.opd, action 0
    static constexpr int delay(float seconds){
        if(!(seconds>0))seconds=.15f;
        float t=0;
        for(int i=1;i<=108000;++i){t+=GateDrive::dt;if(t>=seconds)return i;}
        return 108001;
    }
    static constexpr int frame(int age,int wait){
        return age>=wait&&age<wait+animation?age-wait:-1;
    }
};
// 823925F0 + 82392850: footSwitch reads contact at the start of an update,
// presses in 0.1 s (6 ticks), and when the contact is gone releases in
// another 0.1 s.  Byte +252 prevents a new press until an idle update
// without contact; byte +236 (SET word 1) is the optional latch bit.
// The shipped SETs use word 1 = 0 (momentary), not a latched plate.
struct PlateDrive {
    enum Phase : uint8_t {Idle, Pressing, On, Releasing};
    enum Event : unsigned {Pressed = 1, ReleaseStarted = 2, TurnedOn = 4, TurnedOff = 8};
    static constexpr int delay = 6; // 0.1 s at 60 Hz
    Phase phase = Idle;
    int phaseTick = -1;
    int pressTick = -1;
    int idleTick = -1;
    bool flag = false;   // original byte +252
    bool active = false; // original byte +253
    unsigned update(bool contact, int sampleTick, int now, int lastContact) {
        if (phase == Pressing && now >= phaseTick + delay) {
            int due = phaseTick + delay;
            phase = On;
            phaseTick = due;
            active = true;
            return TurnedOn;
        }
        if (phase == Releasing && now >= phaseTick + delay) {
            int due = phaseTick + delay;
            phase = Idle;
            phaseTick = due;
            idleTick = due;
            active = false;
            return TurnedOff;
        }
        if (phase == Idle) {
            if (!contact) {
                flag = false;
            } else if (!flag) {
                flag = true;
                phase = Pressing;
                phaseTick = sampleTick;
                pressTick = sampleTick;
                return Pressed;
            }
        } else if (phase == On) {
            if (!contact) {
                // Pressing ignores contact; On first evaluates it on the
                // update after the 0.1 s press completes.
                phase = Releasing;
                phaseTick = std::max(lastContact + 1, phaseTick + 1);
                return ReleaseStarted;
            }
        }
        return 0;
    }
};
struct Object;
// 8239FCD8 + 8239FF40 + 823A03A8: furiko (pendulum blade).  The loader reads
// SET word0 = type (0..4), word4 = optional explicit length (0 selects the
// TU2 length table {96,160,224,288,224}), float8 amplitude degrees, float12
// period seconds and float16 initial phase in radians.  Position advances in
// the original order: phase += (2*pi/period)*dt;
// phase -= trunc(phase/(2*pi))*2*pi; swing = sin(phase)*amplitudeDeg*pi/180;
// endpoint = pivot + length*(sin(swing), sin(swing+pi/2)).
struct BladeDrive {
    static constexpr float pi=3.14159265358979323846f;
    static constexpr float twoPi=6.2831854820251465f;      // TU2 0x821df6c0
    static constexpr float invTwoPi=0.15915493667125702f;  // TU2 0x821df6bc
    static constexpr float deg2rad=0.01745329238474369f;   // TU2 0x821df6a4
    static constexpr float halfPi=1.5707963705062866f;     // TU2 0x821df718
    static constexpr int lengthTable[5]={96,160,224,288,224}; // TU2 0x821d5f9c
    static float deg(){return 0.01745329238474369f;}       // TU2 0x821df6a4
    static float wrap(float p){
        float scaled=p*invTwoPi;
        int64_t q=static_cast<int64_t>(scaled); // fctid/fcfid as emitted by ReX
        return std::fma(-float(q),twoPi,p);      // fnmsubs
    }
    static float phaseAt(const Object& a,int tick);
    static std::pair<float,float> endpoint(const Object& a,int tick);
};
// 823A0A20 + 823A0D68: guillotine (章九/章四 swinging blade class; distinct
// from furiko above).  SET word0=subtype, word4=length, float8=amplitude
// degrees, float12=phase fraction in [-1,1] (initial angle = fraction*pi/2),
// float16=signed period seconds.  The update advances the phase by 2*pi/period
// per second, wraps with trunc, stores sin(phase)*amplitude as the swing
// angle and fires the 259 cue when |swing| drops below the TU2 5 degree
// threshold 0x821d5fbc (0.08726646) while sweeping toward the centre.
struct GuillotineDrive {
    static constexpr float pi=3.14159265358979323846f;
    static constexpr float twoPi=6.2831854820251465f;
    static constexpr float invTwoPi=0.15915493667125702f;
    static constexpr float halfPi=1.5707963705062866f;
    static constexpr float deg2rad=0.01745329238474369f;
    static constexpr float strikeThreshold=0.0872664600610733f; // TU2 0x821d5fbc (5 deg)
    static constexpr float dt=1.f/60;
    static float wrap(float p){
        float scaled=p*invTwoPi;
        int64_t q=static_cast<int64_t>(scaled);
        return std::fma(-float(q),twoPi,p);
    }
    static void configure(Object& a);
    static void ensure(const Object& a,int tick);
    static std::pair<float,float> endpoint(const Object& a,int tick);
    // 823A1690 produces three axis-aligned boxes around the blade tip in
    // original coordinates: center R(0, len+36) half 10, plus R(+-18,
    // len+32) half 5, with R(u,v)=(u*cos+v*sin, -u*sin+v*cos).
    struct Box {float x1,y1,x2,y2;};
    static std::array<Box,3> boxes(const Object& a,int tick);
};
// 8239D2B8 shared ceiling trap state machine (ceilingEgypt subtype 0,
// ceilingGuillotine/ceilingPocky subtype 1).  Original constants: fall
// acceleration 800 px/s^2 (0x821d64c4), retract speed 80 px/s (0x821d64d0),
// floor hold 1.5 s (0x821c67c8), post-retract wait 1.0 s (0x82102fdc).
// Subtype 0 arms only on switch 521/522=on while byte325 is clear; subtype 1
// auto-arms after float4 delay seconds and repeats after the full cycle.
struct CeilingDrive {
    static constexpr float gravity=800.f;   // TU2 0x821d64c4
    static constexpr float retract=80.f;    // TU2 0x821d64d0
    static constexpr float hold=1.5f;       // TU2 0x821c67c8
    static constexpr float postWait=1.0f;   // TU2 0x82102fdc
    static constexpr float dt=1.f/60;
    enum State:int {Idle=2,Falling=3,Bounce=4,Hold=5,Retract=6,Post=7};
    static int anchor(const Object& a);
    static void arm(Object& a);
    static void advance(Object& a,float limit);
    // 8239DF68/8239ECD8/8239F308 hit boxes in world space, including the
    // loader anchor (+32 Egypt, +40 Guillotine, +0 Pocky) and fall offset.
    struct Box {float x1,y1,x2,y2;};
    static Box box(const Object& a);
};
// footBreakFloor frames from bbrock00..02 action 0: four 6-tick intact
// frames (24 ticks) then the 6-tick debris frame.  The original 82391D58
// state machine ends in state 4 (hidden, collision disabled) and has no
// internal respawn timer; reset happens when the room/stage rebuilds props.
struct CrumbleDrive {
    static constexpr int frameTicks=6, frames=5, intactFrames=4;
    static constexpr int breakAge=frameTicks*intactFrames; // 24 animation ticks
    static constexpr int debrisAge=frameTicks;
    // 823D3330 target uses TU2 frame duration 0x821d4848 (0.0166833512 s);
    // 82391D58 state 2 advances the bbrock model by min(contactCount,4)*0.25
    // animation ticks per dt (dt=1/60).  Crossing the 24-tick animation takes
    // 97 single-seat contact ticks, 49 two-seat ticks or 25 four-seat ticks
    // because the target is 24*0.016683351 s, not 24 exact 1/60 ticks.
    static constexpr float tickDuration=0.01668335124850273f; // TU2 0x821d4848
    static constexpr float breakTime=float(breakAge)*tickDuration;
    static bool solid(int start,int tick){ (void)tick; return start<0; }
    static int crackFrame(float seconds){
        float ticks=seconds/tickDuration;
        if(ticks>=float(breakAge))return intactFrames-1;
        return std::clamp(int(ticks/frameTicks),0,intactFrames-1);
    }
    static int debrisFrame(int start,int tick){
        if(start<0)return -1;
        int age=tick-start;
        return age>=0&&age<frameTicks?frames-1:-1;
    }
    // Compatibility accessor for the break timeline (start is the debris start).
    static int frame(int start,int tick){
        if(start<0)return 0;
        return debrisFrame(start,tick);
    }
    static bool debris(int start,int tick){
        if(start<0)return false;
        int age=tick-start;
        return age>=0&&age<frameTicks;
    }
    // Shared ballistic offset for the six-tick debris frame (same gravity step
    // the player integrates: +0.235 per tick).
    static float debrisDrop(int start,int tick){
        if(!debris(start,tick))return 0;
        float n=float(tick-start);
        return 0.235f*(n*(n+1.f)*0.5f);
    }
};
struct Object {
    Kind kind;
    float x, y;
    int type=0, start=-1, hit=0;
    float speed=0, amplitude=0;
    int targetX=0, targetY=0;
    int parent=-1, subtype=0, extent=0, travel=0;
    float phase=0,vy=0;
    GateDrive drive{};
    PlateDrive plate{};
    int contactTick=-1, processedTick=-1, pendingTick=-1;
    bool pendingOn=false;
    int thrown=-1;
    bool initial=false, child=false;
    mutable int bladeTick=-1;
    mutable float bladePhase=0;
    // 823A0A20/823A0D68 guillotine state (derived from SET fields and ticks).
    float gRate=0;
    mutable float gAngle=0, gPhase=0, gPrev=0;
    mutable int gTick=-1;
    // 8239D2B8 ceiling trap shared state (world tick, never per seat).
    float ceilDelay=0, ceilTimer=0, ceilVel=0, ceilPos=0, ceilLimit=-1;
    int ceilState=CeilingDrive::Idle;
    bool ceilArmed=false, ceilLatch=false;
    // 82391D58 state 2 contact-driven bbrock animation (per logic tick).
    float crumbleTime=0;
    int crumbleContactTick=-1, crumbleContacts=0;
    // 823A3680/823A3858 Rock spawner: word4*0.1 s period, word0 sign,
    // word8 remaining count (0 = unlimited). +SearchLight uses beamLength
    // from the 82377178 probe / terrain occlusion scan.
    float rockTimer=0, rockPeriod=0, beamLength=144;
    int rockDir=1, rockRemaining=0;
    bool rockUnlimited=true;
    bool door()const{return kind==Kind::Gate&&!subtype;}
    int origin()const{return int(kind==Kind::Horizontal?x:y);}
    void advance(int tick){drive.advance(tick,door(),speed,origin(),travel,kind==Kind::Horizontal);}
};
inline float BladeDrive::phaseAt(const Object& a,int tick){
    float rate=(a.speed==0.f||!std::isfinite(a.speed))?0.f:twoPi/a.speed;
    if(a.bladeTick<0||tick<a.bladeTick){
        a.bladePhase=wrap(a.phase);a.bladeTick=0;
    }
    while(a.bladeTick<tick){
        a.bladePhase=wrap(std::fma(rate,1.f/60.f,a.bladePhase));
        ++a.bladeTick;
    }
    return a.bladePhase;
}
inline std::pair<float,float> BladeDrive::endpoint(const Object& a,int tick){
    float phase=phaseAt(a,tick);
    float amp=a.amplitude*deg2rad;
    float swing=std::sin(phase)*amp;
    return {std::fma(std::sin(swing),float(a.extent),a.x),
            std::fma(std::sin(swing+halfPi),float(a.extent),a.y)};
}
inline void GuillotineDrive::configure(Object& a){
    float amp=a.amplitude*deg2rad;
    float p0=(a.phase>=-1.f&&a.phase<=1.f)?a.phase*halfPi:0.f;
    a.gRate=(a.speed!=0.f&&std::isfinite(a.speed)&&amp>0.f)?twoPi/a.speed:0.f;
    a.gPhase=wrap(p0);
    a.gAngle=std::sin(a.gPhase)*amp;
    a.gPrev=a.gAngle;
    a.gTick=0;
}
inline void GuillotineDrive::ensure(const Object& a,int tick){
    float amp=a.amplitude*deg2rad;
    if(a.gTick<0||tick<a.gTick){
        float p0=(a.phase>=-1.f&&a.phase<=1.f)?a.phase*halfPi:0.f;
        a.gPhase=wrap(p0);a.gAngle=std::sin(a.gPhase)*amp;
        a.gPrev=a.gAngle;a.gTick=0;
    }
    while(a.gTick<tick){
        a.gPrev=a.gAngle;
        a.gPhase=wrap(std::fma(a.gRate,dt,a.gPhase));
        a.gAngle=std::sin(a.gPhase)*amp;
        ++a.gTick;
    }
}
inline std::pair<float,float> GuillotineDrive::endpoint(const Object& a,int tick){
    ensure(a,tick);
    float swing=a.gAngle;
    return {std::fma(std::sin(swing),float(a.extent),a.x),
            std::fma(std::sin(swing+halfPi),float(a.extent),a.y)};
}
inline std::array<GuillotineDrive::Box,3> GuillotineDrive::boxes(const Object& a,int tick){
    ensure(a,tick);
    float c=std::cos(a.gAngle),s=std::sin(a.gAngle),len=float(a.extent);
    auto center=[&](float u,float v){return std::pair<float,float>{
        std::fma(u,c,std::fma(v,s,a.x)),std::fma(-u,s,std::fma(v,c,a.y))};};
    auto square=[&](std::pair<float,float> p,float h)->Box{
        return {p.first-h,p.second-h,p.first+h,p.second+h};};
    return {square(center(-18.f,len+32.f),5.f),
            square(center(0.f,len+36.f),10.f),
            square(center(18.f,len+32.f),5.f)};
}
inline void CeilingDrive::arm(Object& a){a.ceilArmed=true;}
inline int CeilingDrive::anchor(const Object& a){
    if(a.kind==Kind::FallingCeiling)return 32; // 8239E078
    if(a.kind==Kind::CeilingBlade)return 40;    // 8239EE30
    return 0;                                   // 825F4168 via pocky vtable
}
inline CeilingDrive::Box CeilingDrive::box(const Object& a){
    float bx=a.x,by=a.y+float(anchor(a))+a.ceilPos;
    if(a.kind==Kind::FallingCeiling)return {bx-48.f,by-24.f,bx+48.f,by+4.f};
    if(a.kind==Kind::CeilingBlade)return {bx-9.f,by-24.f,bx+9.f,by+4.f};
    return {bx-8.f,by-64.f,bx+8.f,by};
}
inline void CeilingDrive::advance(Object& a,float limit){
    if(limit<0.f)limit=a.ceilLimit>=0.f?a.ceilLimit:144.f;
    a.ceilLimit=limit;
    switch(a.ceilState){
    case Idle:
        if(a.ceilDelay>0.f){
            a.ceilTimer+=dt;
            if(a.ceilTimer>=a.ceilDelay){
                a.ceilTimer=0;a.ceilState=Falling;a.ceilVel=0;a.ceilPos=0;a.ceilLatch=true;
            }
        }else if(a.ceilArmed){
            a.ceilArmed=false;a.ceilTimer=0;a.ceilState=Falling;a.ceilVel=0;a.ceilPos=0;a.ceilLatch=true;
        }
        break;
    case Falling:
        a.ceilVel=std::fma(dt,gravity,a.ceilVel);
        a.ceilPos=std::fma(a.ceilVel,dt,a.ceilPos);
        if(a.ceilPos>a.ceilLimit){
            a.ceilPos=a.ceilLimit;a.ceilTimer=0;a.ceilState=Bounce;
            // 8239D690 returns f1=0.5; state3 negates the impact velocity
            // by that restitution factor: +276 = -(0.5 * velocity).
            a.ceilVel=-0.5f*a.ceilVel;
        }
        break;
    case Bounce:
        a.ceilVel=std::fma(dt,gravity,a.ceilVel);
        a.ceilPos=std::fma(a.ceilVel,dt,a.ceilPos);
        if(a.ceilVel>0.f&&a.ceilPos>a.ceilLimit){
            a.ceilPos=a.ceilLimit;a.ceilTimer=0;a.ceilState=Hold;
        }
        break;
    case Hold:
        a.ceilTimer+=dt;
        if(a.ceilTimer>=hold){a.ceilTimer=0;a.ceilPos=a.ceilLimit;a.ceilVel=0;a.ceilState=Retract;}
        break;
    case Retract:
        a.ceilPos=std::fma(-dt,retract,a.ceilPos);
        if(a.ceilPos<=0.f){
            a.ceilPos=0;a.ceilLatch=false;a.ceilArmed=false;a.ceilTimer=0;a.ceilState=Post;
            if(a.ceilDelay<=0.f)a.start=-1;
        }
        break;
    case Post:
        a.ceilTimer+=dt;
        if(a.ceilTimer>=postWait){a.ceilTimer=0;a.ceilState=Idle;}
        break;
    }
}
struct Mechanisms {
    struct RockShot {
        float x=0, y=0, vx=0;
        int dir=1, age=0;
        bool active=true;
    };
    std::vector<Object> list;
    std::vector<Pillar> pillars;
    std::vector<RockShot> rocks;
    int hook=-1,launch=0,cooldown=0,nearby=-1,opened=0;
    explicit Mechanisms(const stage18::Stage& stage,int width=4320,int height=2432) {
        std::array<int,4> path{};
        path.fill(-1);
        stage18::Point wall{-1,-1};
        for(auto& r:stage.requests()) {
            const auto* p=std::get_if<stage18::Placed>(&r.body);
            if(!p||p->depth>=path.size())continue;
            std::fill(path.begin()+p->depth,path.end(),-1);
            if(!p->depth)wall={-1,-1};
            if(!r.enabled(false))continue;
            auto& bytes=p->params;
            auto word=[&](size_t off)->int32_t{
                if(off+4>bytes.size())return 0;
                return int32_t((uint32_t(bytes[off])<<24)|(bytes[off+1]<<16)|(bytes[off+2]<<8)|bytes[off+3]);
            };
            auto real=[&](size_t off){return std::bit_cast<float>(word(off));};
            if(p->depth&&path[p->depth-1]>=0)list[size_t(path[p->depth-1])].child=true;
            auto add=[&](Kind k)->Object&{
                path[p->depth]=int(list.size());
                auto& out=list.emplace_back(Object{k,float(p->origin.x),float(p->origin.y),word(0)});
                if(p->depth)out.parent=path[p->depth-1];
                return out;
            };
            const auto& n=r.raw_name;
            if(n=="magnetHook"){
                add(Kind::Hook);
                for(size_t i=0;i+8<=bytes.size();i+=8){
                    int x=word(i),y=word(i+4);
                    if(x>=0&&x<width&&y>=0&&y<height&&(x!=p->origin.x||y!=p->origin.y))
                        list.push_back({Kind::Hook,float(x),float(y)});
                }
            }else if(n=="fafniFloor")add(Kind::Floor);
            else if(n=="treasureBox")add(Kind::Chest);
            else if(n=="switch"){
                auto& o=add(Kind::Lever);o.initial=word(8)!=0;
                o.targetX=word(12);o.targetY=word(16);
            }
            else if(n=="footSwitch")add(Kind::Plate);
            else if(n=="+bossDoor"||n=="bossDoor"){
                auto& o=add(Kind::Gate);
                if(!o.type)o.y-=64; // reverse door has a lower-left SET pivot
                o.extent=64;o.travel=o.type?-64:64;
                o.drive.mode=3;o.drive.position=1;
                o.speed=real(4);
            }else if(n=="+shutterV"){
                auto& o=add(Kind::Gate);
                o.extent=80;o.travel=std::clamp(word(4),-192,192);o.speed=real(8);
                o.subtype=1;o.drive.position=o.y;
            }else if(n=="+shutterH"||n=="shutterH"){
                auto& o=add(Kind::Horizontal);
                o.extent=std::clamp(word(0),16,432);o.speed=real(4);
                o.travel=o.extent;o.drive.position=o.x;
            }else if(n=="enemySwitch")add(Kind::EnemyLock);
            else if(n=="turnFloor"){
                auto& o=add(Kind::Turn);
                o.speed=real(0);o.extent=16;o.targetX=TurnDrive::delay(o.speed);
            }else if(n=="footBreakFloor"){
                auto& o=add(Kind::Crumble);
                o.extent=o.type==1?32:o.type==2?16:8;
            }else if(n=="PushBox")add(Kind::Crate);
            else if(n=="light"||n=="+light"){
                auto& o=add(Kind::Painting);o.subtype=word(8);
            }else if(n=="+warpFrame"||n=="++warpFrame"){
                if(path[p->depth-1]<0)continue;
                auto& o=add(Kind::Frame);o.subtype=word(4);
                o.x=word(8);o.y=word(12);o.targetX=int(list[o.parent].x);o.targetY=int(list[o.parent].y);
                o.extent=word(16);
            }else if(n=="attackBreakWall")wall=p->origin;
            else if(n=="+eraseWall" && wall.x>=0){
                auto& o=add(Kind::Mask);
                o.targetX=wall.x;o.targetY=wall.y;
                o.subtype=word(4);
            }else if(n=="guillotine"){
                // 823A0A20/823A0D68 (distinct from 8239FCD8 furiko):
                // word0 subtype, word4 length, float8 amplitude deg,
                // float12 phase fraction [-1,1], float16 signed period.
                auto& o=add(Kind::SwingBlade);
                o.extent=std::clamp(word(4),0,4096);
                o.amplitude=real(8);
                o.phase=real(12);
                o.speed=real(16);
                GuillotineDrive::configure(o);
            }else if(n=="ceilingGuillotine"||n=="ceilingPocky"){
                auto& o=add(n=="ceilingGuillotine"?Kind::CeilingBlade:Kind::CeilingSpike);
                o.subtype=o.type;      // SET word0 (1 = auto timer)
                o.ceilDelay=real(4);   // subtype 1 arming delay seconds
            }else if(n=="+ceilingEgypt"){
                auto& o=add(Kind::FallingCeiling);
                o.subtype=o.type;      // 0 = waits for switch 521/522=on
            }
            else if(n=="ironMaiden")add(Kind::Maiden).subtype=word(4);
            else if(n=="chandelier")add(Kind::Lamp);
            else if(n=="clockHand")add(Kind::Hand);
            else if(n=="+hammer")add(Kind::Hammer);
            else if(n=="++attackSwitch")add(Kind::HitSwitch);
            else if(n=="+SearchLight"){
                auto& o=add(Kind::Projector);
                // 823BF7F8 byte232 = (word0 == 1): one lamp starts lit,
                // every lamp is still driven by its parent footSwitch.
                o.start=(word(0)==1?0:-1);
            }
            else if(n=="Rock"){
                auto& o=add(Kind::Rock);
                o.rockDir=word(0)<0?-1:1;
                o.rockPeriod=float(word(4))*0.1f; // 823A3680 lwa * 0.1
                if(!(o.rockPeriod>0.f))o.rockPeriod=5.f;
                o.rockRemaining=word(8);
                o.rockUnlimited=word(8)==0;
                o.rockTimer=o.rockPeriod;
            }
            else if(n=="cellController"){
                if(bytes.size()!=12 || unsigned(word(0))>=6||word(4)<=0||word(4)>64||word(8)<=0||word(8)>64)
                    throw std::invalid_argument("invalid cellController dimensions");
                auto& o=add(Kind::Cells);o.extent=16<<(o.type%3);
                o.targetX=word(4);o.targetY=word(8);
            }else if(n=="opdObject"){
                auto& o=add(Kind::Decoration);
                o.subtype=word(8);o.extent=word(4);o.phase=real(20);
            }
            else if(n=="bell")add(Kind::Bell);
            else if(n=="gearobj")add(Kind::Gear);
            else if(n=="gear0")add(Kind::Cog).speed=real(4);
            else if(n=="warpMirror"){
                auto& o=add(Kind::Mirror);o.targetX=word(0);o.targetY=word(4);
            }else if(n=="furiko"){
                // 8239FCD8/8239FF40: tabulated length when float4 is zero.
                auto& o=add(Kind::Pendulum);
                int explicitLength=word(4);
                o.extent=explicitLength?explicitLength:
                    (unsigned(o.type)<5?BladeDrive::lengthTable[unsigned(o.type)]:96);
                o.amplitude=real(8);
                o.speed=real(12);
                o.phase=real(16);
            }else if(n=="firePillar"||n=="+firePillar"){
                auto& o=add(Kind::Fire);
                o.targetX=int(pillars.size());
                auto& emitter=pillars.emplace_back();
                emitter.configure(int(o.x),int(o.y),o.type,word(4),word(8),word(12)!=0,real(16),real(20));
                o.type=emitter.dir;
            }
            else if(n=="rotateNeedle"){
                auto& o=add(Kind::Rotor);o.speed=real(4);o.type=word(8);
            }
        }
    }
    int findTarget(const Body& b,bool defeated)const{
        int choice=-1;float best=1e8f;
        for(size_t i=0;i<list.size();++i){
            auto& a=list[i];
            bool chest=a.kind==Kind::Chest;
            bool portal=a.kind==Kind::Painting||a.kind==Kind::Frame;
            if(!chest&&a.kind!=Kind::Lever&&a.kind!=Kind::Mirror&&!portal)continue;
            if(portal&&!exitFor(a))continue;
            if(a.start>=0&&a.kind!=Kind::Mirror&&a.kind!=Kind::Lever&&!portal)continue;
            if(a.start>=0&&a.kind==Kind::Lever&&!toggleable(int(i)))continue;
            if(chest&&a.type==4&&!defeated)continue;
            float dx=b.x-a.x,dy=b.y-a.y;
            if(chest){
                // The reward is seeded 32 px above the bottom platform.
                if(a.type==4)dy-=32;
                if(std::abs(dx)>26||dy < -32||dy>3)continue;
            }else if(a.kind==Kind::Frame){
                if(std::abs(dx)>34||dy<46||dy>110)continue;
            }else if(std::abs(dx)>(a.kind==Kind::Mirror?40:28)||std::abs(dy)>26)continue;
            float weight=(chest?0.f:4096.f)+dx*dx+dy*dy;
            if(weight<best){best=weight;choice=int(i);}
        }
        return choice;
    }
    // 823A87A0: types 0 and 6 use action 0 / default palette row 0; types
    // 1..5 use action 4. The byte table at 0x821D57B8 (stride 2) only adds
    // 0,1,2,3,4 rows for types 0..5, so type 6 shares the wooden bank 0.
    static int chestBank(int type){return type==6?0:std::clamp(type,0,5);}
    static float angle(const Object& a,int ticks){
        constexpr float rad=3.14159265f/180;
        if(a.kind==Kind::Pendulum)
            return std::sin(BladeDrive::phaseAt(a,ticks))*a.amplitude*BladeDrive::deg2rad;
        if(a.kind==Kind::Bell){
            int dt=ticks-a.start;
            return a.start<0||dt>60?0:std::sin(dt*.29f)*(60-dt)*.003f;
        }
        return ticks*a.speed*rad/6;
    }
    static float length(const Object& a){return float(a.extent);}
    bool strikes(const Object& a,int tick,float x,float y,int top=36,int height=36)const{
        if(a.kind==Kind::Fire)return pillars[size_t(a.targetX)].hits(x,y,top,height);
        if(a.kind==Kind::CeilingBlade||a.kind==Kind::CeilingSpike||a.kind==Kind::FallingCeiling){
            auto b=CeilingDrive::box(a);
            return x+6>b.x1&&x-6<b.x2&&y-top+height>b.y1&&y-top<b.y2;
        }
        if(a.kind==Kind::SwingBlade){
            // 823A1690 builds three axis-aligned hit boxes around the blade
            // tip (main 20x20, two 10x10 side boxes); rotate their centers
            // by the 823A0D68 swing angle.
            for(auto& b:GuillotineDrive::boxes(a,tick)){
                if(x+6>b.x1&&x-6<b.x2&&y-top+height>b.y1&&y-top<b.y2)return true;
            }
            return false;
        }
        if(a.kind==Kind::Maiden)return a.start>=0&&(tick-a.start)%150<20&&std::abs(a.x-x)<20&&std::abs(a.y-y)<32;
        if(a.kind==Kind::Rotor){
            float t=angle(a,tick);
            for(int i=0;i<(a.type?2:4);++i,t+=a.type?3.14159265f:1.57079633f){
                float dx=x-a.x,dy=y-18-a.y;
                float d=dx*std::cos(t)+dy*std::sin(t);
                if(d>=8&&d<=62&&std::abs(dx*std::sin(t)-dy*std::cos(t))<15)return true;
            }
        }
        if(a.kind!=Kind::Pendulum)return false;
        // 823A0480 builds the furiko collision square from the endpoint
        // (+248/+252) and the TU2 table half size at 0x821d5f9c+4+type*6:
        // 12 px for types 0..3, 25 px for type 4.
        auto [ex,ey]=BladeDrive::endpoint(a,tick);
        float half=a.type==4?25.f:12.f;
        return x+6>ex-half&&x-6<ex+half&&
               y-top+height>ey-half&&y-top<ey+half;
    }
    // Rock projectile collision uses the union of paobj action 0 opaque
    // sprite bounds relative to its bottom-center SET origin (frames 0..11:
    // x -8..+7, y -25..0, atlas id 85). A shot is only armed after the 0.2s
    // spawn intro and expires after the 82508F00 +356 <= 25s limit.
    bool rockHits(float x,float y,int top=36,int height=36,float* source=nullptr)const{
        for(const auto& s:rocks){
            if(!s.active||s.age<12)continue;
            if(x+6>s.x-8.f&&x-6<s.x+7.f&&
               y-top+height>s.y-25.f&&y-top<s.y){if(source)*source=s.x;return true;}
        }
        return false;
    }
    #include "devices.inc"
    int findHook(const Body& b) const{
        int result=-1;float best=128*128+1;
        for(size_t i=0;i<list.size();i++){
            auto& a=list[i];if(a.kind!=Kind::Hook)continue;
            float dx=a.x-b.x,dy=a.y+20-b.y,dist=dx*dx+dy*dy;
            if(dy<=6 && dy>=-128 && dist<best){best=dist;result=int(i);}
        }
        return result;
    }
    // A hook pulls through the same terrain solver as a jump. It never
    // writes world coordinates directly or bypasses ceilings.
    bool attract(const topology19::Terrain& m,Body& b,bool hold,bool jump,int& jumps){
        if(cooldown>0)--cooldown;
        if(!hold){hook=-1;return false;}
        if(hook<0&&!cooldown)hook=findHook(b);
        if(hook<0)return false;
        const auto& a=list[hook];
        float dx=a.x-b.x,dy=a.y+20-b.y,d=std::hypot(dx,dy);
        if(d<=5 && jump){
            hook=-1;cooldown=20;launch=60;jumps=1;b.vy=-8.5f;b.grounded=false;
            return false;
        }
        float scale=d>5?5/d:1;
        m.move(b,dx*scale,dy*scale,6,36);
        if(b.ceiling||(b.wall&&std::abs(dx)>5)){hook=-1;cooldown=16;return false;}
        b.vx=b.vy=0;b.grounded=false;jumps=1;return true;
    }
    template<class IsIntact>
    void land(Body& b,float old,IsIntact intact)const{
        if(old>b.y)return;
        for(const auto& a:list)if(a.kind==Kind::Floor&&b.x>=a.x-6&&b.x<=a.x+454&&old<=a.y&&b.y>=a.y&&intact(a.y)){
            b.y=a.y;b.vy=0;b.grounded=true;break;
        }
    }
};
}
