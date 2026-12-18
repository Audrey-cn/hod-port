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
                  Lamp, Hand, Hammer, HitSwitch, Projector, Decoration, Cells};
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
// 8239FCD8 + 8239FF40 + 823A03A8: original swinging blade.  The SET fields
// are extent, amplitude degrees, period seconds and initial phase in radians
// (the 8239FCD8 loader scales radians by 0.017453293 and uses 2*pi/period as
// the phase rate).  Position is advanced in the original order:
// phase += rate*dt; phase -= trunc(phase/(2*pi))*2*pi;
// swing = sin(phase)*amplitudeDeg*pi/180; point = pivot + length*(sin, cos).
struct BladeDrive {
    static constexpr float pi=3.14159265358979323846f;
    static constexpr float twoPi=6.2831854820251465f;      // TU2 0x821df6c0
    static constexpr float invTwoPi=0.15915493667125702f;  // TU2 0x821df6bc
    static constexpr float deg2rad=0.01745329238474369f;   // TU2 0x821df6a4
    static constexpr float halfPi=1.5707963705062866f;     // TU2 0x821df718
    static float wrap(float p){
        float scaled=p*invTwoPi;
        int64_t q=static_cast<int64_t>(scaled); // fctid/fcfid as emitted by ReX
        return std::fma(-float(q),twoPi,p);      // fnmsubs
    }
    static float phaseAt(const Object& a,int tick);
    static std::pair<float,float> endpoint(const Object& a,int tick);
};
// footBreakFloor frames from bbrock00..02 action 0: four 6-tick intact
// frames (24 ticks) then the 6-tick debris frame.  Support drops at tick 24;
// the current port keeps the original 180-tick respawn spacing.
struct CrumbleDrive {
    static constexpr int frameTicks=6, frames=5, intactFrames=4;
    static constexpr int breakAge=frameTicks*intactFrames; // 24
    static constexpr int debrisAge=breakAge+frameTicks;    // 30
    static constexpr int respawnAge=180;
    static bool solid(int start,int tick){
        if(start<0)return true;
        int age=tick-start;
        return age<breakAge||age>=respawnAge;
    }
    static int frame(int start,int tick){
        if(start<0||tick-start>=respawnAge)return 0;
        int age=tick-start;
        if(age<breakAge)return std::clamp(age/frameTicks,0,intactFrames-1);
        if(age<debrisAge)return frames-1;
        return -1; // OPD action finished; tile is gone until respawnAge.
    }
    static bool debris(int start,int tick){
        if(start<0)return false;
        int age=tick-start;
        return age>=breakAge&&age<debrisAge;
    }
    // Shared ballistic offset for the six-tick debris frame (same gravity step
    // the player integrates: +0.235 per tick).
    static float debrisDrop(int start,int tick){
        if(!debris(start,tick))return 0;
        float n=float((tick-start)-breakAge);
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
struct Mechanisms {
    std::vector<Object> list;
    std::vector<Pillar> pillars;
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
                auto& o=add(Kind::SwingBlade);o.extent=std::clamp(word(4),0,384);
                o.amplitude=real(8);   // amplitude in degrees
                o.speed=real(12);      // period (seconds, sign gives direction)
                o.phase=real(16);      // initial phase in radians
            }else if(n=="ceilingGuillotine"||n=="ceilingPocky"){
                auto& o=add(n=="ceilingGuillotine"?Kind::CeilingBlade:Kind::CeilingSpike);
                o.speed=real(4);
            }else if(n=="+ceilingEgypt")add(Kind::FallingCeiling);
            else if(n=="ironMaiden")add(Kind::Maiden).subtype=word(4);
            else if(n=="chandelier")add(Kind::Lamp);
            else if(n=="clockHand")add(Kind::Hand);
            else if(n=="+hammer")add(Kind::Hammer);
            else if(n=="++attackSwitch")add(Kind::HitSwitch);
            else if(n=="+SearchLight")add(Kind::Projector);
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
                auto& o=add(Kind::Pendulum);o.speed=real(12);o.amplitude=real(8);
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
    static float angle(const Object& a,int ticks){
        constexpr float rad=3.14159265f/180;
        if(a.kind==Kind::Pendulum)return a.amplitude*rad*std::cos(ticks*(6.2831853f/(60*a.speed)));
        if(a.kind==Kind::Bell){
            int dt=ticks-a.start;
            return a.start<0||dt>60?0:std::sin(dt*.29f)*(60-dt)*.003f;
        }
        return ticks*a.speed*rad/6;
    }
    static float length(const Object& a){return a.type==4?224.f:96.f+64.f*a.type;}
    bool strikes(const Object& a,int tick,float x,float y,int top=36,int height=36)const{
        if(a.kind==Kind::Fire)return pillars[size_t(a.targetX)].hits(x,y,top,height);
        if(a.kind==Kind::SwingBlade||a.kind==Kind::CeilingBlade||a.kind==Kind::CeilingSpike||a.kind==Kind::FallingCeiling){
            auto [xx,yy]=bladeEnd(a,tick);
            float w=a.kind==Kind::CeilingSpike?10:a.kind==Kind::FallingCeiling?52:22;
            return std::abs(xx-x)<w && y>yy-36&&y<yy+30;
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
        float t=angle(a,tick);
        float dx=x-a.x+length(a)*std::sin(t),dy=y-18-a.y-length(a)*std::cos(t);
        float r=a.type>=3?33:21;
        return dx*dx+dy*dy<r*r;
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
