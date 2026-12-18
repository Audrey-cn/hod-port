// One standable arena entry per duel. All subsequent movement, damage and
// healing come from ordinary rising-edge inputs, including on replay.
#include "trial.hpp"
#include "../route/route.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace native19;

namespace {
struct Plan {
    int hero=0;
    int distance=13;
    int skill=0;
    int evade=0;
};
Plan strategy(int stage){
    // Alucard's air swing reaches the head. Save his drain for close range
    // in the three-form duel. The other two fights use a guided projectile.
    switch(stage){
        case 5: return {1,54,1855,3};
        case 6: return {1,50,1852,1};
        case 9: return {1,42,1852,1};
        case 7: case 10: return {0,28};
        default: return {};
    }
}
void equip(roster22::Loadout& gear,Plan plan){
    auto best=gear;
    for(int i=0;i<250;++i){
        if(gear.incoming(100)<best.incoming(100))best=gear;
        gear.cycle(1,1);
    }
    gear=best;
    for(int i=0;i<145;++i){
        if(gear.damage()+gear.reach()/2>best.damage()+best.reach()/2)best=gear;
        gear.cycle(0,1);
    }
    gear=best;
    if(plan.skill&&!gear.restore(plan.hero,gear.weaponId(),gear.armorId(),plan.skill))
        throw std::runtime_error("unavailable skill in duel loadout");
}
bool incoming(const Play& p,int lead){
    const auto& e=p.raid;
    if(!lead||p.immune>=10)return false;
    if(e.state==raid23::State::Casting&&e.signal.pending&&e.signal.tick-e.time<lead*3)return true;
    for(auto b:e.shots)if(b.life){
        for(int j=0;j<6+lead*4;++j){
            b.x+=b.vx;
            if(b.kind==raid23::Shot::Arc)b.vy+=.075f;
            b.y+=b.vy;
            if(std::abs(b.x-p.foot.x)<13&&std::abs(b.y-p.foot.y+18)<25)return true;
        }
    }
    return false;
}
bool inReach(const Play& p,raid23::Rect target,float distance,bool jump){
    // Project a tentative swing onto the current target box. The estimate
    // can miss moving targets. Only Play's collision code can register hits.
    bool air=jump||!p.foot.grounded;
    float y=p.foot.y,vy=jump?-5.5f:p.foot.vy;
    for(int j=0;j<18;++j){
        if(air){
            y+=vy;vy+=.235f;
            if(y>=p.raid.baseY&&vy>0)y=p.raid.baseY;
        }
        auto b=cast22::blade(p.gear.hero,air?118:114,j);
        if(b.w&&b.h&&y+b.y<target.y+target.h&&y+b.y+b.h>target.y&&
           b.x+b.w+p.gear.reach()+target.w*.5f>distance-2)return true;
    }
    return false;
}
unsigned pursuit(const Play& p,unsigned prev,Plan plan){
    const auto& e=p.raid;
    const auto& f=p.foot;
    const auto& a=p.gear;
    auto r=e.target();
    float gap=r.x+r.w*.5f-f.x,d=std::abs(gap);
    int facing=gap>0?1:-1;
    unsigned towards=gap>0?128:64,away=gap>0?64:128;
    bool swing=p.attack<0||p.attack+1>=cast22::duration(a.hero,p.stance);
    bool ready=p.dash<=1&&p.stagger<=1;
    unsigned down=0;
    // Dash is backwards. Face away before pressing it, then turn to attack.
    if(ready&&f.grounded&&swing&&d>plan.distance+38){
        down=away;
        if(p.dir==-facing&&!(prev&Dash))down|=Dash;
    }else if(d>plan.distance||p.dir!=facing)down=towards;
    if(!ready||(down&Dash))return down;
    bool high=e.y-r.y-r.h>56;
    int lead=(plan.skill==1855&&!e.form)?0:plan.evade;
    bool hop=(high&&d<=plan.distance+45&&swing)||incoming(p,lead);
    if(f.grounded&&hop&&!(prev&Jump))down|=Jump;
    // Wait for the rising sword to meet the small head hitbox.
    bool rising=high&&!f.grounded&&f.vy< -5.5f+3*.235f;
    if(!rising&&swing&&!(prev&Strike)&&d<plan.distance+13&&e.vulnerable()&&
       inReach(p,r,d,down&Jump))down=towards|(down&Jump)|Strike;
    bool cast=plan.skill!=1855||(e.vulnerable()&&p.hp<292&&d<62);
    if(cast&&!(prev&Skill)&&p.mp>=a.cost()&&!a.cooldown)down|=Skill;
    return down;
}
unsigned closeCombat(const Play& p,unsigned prev,Plan plan){
    const auto& e=p.raid;
    auto r=e.target(),alt=e.limb();
    if(alt.w&&alt.y+alt.h>r.y+r.h)r=alt;
    float gap=r.x+r.w/2-p.foot.x;
    int desired=std::min(90.f,r.w*.5f+plan.distance+p.gear.reach()*.7f);
    unsigned down=0;
    if(std::abs(gap)>desired||((gap>=0)!=(p.dir>0)))down|=gap>0?128:64;
    bool jump=(p.foot.y-r.y-r.h)>32;
    if(jump&&p.foot.grounded&&p.attack<0)down|=Jump;
    if(!(prev&Strike)&&p.attack<0&&std::abs(gap)<desired+26&&(!jump||!p.foot.grounded))down|=Strike;
    if(!p.gear.cooldown&&p.mp>=p.gear.cost()&&!(prev&Skill))down|=Skill;
    return down;
}
bool duel(int stage,bool hard){
    auto plan=strategy(stage);
    std::string key=world22::worlds[stage].key;
    Play p(ch1::asset((key+(hard?"_set_hard.dat":"_set.dat")).c_str()),
           ch1::asset((key+"_hit.hit2").c_str()),hard,stage,plan.hero);
    equip(p.gear,plan);
    trial23::enter(p);
    Play replay=p;
    ch1::Tape tape;
    unsigned prev=0;
    int hits=0;
    auto& e=p.raid;
    for(int i=0;i<7200&&!p.ended()&&!e.dead();++i){
        unsigned down=plan.hero?pursuit(p,prev,plan):closeCombat(p,prev,plan);
        int old=e.hp;
        tape.push_back(down);
        ch1::advance(p,down,prev);prev=down;
        if(old>e.hp)++hits;
    }
    // Re-read the exact RLE masks and verify independently of the planner.
    std::stringstream encoded;
    ch1::write(encoded,tape);
    prev=0;
    for(unsigned mask:ch1::read(encoded)){
        ch1::advance(replay,mask,prev);prev=mask;
    }
    if(replay.raid.dead()!=e.dead()||replay.raid.hp!=e.hp||replay.raid.form!=e.form||
       replay.hp!=p.hp||replay.mp!=p.mp||replay.ticks!=p.ticks||replay.spells.serial!=p.spells.serial||
       replay.foot.x!=p.foot.x||replay.foot.y!=p.foot.y)
        throw std::runtime_error("divergent duel replay");
    auto& a=p.gear;
    bool cleared=e.dead()&&p.hp>0&&hits>0&&e.form+1==raid23::get(stage)->forms;
    if(cleared){
        std::string file="private/duel-"+std::to_string(stage)+"-"+std::to_string(int(hard))+".rle";
        std::ofstream out(file);
        out<<encoded.str();
        out.close();
        if(!out)throw std::runtime_error("cannot write duel tape "+file);
        std::ifstream saved(file);
        if(!saved||ch1::read(saved)!=tape)throw std::runtime_error("invalid duel tape "+file);
    }
    std::cout<<"chapter="<<stage+1<<" hard="<<hard<<" hero="<<plan.hero
        <<" weapon="<<a.weaponId()<<" armor="<<a.armorId()
        <<" skill="<<a.skillId()<<" damage="<<a.damage()<<" hits="<<hits<<" casts="<<p.spells.serial
        <<" heroHP="<<p.hp<<" bossHP="<<e.hp<<" ticks="<<p.ticks
        <<" forms="<<e.form+1<<" replay=1 dead="<<cleared<<std::endl;
    return cleared;
}
}
int main(){
    int wins=0;
    for(int stage=1;stage<11;++stage)for(bool hard:{false,true})wins+=duel(stage,hard);
    std::cout<<"duels="<<wins<<"/20"<<std::endl;
    return wins==20?0:1;
}
