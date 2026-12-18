#pragma once
#include "input.hpp"
#include "../route/route.hpp"
#include <bit>

namespace sync20 {
using native19::Play;

// Public mutable gameplay fields only. Never hash object representations or addresses.
struct Digest {
    uint64_t value=0xcbf29ce484222325ULL;
    void add(uint32_t word){value=(value^word)*0x100000001b3ULL;}
    void real(float v){add(std::bit_cast<uint32_t>(v));}
    void body(const topology19::Body& b){
        real(b.x);real(b.y);real(b.vx);real(b.vy);add(b.grounded);add(b.wall);add(b.ceiling);
    }
    void box(const ambient19::Hitbox& h){add(h.x);add(h.y);add(h.w);add(h.h);}
    void capture(const Play& p){
        p.raid.capture(*this);p.completion.capture(*this);
        add(p.stageIndex);add(p.gear.digest()>>32);add(p.gear.digest());
        add(p.spells.serial);add(p.spells.active.size());
        p.spells.captureExtra(*this);
        for(auto& s:p.spells.active){
            add(s.serial);add(s.family);add(s.effect);add(s.dir);add(s.damage);
            add(s.age);add(s.ttl);real(s.x);real(s.y);real(s.vx);real(s.vy);
        }
        add(p.field.objects.size());
        for(auto& a:p.field.objects){
            add(a.kind);real(a.x);real(a.y);add(a.dir);add(a.hp);add(a.age);add(a.lastHit);
        }
        add(p.ticks);body(p.foot);add(p.dir);add(p.jumps);add(p.attack);add(p.stance);add(p.swing);
        add(p.stagger);add(p.immune);add(p.hp);add(p.mp);add(p.crouch);add(p.dash);add(p.land);
        if(p.slide)add(0x534c0000u|unsigned(p.slide));
        add(p.drop);add(p.anim);add(p.age);add(p.score);add(p.events);add(p.paused);add(p.cleared);
        add(p.props.hook);add(p.props.launch);add(p.props.cooldown);add(p.props.nearby);add(p.props.opened);
        auto devices=p.props.digest();add(uint32_t(devices>>32));add(uint32_t(devices));
        add(p.bag.mask());add(p.hard);add(p.journal);
        add(p.page.tab);add(p.page.row);add(p.pouch.selected());
        for(auto& row:p21::catalog){add(row.id);add(p.pouch.count(row.id));}
        for(auto& w:p.walls.list){add(w.index);add(w.brokenAt);add(w.taken);}
        if(p.scale){add(p.scale->riding());real(p.scale->y(0));real(p.scale->previous(0));}
        add(p.guards.size());
        for(auto& g:p.guards){
            real(g.x);real(g.y);add(g.dir);add(g.hp);add(g.clip);add(g.age);add(g.cooldown);add(g.lastHit);
            for(auto& b:g.boxes){real(b.x);real(b.y);real(b.w);real(b.h);}
        }
        for(auto [id,n]:p.bag.inventory()){add(id);add(n);}
        p.boss.capture(*this);add(p.boss.hp);add(p.boss.active);real(p.boss.x);real(p.boss.y);add(unsigned(p.boss.phase()));
        for(int y:{364,816,1200,1584,1776})add(p.boss.floorIntact(y));
        add(p.boss.sprites().size());
        for(auto& a:p.boss.sprites()){
            add(a.action);add(a.age);real(a.x);real(a.y);add(a.dir);real(a.angle);
        }
        add(p.others.active.size());
        for(auto& a:p.others.active){
            add(a.stageIndex);add(a.member);add(a.generation);add(a.visible);
            real(a.x);real(a.y);add(a.dir);add(a.action);add(a.age);add(a.hp);box(a.hitbox);box(a.weapon);
        }
        add(p.others.shots.size());add(p.others.fired);
        for(auto& s:p.others.shots){
            add(s.owner);add(s.room);add(s.dir);add(s.action);add(s.age);add(s.visible);
            real(s.x);real(s.y);real(s.vx);real(s.vy);real(s.gravity);box(s.hitbox);add(s.remaining);
        }
        for(auto& r:p.tower){add(r.actor);real(r.vy);}
        for(int n:p.lastHit)add(n);
        for(auto& m:p.mobs){
            body(m.foot);add(m.action);add(m.age);add(m.hp);add(m.dir);add(m.gone);add(m.lastHit);
        }
        for(auto& l:p.lights)add(l.broken);
        for(auto& f:p.floors.items()){real(f.x);real(f.y);real(f.dx);real(f.dy);}
        add(p.sparks.size());
        for(auto& s:p.sparks){add(s.type);add(s.age);add(s.ttl);real(s.x);real(s.y);}
        add(p.hearts.size());
        for(auto& h:p.hearts){body(h.foot);add(h.age);real(h.center);}
    }
};

struct Replica {
    Play play;
    Mask held=0;
    Digest chain;
    Tick tick() const {return Tick(play.ticks);}
    uint64_t apply(Mask input,bool loseEdge=false){
        if(play.frozen())throw std::logic_error("step after termination");
        // loseEdge is fault injection on the consumer side only.
        ch1::advance(play,input,loseEdge?input:held);
        held=input;
        Digest state;state.capture(play);
        chain.add(input);chain.add(uint32_t(state.value>>32));chain.add(uint32_t(state.value));
        return state.value;
    }
};

struct Record {Tick tick;Mask input;uint64_t state,chain;};
constexpr Tick checkpointInterval=120;

// A checkpoint belongs to the receiver, including its previous input mask.
// A complete corrected sequence must verify before the receiver is replaced.
class Recovery {
    Replica saved;
public:
    explicit Recovery(const Replica& verified):saved(verified){}
    Tick at() const {return saved.tick();}
    void checkpoint(const Replica& verified){saved=verified;}
    bool repair(Replica& receiver,std::span<const Record> authoritative) const{
        if(authoritative.empty()||authoritative.size()>checkpointInterval||
           at()+authoritative.size()!=receiver.tick())return false;
        Replica candidate=saved;
        for(const auto& r:authoritative){
            if(r.tick!=candidate.tick()+1||!valid(r.input)||candidate.play.frozen()||
               candidate.apply(r.input)!=r.state||candidate.chain.value!=r.chain)return false;
        }
        receiver=std::move(candidate);
        return true;
    }
};
}
