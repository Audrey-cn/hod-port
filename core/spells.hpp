#pragma once

#include "../roster/loadout.hpp"
#include "dual_parts.hpp"
#include "../topology/topology.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace world22 {
using roster22::Pattern;

// Store only value state. A copied co-op slot cannot hold a pointer into its
// owner's actor, gear, terrain or another slot's list of targets.
struct Spell {
    int serial=0, family=0, effect=0, dir=1, damage=0, age=0, ttl=0;
    float x=0, y=0, vx=0, vy=0;
    Pattern form=Pattern::Unbound;
    int lane=0, phase=0, nextHit=0, repeat=0, bounces=0, upkeep=0, period=0;
    // P27 R3 lifecycle split for family 9.  lockTicks is the UNON character
    // action lock; ctrlState/ctrlStateAt/ctrlStop/ctrlReady/cancelPending are
    // the original effect-controller state (separate from child part ttl,
    // damage windows and visual survival).
    int lockTicks=0, ctrlState=1, ctrlStateAt=0, ctrlStop=0;
    int ctrlReadyAt=0, cancelAt=-1;
    bool ctrlReady=false, cancelPending=false;
    float rx=7,ry=7,originX=0,originY=0;
    std::vector<dual25::Part> parts;
    int partIndex=-1;
    // Mirrors generic effect virtual stop/cancel slot +92 (sub_8249C260):
    // stb 1 -> byte365. Controllers react on their next update; the part is
    // destroyed only after the controller's own fade/destroy sequence.
    void cancel(){cancelPending=true;}
    template<class Test>bool testHit(Test&& touches){
        if(!canHit())return false;
        if(family!=9)return touches(left(),top(),width(),height());
        for(int i=0;i<int(parts.size());++i){
            auto& b=parts[i];
            if(!b.ready())continue;
            partIndex=i;
            if(touches(b.x-b.rx,b.y-b.ry,2*b.rx,2*b.ry))return true;
        }
        partIndex=-1;return false;
    }
    int action()const {
        if(family==9){
            constexpr int art[]={1554,1554,1880,1551,2163,1874,1873,1872,2064};
            return phase>=0&&phase<9?art[phase]:0;
        }
        if(form==Pattern::Water&&phase)return effect==1565?3003:3001;
        if((form==Pattern::Grenade||form==Pattern::Charge)&&phase)return effect==1569?3004:3002;
        return effect;
    }
    float left()const{return x-rx;}
    float top()const{return y-ry;}
    float width()const{return 2*rx;}
    float height()const{return 2*ry;}
    int hitKey()const{
        if(family==9&&partIndex>=0){
            const auto& p=parts[partIndex];
            return -int(((serial%32766+1)*65536u)+(p.variant*64+p.index)*512u+age);
        }
        int seq=age/8;
        return -(serial*8192 + lane*1024 + seq%1024);
    }
    bool canHit()const{
        if(family==9)return age<ttl&&damage>0&&
            std::any_of(parts.begin(),parts.end(),[](const auto& p){return p.ready();});
        return ttl>age&&damage>0&&age>=nextHit&&
               !((form==Pattern::Grenade||form==Pattern::Charge)&&!phase);
    }
    void ignite(){
        phase=1;vx=vy=0;
        if(form==Pattern::Water){ttl=age+50;y-=9;rx=12;ry=17;repeat=12;}
        else {ttl=age+12;rx=ry=25;repeat=0;}
        nextHit=age;
    }
    void contact(int& hp,int maxHp){
        if(!canHit())return;
        if((form==Pattern::Drain||form==Pattern::Siphon)&&hp>0&&hp<maxHp)
            hp+=std::min(damage,maxHp-hp);
        if(form==Pattern::Water&&!phase){ignite();nextHit=age+repeat;return;}
        if(family==9){
            if(partIndex<0||partIndex>=int(parts.size()))return;
            auto& p=parts[partIndex];
            if(p.ready()){--p.hits;p.nextHit=p.age+repeat;}
            partIndex=-1;return;
        }
        if(repeat>0)nextHit=age+repeat;
        else ttl=0;
    }
    // Render an extended beam as a sequence of native glyphs.
    int pieces()const{
        if(family==9)return int(parts.size());
        return form==Pattern::Beam?std::max(1,int(std::ceil(width()/22))):1;
    }
    int unionVariant(int i)const{return parts.at(i).variant;}
    float pieceX(int i)const{
        if(family==9)return parts.at(i).x;
        return left()+(i+.5f)*width()/pieces();
    }
    float pieceY(int i)const{return family==9?parts.at(i).y:y;}
    bool seeks()const{
        return form==Pattern::Guided||form==Pattern::Spirits||form==Pattern::Familiar;
    }
    template<class Digest>void capture(Digest& d)const{
        for(int n:{int(form),lane,phase,nextHit,repeat,bounces,upkeep,period})d.add(n);
        d.real(rx);d.real(ry);d.real(originX);d.real(originY);
        if(family==9){
            d.add(parts.size());d.add(partIndex);
            for(int n:{lockTicks,ctrlState,ctrlStateAt,ctrlStop,ctrlReadyAt,cancelAt,
                       int(ctrlReady),int(cancelPending)})d.add(n);
            for(const auto& p:parts){
                for(int n:{p.index,p.variant,p.kind,p.age,p.ttl,p.nextHit,p.hits,
                           p.hitEnd,int(p.damageOpen),int(p.destroyed)})d.add(n);
                for(float v:{p.x,p.y,p.ox,p.oy,p.vx,p.vy,p.rx,p.ry})d.real(v);
            }
        }
    }
};

struct Spells {
    std::vector<Spell> active;
    int serial=0; // successful activations, independent of number of children
    int manaFraction=0; // value remaining above integer MP, in 1/60 MP
    bool aimed=false;
    float goalX=0,goalY=0;

    Spells(){active.reserve(8);}
    bool room()const{return active.size()<8;}
    bool seeking()const{
        for(const auto& s:active)if(s.ttl&&s.seeks())return true;
        return false;
    }
    void target(float x,float y){
        if(std::isfinite(x)&&std::isfinite(y)){goalX=x;goalY=y;aimed=true;}
    }
    template<class Digest>void captureExtra(Digest& d)const{
        d.add(0x50323301u);d.add(aimed);d.real(goalX);d.real(goalY);
        if(manaFraction){d.add(0x50323401u);d.add(manaFraction);}
        for(const auto& s:active)s.capture(d);
    }
    bool block(){
        for(auto& s:active)if(s.form==Pattern::Guard&&s.ttl>s.age){
            if(s.effect==2214)s.ttl=0;
            return true;
        }
        return false;
    }
    bool hovering()const{
        for(const auto& s:active)if(s.form==Pattern::Float&&s.ttl>s.age)return true;
        return false;
    }
    void relocate(const topology19::Terrain& map,topology19::Body& foot){
        for(auto& s:active)if(s.form==Pattern::Puppet&&s.phase&&s.ttl>s.age){
            s.ttl=0;
            int x=int(s.x),y=int(s.y)+1;
            if(x<7||x+7>=map.width()||y<38||y>=map.height())continue;
            if(map.room(x,y-1)!=map.room(int(foot.x),int(foot.y)-1))continue;
            bool clear=true;
            for(int j=y-36;j<y&&clear;++j)for(int i=x-6;i<x+6;++i)
                if(map.solid(i,j)){clear=false;break;}
            if(clear){foot.x=float(x);foot.y=float(y);foot.vx=foot.vy=0;foot.grounded=false;}
        }
    }

    static int count(Pattern form){
        switch(form){
        case Pattern::Spirits:return 4;
        case Pattern::Fan:case Pattern::Field:return 3;
        default:return 1;
        }
    }
    bool cast(roster22::Loadout& gear,int& mp,int& hp,int maxHp,int facing,float x,float y){
        auto k=gear.selected();
        if(!k||hp<=0||maxHp<=0||hp>maxHp||serial>=108000||
           (facing!=1&&facing!=-1)||!std::isfinite(x)||!std::isfinite(y))return false;
        const int n=k->id==2066?2:count(k->pattern);
        const int level=gear.skillLevel();
        // sub_8252B158 byte158 and DLC field516: levels 4..7 add one
        // sibling projectile, level 8 adds two. Measured for base knife 1551
        // and the DLC modules SubFCaxe 1566, SubFCknife 1567, SoulFCbone 1722.
        // Original siblings are requested only from the main shot (field644=0)
        // and inherit its spawn position; each sibling uses its own table index.
        const bool multicapable=k->id==1551||k->id==1566||k->id==1567||k->id==1722;
        const int extra=multicapable?(level>=8?2:level>=4?1:0):0;
        if(k->pattern==Pattern::Heal&&hp==maxHp)return false;
        int instances=0,last=-1;
        for(auto& s:active)if(s.ttl>s.age&&s.effect==k->id){
            // A second press releases a channel without charging another cast.
            if(k->sustain()){s.ttl=0;return false;}
            if(last!=s.serial){++instances;last=s.serial;}
        }
        if(instances>=std::max(k->count,1)||active.size()+n+extra>8)return false;
        if(k->metered()?!gear.beginChannel(mp):!gear.commit(mp))return false;
        if(k->pattern==Pattern::Heal)hp+=std::min(-k->power,maxHp-hp);
        ++serial;
        for(int i=0;i<n;++i)spawn(k->family,k->id,facing,std::max(0,k->power),x,y,k,i,level,0);
        for(int j=1;j<=extra;++j)
            spawn(k->family,k->id,facing,std::max(0,k->power),x,y,k,0,level,j);
        return true;
    }
    // Used by replay probes for pre-existing projectiles, without a player.
    void launch(int family,int effect,int dir,int damage,float x,float y){
        if(!room()||family<0||family>6||damage<=0||std::abs(float(dir))!=1||
           !std::isfinite(x)||!std::isfinite(y)||serial>=108000)return;
        const int index=roster22::rowOf(roster22::skills,effect);
        ++serial;
        spawn(family,effect,dir,damage,x,y,index<0?nullptr:&roster22::skills[index],0);
    }
    void spend(int id){for(auto& s:active)if(s.serial==id)s.ttl=0;}
    // External cancel for class-11/dual controllers (serial 0 = all). This is
    // the port of virtual slot +92 (sub_8249C260 byte365=1): id1/id2/id7 start
    // their fade/destroy sequence; other ids ignore it as in the original
    // controllers. Runtime wiring on owner hurt/death/cancel belongs to the
    // integration boundary (see logs/INTEGRATION.md).
    bool cancelDual(int serial=0){
        bool any=false;
        for(auto& s:active)if(s.family==9&&(!serial||s.serial==serial)){
            s.cancel();any=true;
        }
        return any;
    }

    // P14 sub_824501D0 charges SOUL+42 multiplied by elapsed seconds.
    // At the fixed simulation rate one tick costs exactly rate/60 MP.
    // The opening tick is charged. A release edge never incurs a debit.
    void settle(const roster22::Loadout& gear,int& mp){
        if(mp>=100)manaFraction=0;
        for(auto& s:active)if(s.ttl>s.age&&s.upkeep&&s.period==0){
            if(s.effect!=gear.skillId()||(mp==0&&manaFraction<s.upkeep)){
                s.ttl=0;
                continue;
            }
            if(manaFraction<s.upkeep){--mp;manaFraction+=60;}
            manaFraction-=s.upkeep;
        }
    }
    void step(const topology19::Terrain& map,float x,float y,int dir,int& mp){
        for(auto& s:active){
            if(!s.ttl||++s.age>=s.ttl){s.ttl=0;continue;}
            if(s.upkeep&&s.period>0&&s.age%s.period==0){
                if(mp<s.upkeep){s.ttl=0;continue;}
                mp-=s.upkeep;
            }
            move(map,s,x,y,dir);
        }
        // Stable compaction matters to hit order and same-cast limits.
        std::erase_if(active,[](const Spell& s){return !s.ttl;});
        aimed=false;goalX=goalY=0;
    }
private:
    // Numeric kinematics are native approximations unless documented with a
    // source cue. Durations refer to 60 Hz gameplay ticks, never presentation.
    void spawn(int family,int id,int dir,int damage,float x,float y,const roster22::Skill* k,int index,int level=0,int sub=0){
        Spell s;
        s.serial=serial;s.family=family;s.effect=id;s.dir=dir;s.damage=damage;
        s.originX=s.x=x;s.originY=s.y=y;s.ttl=65;s.lane=index+sub;
        s.form=k?k->pattern:Pattern::Unbound;
        using enum Pattern;
        switch(s.form){
        case Unbound:s.vx=3.25f;break;
        case Dart:s.vx=(id==1675||id==1862)?10.f:5.5f;
            s.rx=9;s.ry=4;break;
        case Axe:s.vx=2.35f;s.vy=-5.6f;s.rx=s.ry=11;s.ttl=90;s.repeat=14;break;
        case Water:s.vx=3.6f;s.vy=-2;break;
        case Return:s.vx=5;s.vy=id==1557?-1.5f:0;s.repeat=12;s.ttl=76;break;
        case Ricochet:s.vx=5;s.vy=3;s.bounces=5;s.ttl=110;s.repeat=8;break;
        case Orbit:s.ttl=100;s.repeat=14;s.rx=s.ry=11;break;
        case Glide:s.vx=2.25f;s.ttl=154;break;
        case Ball:s.vx=3.5f;s.vy=-2.6f;s.ttl=118;s.bounces=4;s.repeat=12;break;
        case Grenade:s.vx=3;s.vy=-3;s.ttl=72;break;
        case Charge:s.vx=3.5f;s.vy=2;s.ttl=60;break;
        case Wave:s.vx=2.75f;s.ttl=54;s.ry=14;s.repeat=15;break;
        case Field:s.ttl=90;s.repeat=16;s.rx=s.ry=11;break;
        case Beam:s.ttl=22;s.rx=12;s.ry=7;s.repeat=9;s.x+=dir*12;break;
        case Flare:s.vx=4.5f;s.rx=s.ry=12;break;
        case Puppet:s.vx=3.25f;s.vy=-2.5f;s.ttl=82;break;
        case Spore:s.vx=1.25f;s.vy=-.5f;s.ttl=128;s.rx=s.ry=14;s.repeat=18;break;
        case Spike:case Root:s.x+=dir*25;s.ttl=58;s.ry=18;s.rx=10;s.repeat=14;break;
        case Familiar:s.vx=2;s.repeat=18;break;
        case Guided:s.vx=3;s.ttl=112;break;
        case Arc:s.vx=3.6f;s.vy=-3.35f;s.ttl=80;break;
        case Reach:s.ttl=18;s.rx=21;s.x+=dir*22;s.ry=10;break;
        case Hop:s.vx=2.75f;s.vy=-3;s.bounces=5;s.ttl=125;s.repeat=15;break;
        case Guard:s.ttl=38;break;
        case Fan:s.vx=4.5f;s.vy=1.6f*(index-1);break;
        case Siphon:s.rx=28;s.x+=dir*30;s.ry=14;s.repeat=24;break;
        case Float:break;
        case Flame:s.ttl=40;s.rx=22;s.ry=10;s.repeat=10;s.x+=dir*24;break;
        case Swarm:s.vx=2.5f;s.ttl=115;s.repeat=15;break;
        case Runner:s.vx=3.5f;s.ttl=100;s.repeat=14;break;
        case Spirits:s.vx=index<2?-1.5f:1.5f;s.vy=(index%2?1.f:-1.f)*(index<2?3:2);
            s.ttl=118;break;
        case Drain:s.ttl=24;s.rx=s.ry=64;break;
        case Heal:s.ttl=32;break;
        case Bolt:s.ttl=15;s.rx=30;s.ry=8;s.x+=dir*32;s.repeat=7;break;
        case Dragon:s.vx=4.5f;s.ttl=84;s.rx=18;s.ry=16;s.repeat=14;break;
        case Bird:s.vx=1;s.vy=-4.5f;s.ttl=64;s.repeat=12;break;
        }
        if(k&&k->sustain()){
            s.upkeep=k->cost;s.period=k->metered()?0:(k->interval>0?k->interval:10);
            s.ttl=108001;
        }
        // Verified launch constants from the supplied DLC shot modules.
        // 60 simulation steps/s. P27 binds skill level 0..8: byte158 /
        // field516 thresholds 4 and 8 select the multi-projectile layout
        // and the three velocity pairs measured in module data.
        switch(id){
        case 1551: // Base knife, 8252B158 and 8252B578.
            // byte158 selects one of three measured spawn layouts:
            // 0..3 single, 4..7 two, 8 three. sub is the sibling index.
            {
                float dx=14,dy=-10;
                if(sub==0){
                    if(level>=4&&level<8){dx=15;dy=-12;}
                }else if(sub==1){
                    dx=level>=8?16:13;dy=level>=8?-14:-8;
                }else{
                    dx=12;dy=-6;
                }
                s.x+=dir*dx;s.y+=dy;s.vx=600.f/60;s.vy=0;break;
            }
        case 2066:
            // dllshotGlyphGlobus 84791BD0 creates one secondary request.
            // 847A5278 builds +/-pi/12, 84792160 applies 400 px/s.
            s.x+=dir*28;s.y-=10;s.ttl=270;
            s.vx=386.3703308105469f/60;
            s.vy=(index?-1:1)*(103.52761840820312f/60);
            s.repeat=k?k->interval:12;break;
        case 1563:s.vx=350.f/60;s.vy=-100.f/60;s.ttl=120;break;
        case 1564:s.vx=120.f/60;s.ttl=300;break;
        case 1565:s.vx=100.f/60;s.vy=0;s.ttl=1800;break;
        case 1566:{ // SubFCaxe: three pairs at module+7412 selected by field644.
            // Original probe (field516 level): main idx0 plus sibling requests
            // idx1/2 at levels 4..7/8; all spawn at the same origin.
            constexpr float pair[][2]={{60,-330},{100,-310},{140,-290}};
            const int b=std::clamp(sub,0,2);
            s.vx=pair[b][0]/60;s.vy=pair[b][1]/60;s.ttl=600;break;
        }
        case 1722:{ // SoulFCbone: three pairs at module+7412 selected by field644.
            // Per-shot timing fields at module+7444/+7456 are 0,0.04,0.02 and
            // 0,4,2; they affect the module's six-frame visual cycle, not the
            // launch velocity. Siblings spawn at the same origin.
            constexpr float pair[][2]={{60,-330},{80,-330},{100,-330}};
            const int b=std::clamp(sub,0,2);
            s.vx=pair[b][0]/60;s.vy=pair[b][1]/60;s.ttl=600;break;
        }
        case 1567:{ // SubFCknife: x offsets {0,-4,-12}, y {-4,0,4} at
            // module+7412/+7424 plus the field788-gated (+8,-4) forward/rise
            // shift (slot1404 true for the main shot). Probe: dir=+1 spawns
            // (508,372)/(504,376)/(496,380), dir=-1 mirrors x, vx=300*dir.
            constexpr float xo[]={0,-4,-12},yo[]={-4,0,4};
            const int b=std::clamp(sub,0,2);
            s.x+=dir*(8.f+xo[b]);s.y+=-4.f+yo[b];
            s.vx=300.f/60;s.vy=0;s.ttl=300;break;
        }
        }
        s.vx*=dir;
        active.push_back(s);
    }
    static float wave(int tick){
        // Piecewise linear periodic phase avoids device-specific libm trig.
        int phase=tick%64;
        return (phase<16?phase:(phase<48?32-phase:phase-64))/16.f;
    }
    void move(const topology19::Terrain& map,Spell& s,float x,float y,int dir){
        using enum Pattern;
        int t=s.age;
        if(s.family==9){
            s.partIndex=-1;dual25::advance(s);
            if(s.phase==7)for(auto& p:s.parts)if(!p.age)
                if(auto floor=map.floor(int(p.x),int(p.oy)-12,int(p.oy)+38))
                    p.y=*floor-15;
            return;
        }
        switch(s.form){
        case Guard:case Float:case Heal:case Drain:s.x=x;s.y=y;s.dir=dir;return;
        case Orbit:case Field:{
            int a=t*(s.form==Orbit?2:1)+s.lane*21;
            float radius=s.form==Orbit?36.f:31.f;
            s.x=x+radius*wave(a+16);s.y=y+radius*wave(a);return;
        }
        case Reach:case Siphon:case Flame:case Bolt:
            s.x=x+dir*(s.rx+3);s.y=y;s.dir=dir;return;
        case Root:case Spike:{
            if(auto floor=map.floor(int(s.x),int(s.originY)-4,int(s.originY)+48))
                s.y=float(*floor)-s.ry;
            return;
        }
        case Beam:{
            float length=0;
            for(int i=1;i<=std::min(172,24+t*13);++i){
                int q=int(x)+dir*i;
                if(q<0||q>=map.width()||map.solid(q,int(y)))break;
                length=float(i);
            }
            s.rx=length*.5f;s.x=x+dir*s.rx;s.y=y;s.dir=dir;
            if(!length)s.ttl=0;
            return;
        }
        case Return:
            if(s.effect==1564){
                // FC cross travels out for 0.3 s, decelerates for 0.6 s,
                // then returns at -120 px/s. Catch window is 6 by 16 per side.
                if(t>18&&t<=54)s.vx-=s.dir*(400.f/3600);
                if(t>=54){
                    s.vx=-2.f*s.dir;
                    if(std::abs(s.x-x)<6&&std::abs(s.y-y)<16){s.ttl=0;return;}
                }
                break;
            }
            if(!s.phase){
                s.vx-=s.dir*.185f;
                if(s.effect==1557)s.vy+=.075f;
                if(t>=28)s.phase=1;
            }
            if(s.phase){
                if(std::abs(s.x-x)<9&&std::abs(s.y-y)<14){s.ttl=0;return;}
                s.vx=std::clamp((x-s.x)*.18f,-5.f,5.f);
                s.vy=std::clamp((y-s.y)*.2f,-4.f,4.f);
                s.dir=s.vx<0?-1:1;
            }
            break;
        case Charge:case Grenade:
            if(s.phase)return;
            // The grenade text explicitly specifies a one-second fuse.
            if(t>=(s.form==Grenade?60:46)){s.ignite();return;}
            s.vy+=.21f;break;
        case Water:case Puppet:
            if(s.phase)return;
            s.vy+=s.effect==1565?640.f/3600:.20f;break;
        case Dart:if(s.effect==1563)s.vy+=640.f/3600;break;
        case Axe:case Arc:case Ball:case Hop:
            s.vy+=(s.effect==1566||s.effect==1722)?640.f/3600:.18f;break;
        case Runner:
            if(auto floor=map.floor(int(s.x+s.vx),int(s.y)-14,int(s.y)+40))
                s.vy=std::clamp(float(*floor)-s.y-8,-4.f,4.f);
            else s.vy=std::min(s.vy+.19f,6.f);
            break;
        case Guided:case Spirits:case Familiar:{
            if(s.form==Spirits&&t<7)break;
            bool familiar=s.form==Familiar;
            bool lock=aimed&&std::abs(goalX-x)<=360&&std::abs(goalY-y)<=240;
            if(!lock&&!familiar){if(s.form==Spirits)s.vx=3.25f*s.dir;break;}
            float dx=(lock?goalX:x-dir*24)-s.x,dy=(lock?goalY:y-17+4*wave(t))-s.y;
            float scale=std::max(1.f,std::max(std::abs(dx),std::abs(dy)));
            float speed=std::min(scale,familiar?3.5f:4.f);
            s.vx+=(dx/scale*speed-s.vx)*.28f;s.vy+=(dy/scale*speed-s.vy)*.28f;
            if(std::abs(s.vx)>.2f)s.dir=s.vx<0?-1:1;
            if(familiar){s.x+=s.vx;s.y+=s.vy;return;}
            break;
        }
        case Wave:case Swarm:case Dragon:s.vy=wave(t*2);break;
        case Glide:s.vy=wave(t)*.8f+.2f;break;
        case Spore:
            if(s.upkeep){s.x=x+dir*(22+wave(t)*20);s.y=y+wave(t+16)*14;return;}
            s.vy=wave(t)*.5f-.17f;break;
        default:break;
        }
        const int count=std::max(1,int(std::ceil(std::max(std::abs(s.vx),std::abs(s.vy)))));
        float dx=s.vx/count,dy=s.vy/count;
        for(int j=0;j<count;++j){
            float px=s.x+dx,py=s.y+dy;
            if(px<0||py<0||px>=map.width()||py>=map.height()){s.ttl=0;return;}
            bool ground=dy>=0&&map.platform(int(px),int(py))&&int(py)>int(s.y);
            if(!map.solid(int(px),int(py))&&!(ground&&(s.form==Water||s.form==Puppet||
                s.form==Grenade||s.form==Charge||s.form==Ball||s.form==Hop))){
                s.x=px;s.y=py;continue;
            }
            bool side=map.solid(int(px),int(s.y));
            if(s.form==Ricochet||s.form==Ball||s.form==Hop){
                if(--s.bounces<0){s.ttl=0;return;}
                if(side)s.vx=-s.vx;
                else s.vy=s.form==Hop?-3.6f:-s.vy*(s.form==Ricochet?1.f:.78f);
            }else if(s.form==Grenade){
                if(side)s.vx=0;
                s.vx*=.8f;s.vy=0;
            }else if(s.form==Charge&&!side)s.vy=0;
            else if(s.form==Water||s.form==Charge)s.ignite();
            else if(s.form==Return&&!s.phase)s.phase=1;
            else if(s.form==Puppet&&!side&&dy>0)s.phase=1;
            else s.ttl=0;
            return;
        }
    }
};

} // namespace world22
