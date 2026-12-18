#pragma once
#include "../base/stage.hpp"
#include "../core/catalog.hpp"
#include "../core/field.hpp"
#include "../encounter/encounter.hpp"
#include "../encounter/settlement.hpp"
#include "../core/spells.hpp"
#include "../cast/cast.hpp"
#include "../roster/effects.hpp"
#include "../boss/boss.hpp"
#include "../chapter/pouch.hpp"
#include "../chapter/page.hpp"
#include "../chapter/guard.hpp"
#include "../chapter/walls.hpp"
#include "../chapter/balance.hpp"
#include "../loot/loot.hpp"
#include "../machinery/machinery.hpp"
#include "../hazards/mechanisms.hpp"
#include "../topology/topology.hpp"
#include "../actors/ambient.hpp"
#include "../topology/floors.hpp"
#include <algorithm>
#include <array>
#include <vector>
#include <cmath>
#include <optional>
#include <mutex>
#include <utility>

namespace native19 {
enum Buttons : unsigned {Jump=1, Strike=2, Zoom=4, Pause=8, Dash=16, Reset=32, Interact=1024, Skill=2048, Union=4096};
enum Event : unsigned { Leap=1, Slash=2, Hit=4, Damage=8, Break=16, Revive=2048, UnionCue=4096 };
struct Input {int x=0,y=0;unsigned down=0,pressed=0;};
inline Input unpack(unsigned mask,unsigned edge) {
    return {int(bool(mask&128))-int(bool(mask&64)),int(bool(mask&256))-int(bool(mask&512)),mask,edge};
}
// The UI thread timestamps changes on receipt. Advancing several ticks in
// one presentation frame must not give an earlier tick a later button press.
class Commands {
    struct Sample {int64_t time;unsigned down,edge;};
    // Dynamic transition log: no fixed ring or silent overflow merge. Each
    // throughTransition() call returns at most one queued transition in timestamp order,
    // so press, release and press-again remain distinct ticks even when their
    // timestamps both precede one deadline.
    std::vector<Sample> entries;
    size_t begin=0;
    unsigned held=0;
    std::mutex mutex;
public:
    void clear(){
        std::lock_guard lock(mutex);entries.clear();begin=0;held=0;
    }
    void push(int64_t time,unsigned down,unsigned edge){
        std::lock_guard lock(mutex);
        entries.push_back({time,down,edge});
    }
    // Local simulation latches all edges due within a tick and the final held state.
    // Lockstep consumes ordered transitions to preserve rapid repeated presses.
    Input through(int64_t deadline,bool ordered=false){
        std::lock_guard lock(mutex);
        unsigned edges=0;
        while(begin<entries.size()&&entries[begin].time<=deadline){
            auto s=entries[begin++];
            held=s.down;
            if(begin==entries.size()){entries.clear();begin=0;}
            else if(begin>64&&begin*2>=entries.size()){
                entries.erase(entries.begin(),entries.begin()+static_cast<long>(begin));
                begin=0;
            }
            edges|=s.edge;
            if(ordered)break;
        }
        return unpack(held,edges);
    }
    Input throughTransition(int64_t deadline){
        return through(deadline,true);
    }
    bool queued(){
        std::lock_guard lock(mutex);return begin<entries.size();
    }
};
struct Clock {
    int64_t last=0,scaled=0;
    void resume(){last=scaled=0;}
    template<class F> void update(int64_t time,Commands& commands,F advance,int64_t maxDelta=250000000,bool ordered=false) {
        if(!last){last=time;return;}
        if(time<=last)return;
        auto dt=std::min<int64_t>(time-last,maxDelta);
        last=time;scaled+=dt*60;
        while(scaled>=1000000000) {
            scaled-=1000000000;
            advance(commands.through(time-scaled/60,ordered));
        }
    }
};
struct Box {
    float l,t,w,h;
    bool touches(Box o) const {return l<o.l+o.w && l+w>o.l && t<o.t+o.h && t+h>o.t;}
};
struct CollisionStep { int end,x,y,w,h; };
namespace tracks {
#include "../private/combat.inc"
}
template<size_t N> inline std::optional<Box> current(const CollisionStep (&rows)[N],int tick,float x,float y,int dir){
    for(auto& r:rows) if(tick<r.end){
        if(!r.w||!r.h)return {};
        return Box{x+(dir>0?r.x:-r.x-r.w),y+r.y,float(r.w),float(r.h)};
    }
    return {};
}
struct Spark {int type,age,ttl;float x,y;};
struct Heart {topology19::Body foot;int age;float center;};
struct Mob {
    topology19::Body foot;
    int action=0,age=0,hp=tracks::undeadHealth,dir=-1;
    bool gone=false;
    int lastHit=-1;
};
struct Prop {float x,y;bool broken=false;};
struct Avatar {
    int swing=0,stance=114;
    bool crouch=false;
    topology19::Body foot{};
    int dash=0,land=0,drop=0,anim=0,age=0,score=0,slide=0;
    // p_soma action 22, frames 109..115. The body box starts at -16
    // throughout the 3+3+3+3+10+10+10 tick clip. Its bottom is -4.
    static constexpr int slideLength=42;
    int contactTop()const{return slide?16:crouch?22:36;}
    int contactHeight()const{return slide?12:contactTop();}
    unsigned events=0;
    p21::Pouch pouch;
    roster22::Loadout gear,preview;
    world22::Spells spells;
    int skeletonHp=0;
    int water=0; // Session inventory, never persisted in Pouch.
    int dir=1,jumps=0,attack=-1,stagger=0,immune=0,hp=303,mp=100;
};
struct Play : Avatar {
    topology19::Terrain map;
    stage18::Stage setup;
    stage18::World objects;
    stage20::Mechanisms props;
    boss20::Boss boss;
    loot20::Bag bag;
    machinery20::Machines machines;
    ambient19::Enemies others;
    struct Passenger {size_t actor;float vy;};
    std::vector<Passenger> tower;
    std::vector<int> lastHit;
    topology19::MovingFloors floors;
    std::vector<Spark> sparks;
    std::vector<Heart> hearts;
    std::vector<Prop> lights,books;
    std::vector<Mob> mobs;
    int ticks=0,zoom=0;
    bool paused=false,cleared=false;
    int best=0,personalBest=0,notice=0;
    bool journal=false,hard=false,nextHard=false,writable=true;
    p21::Page page;
    p21::Walls walls;
    std::optional<p21::Scale> scale;
    std::vector<p21::guard::Soldier> guards;
    int stageIndex=0,nextStage=0;
    std::array<int,2> clearMask{};
    bool secondPage=false;
    world22::Field field;
    raid23::Encounter raid;
    reward23::Settlement completion;
    int seat=0,seats=1;
    std::optional<std::pair<float,float>> partyTarget;
    bool defeated()const{return stageIndex?raid.dead():boss.defeated();}
    bool fighting()const{return stageIndex?(raid.engaged()&&raid.inRoom(map,foot.x,foot.y)):boss.active;}
    int bossHp()const{return stageIndex?raid.hp:boss.hp;}
    int bossTotal()const{return stageIndex?raid.maxHp:boss.maxHp;}
    uint64_t seed()const{return world22::worlds[stageIndex].hash^(uint64_t(hard)<<63);}
    void settleShare(int slot,p21::Pouch& recipient,const roster22::Loadout& loadout){
        completion.award(slot,recipient,bag,loadout,seed());
    }
    void encounterStep(bool advance,Box body,std::optional<Box> weapon,std::optional<Box> extra){
        if(!stageIndex||raid.dead())return;
        if(advance){
            auto [px,py]=partyTarget.value_or(std::pair{foot.x,foot.y});
            raid.tick(map,px,py);
        }
        if(!raid.vulnerable()||!raid.inRoom(map,foot.x,foot.y))return;
        int old=raid.hp;
        if(attack>=0)for(auto& b:{weapon,extra})if(b&&raid.damage({b->l,b->t,b->w,b->h},gear.damage(),seat,swing)){
            effect(12,b->l+b->w*.5f,b->t+b->h*.5f);break;
        }
        for(auto& a:spells.active)if(a.testHit([&](float x,float y,float w,float h){
            return raid.damage({x,y,w,h,dual25::Filter::from(a)},a.damage,seat,-1);
        })){
            auto part=dual25::Filter::from(a).p;
            effect(12,part?part->x:a.x,part?part->y:a.y);a.contact(hp,303);
        }
        if(raid.hp!=old){
            events|=Hit;
            if(!raid.hp){++score;events|=Break;}
        }
        float source=0;
        if(!immune&&raid.contact({body.l,body.t,body.w,body.h},source))hurt(source,raid.power());
    }
    void block(const p21::Walls::Wall& w,bool intact){
        map.block({w.x,w.y,w.x+w.width(),w.y+w.height()},intact);
    }
    bool nearBook() const {
        return foot.grounded && !stagger && !dash && attack<0 &&
            std::any_of(books.begin(),books.end(),[&](const auto& b){
                return std::abs(b.x-foot.x)<=36 && std::abs(b.y-foot.y)<=24;
            });
    }
    float cameraX=0,cameraY=0,viewW=640,viewH=360;
    Play(stage18::Bytes set,stage18::Bytes hit,bool difficult=false,int stage=0,int hero=0):map(hit),setup(stage18::Stage::decode(set)),props(setup,map.width(),map.height()),boss(setup,map),bag(setup),machines(setup),others(setup,map),lastHit(others.active.size(),-1),floors(setup),hard(difficult),nextHard(difficult),walls(setup,map.width(),map.height()),stageIndex(stage),nextStage(stage),field(setup,map),raid(stage,map,difficult) {
        if(stage<0||stage>=int(std::size(world22::worlds))||!gear.reset(hero))
            throw std::invalid_argument("unknown chapter or hero");
        preview=gear;
        const auto& spec=world22::worlds[stage];
        if(!map.valid()||map.width()!=spec.width||map.height()!=spec.height)throw std::invalid_argument("hit2 mismatch");
        auto spawn=topology19::spawns(set);
        if(spawn.empty())throw std::invalid_argument("no spawn");
        auto p=spawn.front();
        foot={float(p.x),float(p.y)};dir=p.right?1:-1;
        map.move(foot,0,32);
        for(auto& w:walls.list)block(w,true);
        // Only move the physical interaction/draw point. Keep the original
        // SET tuple in Bag as the immutable key for claims and snapshots.
        if(stageIndex)for(auto& o:props.list)if(o.kind==stage20::Kind::Chest&&o.type==4){
            if(auto y=props.ground(map,int(o.x),int(o.y)))o.y=*y-32;
        }
        setup.dispatch(false,[](bool){return true;},[&](const auto& req){
            if(auto* a=std::get_if<stage18::Placed>(&req.body)){
                auto h=objects.create(*a);
                auto pos=objects.find(h)->position;
                if(req.raw_name=="balance"){
                    const auto& v=a->params;
                    if(scale||v.size()!=8||v[0]||v[1]||v[4]||v[5])
                        throw std::invalid_argument("unexpected scale");
                    const int radius=(v[2]<<8)|v[3],length=(v[6]<<8)|v[7];
                    if(!radius||radius>map.width()||!length||length>map.height())
                        throw std::invalid_argument("balance outside map");
                    scale.emplace(pos.x,pos.y,radius,length);
                }
                if(req.raw_name=="candle")lights.push_back({float(pos.x),float(pos.y)});
                if(req.raw_name=="menuSwitch")books.push_back({float(pos.x),float(pos.y)});
            }
            if(req.raw_name=="troop"){
                auto& e=std::get<stage18::Entry>(req.body);
                auto y=map.floor(e.arg4,e.arg5-8,e.arg5+80);
                if(!y)throw std::invalid_argument("guard without support");
                guards.emplace_back(e.arg4,*y);
            }
            if(auto* r=std::get_if<stage18::Region>(&req.body);r && req.raw_name=="zombi"){
                int n=std::clamp<int>(r->arg6,1,12);
                for(int k=0;k<n;k++) {
                    float x=r->first.x+(k+.5f)*(r->second.x-r->first.x)/n;
                    mobs.push_back({{x,float(r->first.y)},0,-65*k});
                }
            }
        });
        // The tower is a hollow shaft in HIT2. Attach the five ground
        // actors placed inside it to actual support, so a destroyed floor
        // also releases surviving actors without moving airborne species.
        for(size_t i=0;i<others.active.size();++i){
            auto& e=others.active[i];
            if(stageIndex||e.x<3088||e.x>=3536||(e.name!="axe_am"&&e.name!="minoHD"))continue;
            for(auto& f:props.list)if(f.kind==stage20::Kind::Floor&&f.y>=e.y&&f.y-e.y<=64){
                e.y=f.y;tower.push_back({i,0});break;
            }
        }
        sparks.reserve(16);hearts.reserve(lights.size());
        camera();
    }
    void camera() {
        viewW=zoom==0?640:zoom==1?1280:map.width();viewH=zoom==2?float(map.height()):viewW*9/16;
        cameraX=std::round(std::clamp(foot.x-viewW/2,0.f,map.width()-viewW));
        cameraY=std::round(std::clamp(foot.y-viewH/2-12,0.f,map.height()-viewH));
    }
    std::optional<Box> blade(bool other=false) const {
        if(attack<0)return {};
        std::optional<Box> hit;
        if(!gear.hero){
            if(other)return {};
            hit=current(tracks::weapon,attack,foot.x,foot.y+(stance==116?16:0),dir);
        }else{
            auto b=(other?cast22::blade2:cast22::blade)(gear.hero,stance,attack);
            if(b.w>0&&b.h>0)hit=Box{foot.x+(dir>0?b.x:-b.x-b.w),foot.y+b.y,float(b.w),float(b.h)};
        }
        if(hit){hit->w+=gear.reach();if(dir<0)hit->l-=gear.reach();}
        return hit;
    }
    void aimSpells(){
        if(!spells.seeking())return;
        float nearest=360.f*360.f;
        auto sample=[&](float x,float y){
            float dx=x-foot.x,dy=y-foot.y+20;
            float dist=dx*dx+dy*dy;
            if(dist<nearest&&std::abs(dy)<=240){
                nearest=dist;
                spells.target(x,y);
            }
        };
        for(const auto& e:field.objects)if(e.hp>0){
            const auto& sp=world22::species[e.kind];
            sample(e.x+e.dir*(sp.left+sp.width*.5f),e.y+sp.top+sp.height*.5f);
        }
        for(const auto& e:others.active)if(e.visible&&e.hp>0&&e.name!="fafni"){
            const auto& h=e.hitbox;
            if(h.w>0&&h.h>0)sample(e.x+h.x+h.w*.5f,e.y+h.y+h.h*.5f);
        }
        for(const auto& m:mobs)if(!m.gone&&m.hp>0&&m.age>=0&&m.action==1)
            sample(m.foot.x,m.foot.y-18);
        for(const auto& g:guards)if(g.hp>0)sample(g.x,g.y-18);
        if(!stageIndex&&boss.active&&boss.hp>0)sample(boss.x,boss.y-36);
        // Permit the same player runtime in the headless build without raids.
        if(stageIndex)[&](auto& state){
            if constexpr(requires{state.raid.target();state.raid.limb();}){
                auto& enemy=state.raid;
                if(enemy.vulnerable()&&enemy.inRoom(map,foot.x,foot.y)){
                    for(auto b:{enemy.target(),enemy.limb()})if(b.w>0&&b.h>0)
                        sample(b.x+b.w*.5f,b.y+b.h*.5f);
                }
            }
        }(*this);
    }
    int projectile(Box target){
        for(auto& s:spells.active)if(s.testHit([&](float x,float y,float w,float h){
                return target.touches({x,y,w,h})&&
                       dual25::Filter::from(s).allows(target.l,target.t,target.w,target.h);
            })){
            int dealt=s.damage;s.contact(hp,303);return dealt;
        }
        return 0;
    }
    void effect(int type,float x,float y){
        int len=type==12?tracks::duration12:type==35?tracks::duration35:tracks::duration63;
        sparks.push_back({type,0,len,x,y});
    }
    void pickup(bool advance=true){
        if(advance)
        std::erase_if(sparks,[](auto& s){return ++s.age>=s.ttl;});
        for(auto& h:hearts){
            auto& b=h.foot;
            if(advance&&!b.grounded){
                float x=h.center+std::sin(.11f*h.age)*9;
                map.move(b,x-b.x,b.vy,3,6);
                b.vy=std::min(1.25f,b.vy+.13f);
            }
            if(advance)++h.age;
            if(h.age>5 && std::abs(b.x-foot.x)<12 && b.y>=foot.y-40 && b.y<foot.y+6){
                mp=std::min(100,mp+5);h.age=600;events|=1024;
                effect(35,b.x,b.y-8);
            }
        }
        std::erase_if(hearts,[](auto& h){return h.age>=600;});
    }
    void hurt(float from,int raw=12){
        if(spells.block())return;
        if(!hp&&skeletonHp>0)skeletonHp=std::max(0,skeletonHp-std::max(1,raw));
        else hp=std::max(0,hp-gear.incoming(raw));
        immune=90;stagger=18;attack=-1;dash=0;
        props.hook=-1;props.cooldown=18;
        foot.vx=foot.x<from?-2.5f:2.5f;foot.vy=-2;events|=Damage;
        effect(63,foot.x,foot.y-22);
    }
    bool standingClear()const{
        for(int y=int(foot.y)-36;y<int(foot.y)-16;++y)
            for(int x=int(foot.x)-6;x<int(std::ceil(foot.x))+6;++x)
                if(map.wall(x,y))return false;
        return true;
    }
    void updateMobs(bool advance=true){
        auto weapon=blade();
        auto extra=blade(true);
        auto damage=[&](Box box,int& last){
            if(attack>=0 && last!=swing && ((weapon&&weapon->touches(box))||(extra&&extra->touches(box)))){
                last=swing;return gear.damage();
            }
            return projectile(box);
        };
        Box body{foot.x-6,foot.y-contactTop(),12,float(contactHeight())};
        if(weapon)for(auto& c:lights)if(!c.broken && weapon->touches({c.x-8,c.y-11,16,21})){
            c.broken=true;events|=Break;
            hearts.push_back({{c.x,c.y,0,-.9f},0,c.x});
            effect(12,c.x,c.y);
        }
        if(advance)for(auto& r:tower){
            auto& e=others.active[r.actor];
            if(!e.visible||!e.hp||boss.floorIntact(e.y))continue;
            r.vy=std::min(6.5f,r.vy+.235f);
            topology19::Body b{e.x,e.y+r.vy};
            props.land(b,e.y,[this](float y){return boss.floorIntact(y);});
            e.y=b.y;if(b.grounded)r.vy=0;
        }
        if(advance)field.tick(map,foot.x,foot.y);
        for(auto& e:field.objects){
            if(e.hp<=0||std::abs(e.x-foot.x)>512||std::abs(e.y-foot.y)>320)continue;
            auto& sp=world22::species[e.kind];
            Box target{e.x+(e.dir>0?sp.left:-sp.left-sp.width),e.y+sp.top,float(sp.width),float(sp.height)};
            if(int d=damage(target,e.lastHit)){
                events|=Hit;effect(12,e.x,e.y-12);e.hp=std::max(0,e.hp-d);
                if(!e.hp)++score;
            }else if(!immune&&target.touches(body)){
                hurt(e.x,std::max(1,sp.power));weapon.reset();
            }
        }
        if(advance)others.tick(map,foot.x,foot.y);
        for(size_t i=0;i<others.active.size();++i){
            auto& e=others.active[i];
            const auto& h=e.hitbox;
            if(!e.visible||e.name=="fafni"||!e.hp||h.w<=0||h.h<=0||std::abs(e.x-foot.x)>192||std::abs(e.y-foot.y)>192)continue;
            Box target{e.x+h.x,e.y+h.y,float(h.w),float(h.h)};
            if(int d=damage(target,lastHit[i])){
                e.hp=std::max(0,e.hp-d);events|=Hit;
                effect(12,e.x,weapon?weapon->t+4:e.y-14);
                if(!e.hp)++score;
            }else if(!immune && e.hp>0 && target.touches(body)){
                hurt(e.x);weapon.reset();
            }
        }
        if(!immune){
            auto strike=others.contact(body.l,body.t,body.w,body.h);
            if(strike.hit){hurt(strike.from);weapon.reset();}
        }
        for(auto& g:guards){
            auto result=g.tick(map,{body.l,body.t,body.w,body.h},
                weapon?p21::guard::Rect{weapon->l,weapon->t,weapon->w,weapon->h}:p21::guard::Rect{},swing,gear.damage(),advance);
            if(!result.hit&&g.hp&&(extra||!spells.active.empty())){
                for(size_t i=0;i<g.boxes.size();++i){
                    auto& b=g.boxes[i];
                    if((p21::guard::contacts[i].mask&3)!=3||b.w<=0||b.h<=0)continue;
                    if(int d=damage({b.x,b.y,b.w,b.h},g.lastHit)){
                        g.hp=std::max(0,g.hp-d);
                        result={true,!g.hp,false};break;
                    }
                }
            }
            if(result.hit){events|=Hit;effect(12,g.x,weapon?weapon->t+4:g.y-18);}
            if(result.killed)++score;
            if(!immune&&result.hurt){hurt(g.x);weapon.reset();}
        }
        encounterStep(advance,body,weapon,extra);
        if(attack<0){weapon.reset();extra.reset();}
        const boss20::Rect player{body.l,body.t,body.w,body.h};
        const auto attackBox=weapon?boss20::Rect{weapon->l,weapon->t,weapon->w,weapon->h}:boss20::Rect{};
        float focus[2]{};
        if(partyTarget){focus[0]=partyTarget->first;focus[1]=partyTarget->second;}
        auto impact=advance?boss.tick(map,player,attackBox,swing,gear.damage(),partyTarget?focus:nullptr):
                            boss.contact(player,attackBox,swing,gear.damage());
        if(!impact.hit&&attack>=0&&extra){
            auto other=boss.strike({extra->l,extra->t,extra->w,extra->h},swing,gear.damage());
            if(other.hit)impact=other;
        }
        for(auto& shot:spells.active)if(boss.active){
            boss20::Result result{};
            if(!shot.testHit([&](float x,float y,float w,float h){
                result=boss.strike({x,y,w,h},shot.hitKey(),shot.damage,dual25::Filter::from(shot));
                return result.hit;
            }))continue;
            shot.contact(hp,303);events|=Hit;effect(12,result.x,result.y);
            if(result.died){++score;events|=Break;impact.hurt=false;}
        }
        if(impact.hit){events|=Hit;effect(12,impact.x,impact.y);}
        if(impact.died){++score;events|=Break;}
        if(!immune&&impact.hurt){hurt(impact.from);weapon.reset();}
        for(auto& m:mobs){
            if(m.gone || std::abs(foot.y-m.foot.y)>320||std::abs(foot.x-m.foot.x)>720)continue;
            if(advance)++m.age;
            if(m.age<0)continue;
            if(m.action==0&&m.age>=std::end(tracks::rise)[-1].end){m.action=1;m.age=0;}
            if(m.action==2){if(m.age>=std::end(tracks::vanish)[-1].end)m.gone=true;continue;}
            auto& e=m.foot;
            if(advance&&m.action==1){
                m.dir=e.x>foot.x?-1:1;
                map.move(e,.32f*m.dir,e.vy,5,36);
                e.vy=std::min(6.f,e.vy+.25f);
            }
            // Original OPD zombie images are left-facing.
            auto enemy=m.action==0 ? current(tracks::rise,m.age,e.x,e.y,-m.dir)
                :current(tracks::walk,m.age%std::end(tracks::walk)[-1].end,e.x,e.y,-m.dir);
            if(!enemy)continue;
            if(int d=damage(*enemy,m.lastHit)){
                m.hp=std::max(0,m.hp-d);events|=Hit;
                effect(12,e.x,weapon?weapon->t+4:e.y-14);
                if(!m.hp){m.action=2;m.age=0;++score;}
            }else if(!immune && enemy->touches(body)){
                hurt(e.x);weapon.reset();
            }
        }
    }
    void updateProps(Input in,bool party=false){
        using stage20::Kind;
        auto weapon=blade();
        float rockSource=0;
        if(!immune&&props.rockHits(foot.x,foot.y,contactTop(),contactHeight(),&rockSource)){
            hurt(rockSource);
            weapon.reset();
        }
        for(auto& o:props.list){
            if(o.kind!=Kind::Fire&&(std::abs(foot.x-o.x)>400||std::abs(foot.y-o.y)>400))continue;
            if(!immune&&props.strikes(o,ticks,foot.x,foot.y,contactTop(),contactHeight())){hurt(o.x);weapon.reset();}
            if(o.kind==Kind::Bell && weapon && swing!=o.hit && weapon->touches({o.x-43,o.y-48,86,90})){
                o.hit=swing;o.start=ticks;events|=Hit;effect(12,weapon->l+24,weapon->t+3);
            }
        }
        if(weapon){
            if(props.attackSwitch(weapon->l,weapon->t,weapon->w,weapon->h,ticks))events|=Hit;
            int i=walls.strike(weapon->l,weapon->t,weapon->w,weapon->h,ticks);
            if(i>=0){
                auto& w=walls.list[i];block(w,false);props.eraseWall(w.drawX,w.drawY,ticks);
                for(int y=w.y+10;y<w.dropY();y+=20)effect(12,w.dropX(),y);
                events|=Break;
            }
        }
        if(hp){
            int i=walls.pickup(foot.x,foot.y,ticks);
            if(i>=0){
                auto& w=walls.list[i];
                if(pouch.collect(w.id)){effect(35,w.dropX(),w.dropY()-8);events|=1024;}
                else w.taken=false;
            }
        }
        for(auto& d:bag.items())if(!d.taken&&hp&&std::abs(foot.x-d.x)<14&&foot.y>=d.y-4&&foot.y<=d.y+36){
            if(pouch.count(d.id)<99 && bag.pickup(d.x,d.y)){pouch.collect(d.id);events|=1024;effect(35,d.x,d.y);}
        }
        props.nearby=props.findTarget(foot,defeated());
        if(!party && props.nearby<0 && hp && ticks<108000 && (in.pressed&(Interact|512)) && nearBook()){
            page.open();page.row=std::max(0,pouch.selected());
            journal=true;notice=0;events|=256;return;
        }
        if(props.nearby<0||stagger||!hp||!(in.pressed&(Interact|512)))return;
        auto& o=props.list[props.nearby];
        if(o.kind==Kind::Chest){
            bool gold=o.type==4;
            if(ticks>=108000||(gold&&(!defeated()||completion.frame)))return;
            auto& rows=bag.chests();
            auto it=std::find_if(rows.begin(),rows.end(),[&](auto& d){
                return d.type==o.type&&d.x==int(o.x)&&(gold||d.y==int(o.y));
            });
            if(it==rows.end()||it->taken)return;
            int index=int(it-rows.begin());
            if(gold&&!completion.seal(ticks,seat,index,seats))return;
            auto* prize=bag.open(it->x,it->y);
            if(!prize)throw std::logic_error("missing chest");
            if(gold){settleShare(seat,pouch,gear);cleared=true;}
            else if(party&&o.type==3)water=1; // SET blue chest, TXRC 16:189
            else{
                int id=reward23::draw(*prize,gear,seed(),ticks,index,seat);
                if(id>0&&id!=0xd0016)pouch.collect(id);
            }
        }
        props.trigger(props.nearby,ticks);
        if(props.transport(map,foot,o))jumps=0;
        effect(35,foot.x,foot.y-26);events|=1024;props.nearby=-1;
    }
    bool ended() const {return cleared || !hp || ticks>=1800*60;}
    bool frozen() const {return paused||journal||ended();}
    bool retry(Input in) const {
        return !journal && frozen() && ((in.pressed&Reset) || (ended() && (in.pressed&(Pause|Jump))));
    }
    // Waking a non-rendering scene is a control event, not elapsed gameplay.
    void wake(Input in){
        if(!frozen())return;
        if(journal){
            if(!in.pressed)return;
            notice=0;
            auto intent=page.key(in.pressed,pouch.rows());
            if(intent==p21::Page::Intent::Close){journal=false;events|=512;return;}
            if(page.tab==0 && pouch.rows())pouch.move(page.row-pouch.selected());
            if(intent==p21::Page::Intent::Use){
                if(pouch.consume(hp,mp,303,100)){events|=1024;notice=28;}else notice=29;
                page.clamp(pouch.rows());
            }
            return;
        }
        if(paused){
            if(in.pressed&(1u<<27))secondPage=!secondPage;
            for(int i=0;i<6;++i){
                int id=i+(secondPage?6:0);
                if((in.pressed&(1u<<(12+i)))&&id<int(std::size(world22::worlds)))nextStage=id;
                if(in.pressed&(1u<<(18+i)))preview.reset(id);
            }
            for(int i=0;i<3;++i){
                int delta=int(bool(in.pressed&(1u<<(24+i))))-int(bool(in.pressed&(1u<<(28+i))));
                if(delta)preview.cycle(i,delta);
            }
        }
        if(paused && (in.pressed&64))nextHard=false;
        if(paused && (in.pressed&128))nextHard=true;
        if(in.pressed&Zoom){zoom=(zoom+1)%3;camera();}
        if(paused && (in.pressed&Pause)){paused=false;nextHard=hard;preview=gear;nextStage=stageIndex;events|=512;}
    }
    void tick(Input in){
        if(frozen()){wake(in);return;}
        if(in.pressed&Pause){paused=true;events|=256;preview=gear;nextStage=stageIndex;secondPage=stageIndex>=6||gear.hero>=6;}
        if(in.pressed&Zoom)zoom=(zoom+1)%3;
        if(frozen()){camera();return;}
        advanceActor(in,true,false);
    }
    // Slot order decides contested pickups. Only the first live player advances
    // the map clock, moving floors, actor scripts and boss pose.
    void advanceActor(Input in,bool advance,bool party,float approach=0){
        if(advance){++ticks;floors.advance(props,ticks);}
        pickup(advance);gear.tick();aimSpells();spells.step(map,foot.x,foot.y-20,dir,mp);
        if(attack>=0 && ++attack>=cast22::duration(gear.hero,stance))attack=-1;
        if(immune)--immune;
        if(stagger)--stagger;
        if(land)--land;
        if(drop)--drop;
        if(dash)--dash;
        // A low tunnel can outlast the animation. Never stand into its
        // ceiling. Keep the low pose there and allow backing out of a dead end.
        if(slide){
            if((slide==1||!foot.grounded||foot.wall||stagger)&&standingClear())slide=0;
            else if(foot.wall||stagger)slide=1;
            else if(slide>1)--slide;
        }
        int wasHook=props.hook;
        bool attached=props.attract(map,foot,!stagger&&!dash&&!slide&&(in.down&(Interact|512)),in.pressed&Jump,jumps);
        bool launched=wasHook>=0&&props.hook<0&&foot.vy==-8.5f;
        if(props.launch>0)--props.launch;
        if(stagger||attached||foot.grounded)props.launch=0;
        if(launched)events|=Leap;
        if(!stagger&&!attached){
            if((in.pressed&Dash)&&!dash&&!slide&&attack<0&&foot.grounded){
                if(in.y>0&&gear.hero==0){
                    if(in.x)dir=in.x>0?1:-1;
                    slide=slideLength;
                }else dash=12;
                events|=128;
            }
            if(!dash&&!slide){
                if(attack<0 && in.x)dir=in.x>0?1:-1;
                if(!launched&&(in.pressed&Jump)){
                    if(in.y>0&&foot.grounded&&(map.platform(int(foot.x),int(foot.y))||floors.supports(foot)||props.supports(foot,ticks)||(scale && scale->riding()>=0))){
                        drop=10;foot.vy=1;
                    }else if(foot.grounded || jumps<2){
                        jumps=foot.grounded?1:2;foot.vy=-5.5f;foot.grounded=false;events|=jumps==1?unsigned(Leap):32u;
                    }
                }
                if((in.pressed&Skill)&&spells.cast(gear,mp,hp,303,dir,foot.x,foot.y-20))
                    events|=Slash;
                if((in.pressed&Strike)&&attack<0){stance=!foot.grounded?118:in.y>0?116:114;attack=0;++swing;events|=Slash;}
            }
            crouch=foot.grounded&&!dash&&!slide&&((attack>=0&&stance==116)||(attack<0&&in.y>0));
            if(slide==1&&in.x)dir=in.x>0?1:-1;
            foot.vx=slide?dir*3.25f:crouch?0:dash?-dir*3.25f:((foot.grounded&&attack>=0)?0:std::clamp(in.x,-1,1)*(props.launch?2.85f:1.65f));
        }
        bool was=foot.grounded;
        // P14 integrates displacement with pre-gravity velocity.
        float prevY=foot.y,prevX=foot.x;
        if(!attached&&!stagger&&spells.hovering())foot.vx=foot.vy=0;
        if(!attached&&!stagger&&approach)foot.vx=approach;
        if(!attached)floors.move(map,foot,foot.vx,foot.vy,6,slide?16:crouch?23:36,drop!=0);
        props.resolve(map,foot,prevX,prevY,ticks,drop!=0,advance);
        props.land(foot,prevY,[this](float y){return boss.floorIntact(y);});
        if(!attached)machines.resolve(map,props,foot,prevX,prevY,ticks,drop!=0);
        if(scale&&advance)scale->step(foot,prevX,prevY,attached||drop!=0);
        if(!foot.grounded&&!attached)foot.vy=std::min(6.5f,foot.vy+.235f);
        if(foot.grounded){jumps=0;if(!was){land=4;events|=64;}}
        if(!attached&&!stagger)spells.relocate(map,foot);
        spells.settle(gear,mp);
        updateMobs(advance);
        if(advance)props.enemyLocks(map,ticks,[&](int room){
            // The raid lives outside Field. Keep its enemySwitch closed
            // through dormant, active, transformation and collapse states.
            if(raid.rule&&raid.room==room&&!defeated())return true;
            const auto here=[&](float x,float y){return map.room(int(x),int(y)-12)==room;};
            for(const auto& e:field.objects)if(e.hp>0&&here(e.x,e.y))return true;
            for(const auto& e:others.active)if(e.hp>0&&here(e.x,e.y))return true;
            for(const auto& e:guards)if(e.hp>0&&here(e.x,e.y))return true;
            for(const auto& e:mobs)if(!e.gone&&e.hp>0&&here(e.foot.x,e.foot.y))return true;
            return false;
        });
        updateProps(in,party);
        int next=slide?22:stagger?30:attack>=0?stance:dash?20:!foot.grounded?
            (foot.vy<0?(jumps==2?10:8):9):land?19:foot.vx!=0?1:in.y>0?5:0;
        age=next==anim?age+1:0;anim=next;
        if(attack>=0)age=attack;
        if(slide)age=slideLength-slide;
        camera();
    }
};
}
