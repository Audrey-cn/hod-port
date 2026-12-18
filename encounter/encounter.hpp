#pragma once
#include "../core/dual_shape.hpp"
#include "../raid/catalog.hpp"
#include "../topology/topology.hpp"
#include "contact.hpp"
#include "debounce.hpp"
#include "fc.hpp"
#include "swarm.hpp"
#include "legion.hpp"
#include "ryu.hpp"
#include "rng.hpp"
#include "shared.hpp"
#include "select.hpp"
#include "actions.hpp"
#include <algorithm>
#include <cmath>
#include <array>
#include <stdexcept>
#include <string_view>
namespace raid23 {
enum class Motion {Anchor, Walk, Blink, Hover, Swoop};
enum class Selector {Alternate,Asyu,Puppet,Last,Death,Brau};
struct Pattern {
    std::string_view key;
    Motion motion;
    Shot primary,secondary;
    int interval,burst;
    Selector selector=Selector::Alternate;
};
// Native rules select actions, not chapter code. The source clips supply
// timing, origin, contact boxes, forms and vitality. Selection is approximate.
inline constexpr Pattern patterns[]={
    {"puppet",Motion::Anchor,Shot::Arc,Shot::Rain,64,3,Selector::Puppet},
    {"last",Motion::Anchor,Shot::Aim,Shot::Volley,48,3,Selector::Last},
    {"brau",Motion::Hover,Shot::Fan,Shot::Rain,48,5,Selector::Brau},
    {"death",Motion::Swoop,Shot::Return,Shot::Ring,55,5,Selector::Death},
    {"x1dr00",Motion::Blink,Shot::Fan,Shot::Volley,65,3},
    {"asyu",Motion::Walk,Shot::Return,Shot::Fan,56,3,Selector::Asyu},
    {"DLL_Region",Motion::Hover,Shot::Ring,Shot::Aim,49,8},
    {"DLL_PsBeel",Motion::Anchor,Shot::Volley,Shot::Rain,58,5},
    {"DLL_FcDracula",Motion::Blink,Shot::Fan,Shot::Arc,67,3},
    {"DLL_Ryukotsu",Motion::Anchor,Shot::Arc,Shot::Volley,46,4}
};
struct Rect {
    float x=0,y=0,w=0,h=0;
    dual25::Filter gate{};
    bool overlaps(Rect b)const{
        return w>0&&h>0&&b.w>0&&b.h>0&&x<b.x+b.w&&x+w>b.x&&y<b.y+b.h&&y+h>b.y&&
               gate.allows(b.x,b.y,b.w,b.h)&&b.gate.allows(x,y,w,h);
    }
};
struct Bolt {
    float x=0,y=0,vx=0,vy=0;
    int age=0,life=0;
    Shot kind=Shot::Aim;
    fc24::Velocity velocity{};
    std::uint32_t left=0,flags=0;
    int route=0,waypoint=0;
    // Ryukotsu enemy submission descriptor (sub_8BF17128 60-byte record):
    // original type id, flags word and parameter/anim track.
    bool ryu=false;
    int originalType=0,originalAnim=0;
    std::uint32_t originalFlags=0;
    float originalParam=0;
    bool dlc()const{return kind==Shot::Fire||kind==Shot::Maku;}
    void advance(){
        ++age;
        if(dlc()){
            bool maku=kind==Shot::Maku;
            bool active=maku?velocity.makuTick(fc24::step):
                velocity.fireTick({0,0,0,0,left,flags},fc24::step);
            if(!active){life=0;return;}
            float k=maku?velocity.scale:1.f;
            vx=(velocity.u*k)*fc24::step;
            vy=(velocity.v*k)*fc24::step;
        }else{
            if(age==48&&kind==Shot::Return){vx=-vx;vy=-vy;}
            if(kind==Shot::Arc||kind==Shot::Husk)vy+=.075f;
        }
        --life;x+=vx;y+=vy;
    }
};
enum class State {Dormant,Waiting,Casting,Recover,Transform,Dying,Defeated};
struct Encounter {
    int stage=0,room=0,dir=1,hp=0,maxHp=0,form=0,action=0,age=0,time=0,turn=0;
    int nextForm=0,flash=0,deadline=0,fired=0,rotation=0;
    // Original-action execution state (R3). `action` remains the imported
    // catalog clip index for frames/hurt boxes; selection never collapses the
    // original action/event id into a mode.
    int selected=0,handler=0,anim=0,castTicks=0,castTrigger=-1;
    Shot castShot=Shot::Aim;
    int castBurst=0;
    // R4 follow-up OPD segments of the selected original action chain.
    const ActionStep* followSegs=nullptr;
    int followCount=0,followIndex=-1,castTriggerAbs=-1,segmentEnd=0;
    SelectStream selectStream;
    bool puppetGate=true;
    int puppetState=0,puppetCount=0,puppetPending=-1,puppetBucket=-1;
    bool puppetFlag62868=false,puppetFlag62869=false,puppetFlag63205=false;
    bool puppetTimerActive=true,puppetTimerRunning=true;
    float puppetAccum=0,puppetInterval=0;
    // R5 last AI persistent state (sub_822A67D0 flags/counters).
    LastSelection::State lastState{};
    // R6 death AI persistent state (sub_822BC260 timer/queue).
    DeathSelection::State deathState{};
    // R6 brau pattern state (sub_8226AD30 phases).
    BrauSelection::State brauState{};
    float x=0,y=0,baseY=0,focusX=0,focusY=0;
    topology19::Bounds arena{};
    const Pattern* rule=nullptr;
    State state=State::Dormant;
    Signal signal;
    HitLedger melee;
    std::array<Bolt,32> shots{};
    bool hard=false;
    fc24::Driver fc;
    Swarm swarm;
    Ryu ryu;
    bool dragon()const{return rule&&rule->key=="DLL_Ryukotsu";}
    void ryuTick(const topology19::Terrain& map,float px,float py);
    Legion region;
    bool legion()const{return rule&&rule->key=="DLL_Region";}
    float regionY()const{return y-113.f;}
    Rect plateBox(int id)const;
    Rect regionTarget(bool limbOnly)const;
    int regionPart(Rect box)const;
    bool regionContact(Rect box)const;
    void regionTick(const topology19::Terrain& map,float px,float py);
    FlyPaths paths;
    bool beel()const{return rule&&rule->key=="DLL_PsBeel";}
    void swarmTick(float px,float py);
    void initPaths(const topology19::Terrain& map);
    bool origins()const{return rule && rule->key=="DLL_FcDracula";}
    void originTick(float px);
    void originChoose(float px);
    void originSubmit(const fc24::Shot& shot,bool maku);
    void originMove();
    Encounter(int index,const topology19::Terrain& terrain,bool difficult=false):stage(index),hard(difficult){
        const auto* b=get(stage);
        if(!b){if(index)throw std::invalid_argument("missing boss profile");return;}
        for(auto& p:patterns)if(p.key==b->key)rule=&p;
        if(!rule)throw std::invalid_argument("unknown actor");
        x=b->x;y=b->y;dir=b->dir;hp=maxHp=b->hp;
        room=terrain.room(b->x,b->y-8);
        auto bounds=terrain.bounds(room);
        if(!room||!bounds)throw std::invalid_argument("missing arena");
        arena=*bounds;
        // The SET origin is sometimes a suspension point. Find actual support
        // for walkers and use the same local foot anchor as the compiled clip.
        auto floor=terrain.floor(b->x,b->y-4,arena.bottom);
        if(floor)y=*floor;
        baseY=y;
        if(beel())initPaths(terrain);
        if(legion())region.reset(maxHp);
        if(dragon())action=100;
        if(origins()){
            // Match the original 16-pixel arena grid, clipping the HIT2
            // room to the walls on either side of the boss's standing row.
            fc.left=fc.right=int(x);
            while(fc.left>arena.left && !terrain.wall(fc.left-1,int(y)-24))--fc.left;
            while(fc.right<arena.right && !terrain.wall(fc.right,int(y)-24))++fc.right;
            if(fc.right-fc.left<32)throw std::invalid_argument("invalid Origins bounds");
        }
        nextForm=threshold();
        selectStream.key=(std::uint64_t(hard)<<63)|std::uint64_t(stage);
        if(rule->selector==Selector::Puppet)puppetInterval=rule->interval*fc24::step;
    }
    int threshold()const{
        auto* b=get(stage);
        if(!b||form+1>=b->forms)return 0;
        if(origins())return int(fc24::changeAt(maxHp));
        // Distinct ENEM records have separate pools.
        if(phaseHp(stage,0)==maxHp)return maxHp/2;
        int left=maxHp;
        for(int i=0;i<=form;++i)left-=phaseHp(stage,i);
        return left;
    }
    bool engaged()const{return state!=State::Dormant&&state!=State::Defeated;}
    bool dead()const{return state==State::Defeated;}
    bool vulnerable()const{return state==State::Waiting||state==State::Casting||state==State::Recover;}
    Rect relative(Box b)const{return {x+(dir>0?b.x:-b.x-b.w),y+b.y,float(b.w),float(b.h)};}
    Rect target()const{return legion()?regionTarget(false):relative(hurt(stage,action,age));}
    Rect limb()const{return legion()?regionTarget(true):relative(hurt2(stage,action,age));}
    bool inRoom(const topology19::Terrain& map,float px,float py)const{
        return rule && map.room(int(px),int(py)-10)==room;
    }
    void enter(State s,int ticks,int mode=0){
        state=s;deadline=time+ticks;age=0;action=form*3+mode;signal={};
    }
    int power()const{return phasePower(stage,form);}
    void cast(const topology19::Terrain& map){
        const auto r=target();
        float ox=r.x+r.w*.5f,oy=r.y+r.h*.55f;
        ShotSink::emit(shots,castShot,castBurst,ox,oy,focusX,focusY,dir,
                       arena.left,arena.right,arena.top,
                       [&](int x,int y){return map.wall(x,y);},fired);
    }
    // Shared data-driven execution entry: both asyu and puppet (and the
    // remaining generic bosses until their selectors are recovered) run the
    // chosen ActionDesc through this one path.
    void startAction(const topology19::Terrain& map,const ActionDesc& d,int selectedAction,float px,float py){
        selected=selectedAction;
        handler=d.handler;anim=d.anim;
        castTicks=std::max(1,actionTotalTicks(d));castTrigger=d.trigger;
        castShot=d.shot;castBurst=d.burst;
        followSegs=d.follow;followCount=d.followCount;followIndex=d.followCount?0:-1;
        segmentEnd=time+std::max(1,d.ticks);
        castTriggerAbs=castTrigger>=0?time+castTrigger:-1;
        state=State::Casting;age=0;action=form*3+d.visual;
        deadline=time+castTicks;signal={};
        focusX=px;focusY=py-18;
        if(castTrigger>=0 && signal.emit(time,castTrigger) && signal.consume(time))cast(map);
    }
    void advanceFollow(){
        while(followIndex>=0 && followIndex<followCount){
            const auto& s=followSegs[followIndex];
            if(time<segmentEnd)return;
            anim=s.anim;segmentEnd+=std::max(1,s.ticks);
            ++followIndex;
            if(followIndex>=followCount)followIndex=-1;
        }
    }
    bool targetFound(const topology19::Terrain& map,float px,float py)const{
        return inRoom(map,px,py);
    }
    bool targetSameRoom(const topology19::Terrain& map,float px,float py)const{
        return map.room(int(px),int(py)-10)==room;
    }
    // Runs the original puppet sub_822AF728 model every waiting tick with real
    // target validity, facing-independent distance bucket from sub_822B5D48,
    // the persistent random stream and the 0.75 hp one-shot flag condition.
    bool puppetStep(const topology19::Terrain& map,float px,float py){
        bool found=targetFound(map,px,py);
        bool same=targetSameRoom(map,px,py);
        bool targetValid=found&&same;
        PuppetSelection::Candidate slots[4];
        slots[0]={targetValid,px,py};
        puppetBucket=PuppetSelection::distanceBucket(x,y,slots,1);
        if(!puppetFlag62868 && float(hp)*4.f<=float(maxHp)*3.f)puppetFlag62868=true;
        PuppetSelection::Inputs in;
        in.gate=puppetGate;in.force11=false;in.env=false;
        in.state=puppetState;
        in.flag62868=puppetFlag62868;in.flag62869=puppetFlag62869;
        in.target=targetValid?1u:0u;in.count=puppetCount;
        in.timerActive=puppetTimerActive;in.timerRunning=puppetTimerRunning;
        in.accum=puppetAccum;in.interval=puppetInterval;
        in.hard=hard;in.pending=puppetPending;in.flag63205=puppetFlag63205;
        in.targetValid=targetValid;in.distBucket=puppetBucket;
        auto o=PuppetSelection::step(in,fc24::step,selectStream);
        puppetAccum=o.accum;puppetInterval=o.interval;puppetPending=o.pending;
        puppetFlag62868=o.flag62868;puppetFlag62869=o.flag62869;
        puppetFlag63205=o.flag63205;puppetCount=o.count;
        puppetTimerRunning=o.timerRunning;puppetBucket=o.bucket;
        if(o.stateBefore>=0)puppetState=o.stateBefore;
        if(o.action<0)return false;
        const ActionDesc* d=puppetDesc(o.action);
        if(!d)return false;
        puppetState=o.action;turn=o.action;
        startAction(map,*d,o.action,px,py);
        return true;
    }
    // Original death state-1 decision (sub_822BC260): 1 s decision timer,
    // persistent shuffled 0..5 queue, RNG gate and geometry checks. Selected
    // state 4..9 runs through the shared startAction executor.
    bool deathStep(const topology19::Terrain& map,float px,float py){
        DeathSelection::Inputs in;
        in.bx=x;in.by=y;in.tx=px;in.ty=py;
        in.b64244=false;in.active=true;in.gate=true;
        in.targetMatch=targetSameRoom(map,px,py);
        in.fast=false;in.hp=float(hp);in.maxHp=float(maxHp);
        in.bbb88=py;
        auto o=DeathSelection::step(deathState,in,fc24::step,selectStream);
        if(!o.selected)return false;
        const ActionDesc* d=deathDescForState(o.state);
        if(!d){
            deadline=time+std::max(1,rule->interval);
            return false;
        }
        turn=o.state;
        startAction(map,*d,o.state,px,py);
        return true;
    }
    // Original brau phase dispatcher (sub_8226AD30 / sub_82269360): phase0
    // enters state 3, phase1 rolls the 0..2 pattern and 20-entry table,
    // phase2 rolls intRange(0,2) for the next animation state. Selected
    // patterns run through the shared startAction executor.
    bool brauStep(const topology19::Terrain& map,float px,float py){
        int before=brauState.phase;
        BrauSelection::Inputs in;
        in.byte62384=false;
        auto o=BrauSelection::step(brauState,in,selectStream);
        if(o.selected){
            const ActionDesc* d=brauDescForPattern(o.pattern);
            if(!d){deadline=time+std::max(1,rule->interval);return false;}
            turn=o.pattern;
            startAction(map,*d,o.pattern,px,py);
            return true;
        }
        if(before==2)deadline=time+std::max(1,rule->interval);
        else deadline=time+1;
        return false;
    }
    void tick(const topology19::Terrain& map,float px,float py){
        if(!rule||dead()||(state!=State::Dying&&!inRoom(map,px,py)))return;
        if(state==State::Dormant){
            if(dragon())enter(State::Waiting,fc24::delay(1.f)+1,100);
            else enter(State::Waiting,legion()?fc24::delay(3.f)+1:rule->interval);
        }
        ++time;++age;if(flash)--flash;
        if(state==State::Dying){
            if(time>=deadline)enter(State::Defeated,0);
            return;
        }
        if(beel()){swarmTick(px,py);return;}
        for(auto& b:shots)if(b.life){
            b.advance();
            if(b.x<arena.left||b.x>=arena.right||b.y<arena.top||b.y>=arena.bottom||map.wall(int(b.x),int(b.y)))b.life=0;
        }
        if(state==State::Transform){
            if(time>=deadline){++form;nextForm=threshold();enter(State::Waiting,32);}
            return;
        }
        if(dragon()){ryuTick(map,px,py);return;}
        if(legion()){regionTick(map,px,py);return;}
        if(origins()){originTick(px);return;}
        if(state==State::Casting){
            if(time>=segmentEnd)advanceFollow();
            if(signal.consume(time))cast(map);
            if(time>=deadline)enter(State::Recover,24);
            return;
        }
        if(state==State::Recover){
            if(time>=deadline){
                if(rule->motion==Motion::Blink&&form==0){
                    auto to=px>(arena.left+arena.right)*.5f?arena.left+88:arena.right-88;
                    auto support=map.floor(to,int(baseY)-48,int(baseY)+32);
                    if(support&&!map.solid(to,*support-25)){x=float(to);y=float(*support);}
                }
                enter(State::Waiting,rule->interval);
                if(rule->selector==Selector::Puppet){
                    puppetState=0;puppetPending=-1;
                    puppetTimerActive=true;puppetTimerRunning=true;
                }
            }
            return;
        }
        if(rule->selector==Selector::Death){
            if(deathStep(map,px,py))return;
        }
        if(rule->selector==Selector::Brau && time>=deadline){
            if(brauStep(map,px,py))return;
        }
        dir=px>x?1:px<x?-1:dir;
        auto motion=rule->motion;
        if(motion==Motion::Blink&&form>0)motion=Motion::Walk;
        if(motion==Motion::Walk && std::abs(x-px)>48){
            float nx=x+dir*.8f;auto floor=map.floor(int(nx),int(y)-4,int(y)+4);
            if(floor&&!map.wall(int(nx),*floor-18)){x=nx;y=float(*floor);}
        }
        if(motion==Motion::Hover||motion==Motion::Swoop){
            auto move=[](float from,float to,float amount){return from+std::clamp(to-from,-amount,amount);};
            float speed=motion==Motion::Swoop?2.0f:1.f;
            float nx=move(x,std::clamp(px-dir*54.f,float(arena.left+50),float(arena.right-50)),speed);
            float ny=move(y,std::clamp(py-((turn&1)?4.f:48.f),float(arena.top+80),baseY),speed);
            if(map.room(int(nx),int(ny)-12)==room&&!map.wall(int(nx),int(ny)-12)){x=nx;y=ny;}
        }
        if(rule->selector==Selector::Puppet){
            if(puppetStep(map,px,py))return;
            return;
        }
        if(rule->selector==Selector::Death)return;
        if(rule->selector==Selector::Brau)return;
        if(time>=deadline){
            if(rule->selector==Selector::Asyu){
                bool found=targetFound(map,px,py);
                bool same=targetSameRoom(map,px,py);
                bool inFront=AsyuSelection::facesTarget(float(dir),x,px);
                bool targetFront=found&&AsyuSelection::facesTarget(float(dir),x,px);
                auto d=AsyuSelection::select(turn,found,same,x,px,inFront,targetFront,selectStream);
                turn=d.action;
                int hid=AsyuSelection::handlerId(d.queued);
                const ActionDesc* desc=asyuDescForHandler(hid);
                if(!desc){
                    // Unknown handler: preserve a valid descriptor through the
                    // same executor instead of a chapter branch.
                    ActionDesc fallback{0,hid,0,std::max(1,duration(stage,form*3+1)),
                                        Timeline::trigger(stage,form*3+1),1,rule->primary,rule->burst};
                    startAction(map,fallback,d.action,px,py);
                }else startAction(map,*desc,d.action,px,py);
            }else if(rule->selector==Selector::Last){
                LastSelection::Inputs in;
                in.bx=x;in.by=y;in.px=px;in.py=py;in.tx=px;in.ty=py;
                in.state=0;in.gate=true;in.enabled=true;
                int next=LastSelection::step(lastState,in,selectStream);
                if(next>0){
                    const ActionDesc* desc=lastDescForState(next);
                    if(desc){
                        turn=next;
                        startAction(map,*desc,next,px,py);
                    }else{
                        deadline=time+std::max(1,rule->interval);
                    }
                }else if(next==0){
                    // Original state 0 re-runs the decision on the next
                    // update tick; keep the waiting phase alive for it.
                    deadline=time+1;
                }else{
                    deadline=time+std::max(1,rule->interval);
                }
            }else{
                int mode=MoveScheduler::nextMode(rotation);
                int id=form*3+mode;
                turn=id;
                ActionDesc d{id,id,0,Timeline::ticks(stage,id),Timeline::trigger(stage,id),
                             mode,mode==1?rule->primary:rule->secondary,rule->burst};
                startAction(map,d,id,px,py);
            }
        }
    }
    bool damage(Rect r,int value,int slot,int swing){
        if(!vulnerable()||value<=0)return false;
        int part=legion()?regionPart(r):-1;
        if(legion()?part<0:(!target().overlaps(r)&&!limb().overlaps(r)))return false;
        if(swing>=0&&!melee.claim(slot,swing))return false;
        hp=std::max(nextForm,hp-value);flash=5;
        if(legion())region.hit(part,value,hp,maxHp);
        if(beel())swarm.detach(hp,maxHp);
        if(!hp){shots={};enter(State::Dying,46,dragon()?action:0);}
        else if(hp==nextForm){
            if(origins())fc.ai.state=5;
            shots={};enter(State::Transform,36);
        }
        return true;
    }
    bool contact(Rect body,float& source){
        if(!vulnerable())return false;
        for(auto& b:shots)if(b.life&&body.overlaps({b.x-6,b.y-6,12,12})){
            source=b.x;b.life=0;return true;
        }
        source=x;
        if(legion())return regionContact(body);
        return body.overlaps(target())||body.overlaps(limb())||
            (state==State::Casting&&body.overlaps(relative(hit(stage,action,age))));
    }
    template<class D>void capture(D& d)const{
        for(int v:{stage,room,dir,hp,maxHp,form,action,age,time,turn,nextForm,
                   flash,deadline,fired,int(state),int(signal.pending),signal.tick})d.add(v);
        for(float v:{x,y,baseY,focusX,focusY})d.real(v);
        if(dragon()){d.add(int(hard));ryu.capture(d);}
        if(legion()){d.add(int(hard));region.capture(d);}
        if(origins()){d.add(int(hard));fc.capture(d);}
        if(beel()){
            d.add(int(hard));swarm.capture(d);d.real(paths.angle);
            for(auto p:paths.anchor){d.real(p.x);d.real(p.y);}
        }
        for(auto s:melee.swings)d.add(s);
        for(auto& b:shots){
            d.add(b.life);if(!b.life)continue;
            d.add(b.age);d.add(int(b.kind));d.real(b.x);d.real(b.y);d.real(b.vx);d.real(b.vy);
            if(b.kind==Shot::Fly){d.add(b.route);d.add(b.waypoint);}
            if(b.ryu){
                for(int v:{int(b.ryu),b.originalType,b.originalAnim,int(b.originalFlags)})d.add(v);
                d.real(b.originalParam);
            }
            if(b.dlc()){
                d.add(b.left);d.add(b.flags);
                for(float v:{b.velocity.u,b.velocity.v,b.velocity.cap,b.velocity.scale,b.velocity.elapsed})d.real(v);
            }
        }
        // R3 selection/executor state (persistent stream + original actions).
        for(int v:{selected,handler,anim,castTicks,castTrigger,castTriggerAbs,
                   int(castShot),castBurst,followCount,followIndex,segmentEnd,
                   int(selectStream.ordinal),rotation})d.add(v);
        if(rule&&rule->selector==Selector::Puppet){
            for(int v:{puppetState,puppetCount,puppetPending,puppetBucket,int(puppetFlag62868),
                       int(puppetFlag62869),int(puppetFlag63205),int(puppetTimerActive),
                       int(puppetTimerRunning),int(puppetGate)})d.add(v);
            for(float v:{puppetAccum,puppetInterval})d.real(v);
        }
        if(rule&&rule->selector==Selector::Last){
            for(int v:{int(lastState.f25),int(lastState.f26),int(lastState.f27),
                       int(lastState.f30),int(lastState.f31),int(lastState.f730),
                       lastState.c48,lastState.c52,lastState.c56})d.add(v);
        }
        if(rule&&rule->selector==Selector::Death){
            d.add(deathState.qidx);d.real(deathState.timer);
            for(auto q:deathState.queue)d.add(int(q));
        }
        if(rule&&rule->selector==Selector::Brau){
            for(int v:{brauState.phase,brauState.pattern,brauState.animState})d.add(v);
            for(int v:brauState.table)d.add(v);
            d.real(brauState.timer);
        }
    }
};
}

#include "origins.inl"

#include "swarm.inl"

#include "legion.inl"

#include "ryu.inl"
