#pragma once
#include "../sync/state.hpp"
#include "../roster/proficiency.hpp"
#include <span>
#include "dual.hpp"
namespace native19 {
// One authoritative scene. A slot owns only the avatar and contact history.
// Map, boss, floor motion, actors, treasure, lights and walls live in Play.
class Coop {
    struct Slot {
        Avatar hero;
        int hook=-1,launch=0,cooldown=0,nearby=-1,boss=-1;
        std::vector<int> ambient,field,guard,zombie,bell;
        Slot(const Play& p,int key):
            ambient(p.lastHit.size(),-1),field(p.field.objects.size(),-1),
            guard(p.guards.size(),-1),zombie(p.mobs.size(),-1),bell(p.props.list.size(),-1){
            if(!hero.gear.reset(key))throw std::invalid_argument("unavailable hero");
            hero.preview=hero.gear;hero.foot=p.foot;hero.dir=p.dir;
        }
        void exchange(Play& p){
            using std::swap;
            swap(hero,static_cast<Avatar&>(p));
            swap(hook,p.props.hook);swap(launch,p.props.launch);
            swap(cooldown,p.props.cooldown);swap(nearby,p.props.nearby);
            swap(boss,p.boss.hitLatch());swap(ambient,p.lastHit);
            for(size_t i=0;i<field.size();++i)swap(field[i],p.field.objects[i].lastHit);
            for(size_t i=0;i<guard.size();++i)swap(guard[i],p.guards[i].lastHit);
            for(size_t i=0;i<zombie.size();++i)swap(zombie[i],p.mobs[i].lastHit);
            for(size_t i=0;i<bell.size();++i)swap(bell[i],p.props.list[i].hit);
        }
    };
    std::vector<Slot> members;
public:
    Play world;
    explicit Coop(Play lead):world(std::move(lead)){
        if(world.ticks||world.frozen())throw std::invalid_argument("late start");
        members.reserve(5);
    }
    size_t size()const{return 1+members.size();}
    Avatar& player(int i){
        return i?members.at(size_t(i)-1).hero:static_cast<Avatar&>(world);
    }
    int nearby(int i)const{return i?members.at(size_t(i)-1).nearby:world.props.nearby;}
    void join(int key){
        if(size()>=6||world.ticks)throw std::invalid_argument("party sealed");
        members.emplace_back(world,key);
    }
    #include "../party/flow.inc"
    void advance(std::span<const Input> controls){
        if(controls.size()!=size()||world.cleared||world.ticks>=108000)
            throw std::invalid_argument("invalid frame");
        for(auto c:controls)if((c.down|c.pressed)&~8147u)
            throw std::invalid_argument("unshared local input");
        world.seats=int(size());world.partyTarget.reset();
        std::array<Input,6> inputs{};
        std::copy(controls.begin(),controls.end(),inputs.begin());
        prepare(inputs);
        float closest=0;
        for(size_t i=0;i<size();++i){
            auto& a=player(int(i));
            if(!a.hp)continue;
            if(!world.stageIndex){
                float cy=a.foot.y-a.contactTop()+a.contactHeight()*.5f;
                if(world.boss.canSee(world.map,a.foot.x,cy)){
                    world.partyTarget={{a.foot.x,cy}};break;
                }
                continue;
            }
            if(!world.raid.inRoom(world.map,a.foot.x,a.foot.y))continue;
            float dist=std::abs(world.raid.x-a.foot.x)+std::abs(world.raid.y-a.foot.y);
            if(!world.partyTarget||dist<closest){closest=dist;world.partyTarget={{a.foot.x,a.foot.y}};}
        }
        bool first=true;
        for(size_t i=0;i<size();++i){
            auto& a=player(int(i));
            if(!a.hp||world.cleared)continue;
            if(i)members[i-1].exchange(world);
            world.seat=int(i);
            world.advanceActor(inputs[i],first,true,converge(int(i)));
            if(i)members[i-1].exchange(world);
            // P27 R5: apply the original actor active-skill cancel as soon as
            // the seat update produced hurt/stagger/action change/death.
            productionInterrupt(int(i));
            // P27 R6: after chest rewards/pickups have updated the seat's P21
            // pouch, derive category 6/7/8 skill level from owned copies on the
            // same authoritative Coop tick (all peers see identical pouch data).
            roster22::proficiency::syncSkillLevel(player(int(i)).gear,player(int(i)).pouch);
            first=false;
        }
        if(first)throw std::logic_error("party defeated");
        finish(inputs);
        world.seat=0;world.partyTarget.reset();
        if(world.cleared)for(size_t i=0;i<size();++i)world.settleShare(int(i),player(int(i)).pouch,player(int(i)).gear);
        world.camera();
    }
    uint64_t digest()const{
        sync20::Digest d;
        d.capture(world);d.add(size());
        for(auto& slot:members){
            auto& a=slot.hero;
            d.body(a.foot);
            for(int n:{a.swing,a.stance,int(a.crouch),a.dash,a.land,a.drop,a.anim,a.age,a.score,
                       int(a.events),a.dir,a.jumps,a.attack,a.stagger,a.immune,a.hp,a.mp,slot.hook,
                       slot.launch,slot.cooldown,slot.nearby,slot.boss,a.spells.serial})d.add(n);
            if(a.slide)d.add(0x534c0000u|unsigned(a.slide));
            auto hash=a.gear.digest();d.add(hash>>32);d.add(hash);
            d.add(a.spells.active.size());
            a.spells.captureExtra(d);
            for(auto& s:a.spells.active){
                d.add(s.serial);d.add(s.family);d.add(s.effect);d.add(s.dir);d.add(s.damage);
                d.add(s.age);d.add(s.ttl);d.real(s.x);d.real(s.y);d.real(s.vx);d.real(s.vy);
            }
            for(auto& row:p21::catalog)d.add(a.pouch.count(row.id));
            for(auto v:{&slot.ambient,&slot.field,&slot.guard,&slot.zombie,&slot.bell})
                for(int n:*v)d.add(n);
        }
        partyDigest(d);
        return d.value;
    }
};
// P27 R6 single-player wiring helper: app/native.cpp calls this after the
// authoritative Play update and after decoding the persisted pouch.
inline void syncSkillProficiency(Play& p){
    roster22::proficiency::syncSkillLevel(p.gear,p.pouch);
}
}
