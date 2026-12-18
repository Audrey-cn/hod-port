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
#include <algorithm>
#include <cmath>
#include <array>
#include <stdexcept>
#include <string_view>
namespace raid23 {
enum class Motion {Anchor, Walk, Blink, Hover, Swoop};
enum class Shot {Aim, Fan, Volley, Rain, Ring, Arc, Return, Fire, Maku, Fly, Ember, Husk};
struct Pattern {
    std::string_view key;
    Motion motion;
    Shot primary,secondary;
    int interval,burst;
};
// Native rules select actions, not chapter code. The source clips supply
// timing, origin, contact boxes, forms and vitality. Selection is approximate.
inline constexpr Pattern patterns[]={
    {"puppet",Motion::Anchor,Shot::Arc,Shot::Rain,64,3},
    {"last",Motion::Anchor,Shot::Aim,Shot::Volley,48,3},
    {"brau",Motion::Hover,Shot::Fan,Shot::Rain,48,5},
    {"death",Motion::Swoop,Shot::Return,Shot::Ring,55,5},
    {"x1dr00",Motion::Blink,Shot::Fan,Shot::Volley,65,3},
    {"asyu",Motion::Walk,Shot::Return,Shot::Fan,56,3},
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
    int nextForm=0,flash=0,deadline=0,fired=0;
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
        const auto type=(action%3==1)?rule->primary:rule->secondary;
        const auto r=target();
        float ox=r.x+r.w*.5f,oy=r.y+r.h*.55f;
        float ax=focusX-ox,ay=focusY-oy;
        float dist=std::max(1.f,std::sqrt(ax*ax+ay*ay));
        int n=type==Shot::Aim?1:rule->burst;
        float speed=type==Shot::Aim?3.4f:2.4f;
        int i=0;
        for(auto& b:shots)if(!b.life){
            float offset=i-(n-1)*.5f;
            b={ox,oy,ax*speed/dist,ay*speed/dist,0,190,type};
            if(type==Shot::Fan||type==Shot::Return){
                b.vx-=ay/dist*offset*.72f;b.vy+=ax/dist*offset*.72f;
            }else if(type==Shot::Volley){
                b.y+=offset*21.f;b.vy+=offset*.12f;
            }else if(type==Shot::Rain){
                b.x=std::clamp(focusX+offset*58.f,float(arena.left+6),float(arena.right-6));
                b.y=std::max(float(arena.top+22),focusY-220);
                while(b.y<focusY-12 && map.wall(int(b.x),int(b.y)))b.y+=1;
                b.vx=0;b.vy=1.6f+.2f*std::abs(offset);
            }else if(type==Shot::Arc){
                b.vx=dir*(2.f+offset*.52f);b.vy=-2.f+offset*.35f;
            }else if(type==Shot::Ring){
                constexpr float v=.70710677f;
                constexpr float dx[]={1,v,0,-v,-1,-v,0,v},dy[]={0,v,1,v,0,-v,-1,-v};
                b.vx=dx[i%8]*speed;b.vy=dy[i%8]*speed;
            }
            ++fired;if(++i==n)break;
        }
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
            }
            return;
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
        if(time>=deadline){
            int mode=1+(turn++%2);
            int id=form*3+mode;
            int length=duration(stage,id);
            enter(State::Casting,std::max(1,length),mode);
            focusX=px;focusY=py-18;
            int at=event(stage,id);
            if(at>=0){signal.emit(time,at);if(signal.consume(time))cast(map);}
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
            if(b.dlc()){
                d.add(b.left);d.add(b.flags);
                for(float v:{b.velocity.u,b.velocity.v,b.velocity.cap,b.velocity.scale,b.velocity.elapsed})d.real(v);
            }
        }
    }
};
}

#include "origins.inl"

#include "swarm.inl"

#include "legion.inl"

#include "ryu.inl"
