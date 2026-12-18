#pragma once
#include "play.hpp"
namespace campaign {
struct Plan {
    int hero=0;
    int distance=13;
    int skill=0;
    int evade=0;
    int headDelay=3;
    int charge=38;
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
bool incoming(const Play& p,int lead){
    const auto& e=p.raid;
    if(!lead||p.immune>=10)return false;
    if(e.state==raid23::State::Casting&&e.signal.pending&&e.signal.tick-e.time<lead*3)return true;
    for(auto b:e.shots)if(b.life){
        for(int j=0;j<6+lead*4;++j){
            if(b.dlc()){
                b.advance();
                if(!b.life)break;
            }else{
                b.x+=b.vx;
                if(b.kind==raid23::Shot::Arc)b.vy+=.075f;
                b.y+=b.vy;
            }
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
    if(ready&&f.grounded&&swing&&d>plan.distance+plan.charge){
        down=away;
        if(p.dir==-facing&&!(prev&Dash))down|=Dash;
    }else if(d>plan.distance||p.dir!=facing)down=towards;
    if(!ready||(down&Dash))return down;
    bool high=e.y-r.y-r.h>56;
    int lead=(plan.skill==1855&&!e.form)?0:plan.evade;
    bool hop=(high&&d<=plan.distance+45&&swing)||incoming(p,lead);
    if(f.grounded&&hop&&!(prev&Jump))down|=Jump;
    // Wait for the rising sword to meet the small head hitbox.
    bool rising=high&&!f.grounded&&f.vy< -5.5f+plan.headDelay*.235f;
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
    if((jump||incoming(p,plan.evade))&&p.foot.grounded&&p.attack<0)down|=Jump;
    if(!(prev&Strike)&&p.attack<0&&std::abs(gap)<desired+26&&(!jump||!p.foot.grounded))down|=Strike;
    if(p.gear.skillId()!=1655&&!p.gear.cooldown&&p.mp>=p.gear.cost()&&!(prev&Skill))down|=Skill;
    return down;
}
inline bool fight(Run& run,Plan plan,int wait){
    auto& p=run.p;
    int stale=0,best=p.raid.hp;
    for(int i=0;i<7200&&!p.frozen()&&!p.raid.dead();++i){
        unsigned m=plan.hero?pursuit(p,run.last,plan):closeCombat(p,run.last,plan);
        if(i<wait)m=0;
        run.step(m);
        if(p.raid.hp<best){best=p.raid.hp;stale=0;}
        if(++stale>580)return false;
    }
    return !p.frozen()&&p.raid.dead();
}
// Compare ordinary input continuations against copies of the current
// state. Commit only the selected buttons through the production step.
inline bool rolling(Run& run,int window,int hpPrice){
    auto base=strategy(run.p.stageIndex);
    int stuck=0;
    int start=run.p.ticks;
    while(run.p.ticks-start<7200&&!run.p.frozen()&&!run.p.raid.dead()){
        Tape best,trial;
        float high=-1e9f;
        Play q=run.p;
        for(int dist:{21,26,32,38,44,48,50,53,54,56,58,60,63,71}){
            for(int a=0;a<7;++a){
                auto plan=base;
                plan.distance=dist;
                plan.evade=a%5;plan.headDelay=a%4;plan.charge=28+8*(a%4);
                q=run.p;
                unsigned last=run.last;
                trial.clear();
                for(int j=0;j<window&&!q.frozen()&&!q.raid.dead();++j){
                    unsigned k=plan.hero?pursuit(q,last,plan):closeCombat(q,last,plan);
                    if(a==5&&j<14)k=0;
                    if(a==6&&j==0)k|=Jump;
                    ch1::advance(q,k,last);last=k;
                    trial.push_back(k);
                }
                if(q.frozen())continue;
                auto target=q.raid.target();
                float range=std::abs(q.foot.x-target.x-target.w*.5f);
                float score=-q.raid.hp+q.hp*hpPrice+q.immune*.42f-q.stagger*1.1f-
                    std::abs(range-47)*.14f+(q.raid.dead()?10000:0);
                if(score>high){high=score;best=trial;}
            }
        }
        if(best.empty())return false;
        int hp=run.p.raid.hp;
        run.apply(best);
        if(run.p.raid.hp==hp){if(++stuck>5)return false;}else stuck=0;
    }
    return run.p.raid.dead()&&run.p.hp>0;
}
inline bool combat(Run& run){
    const auto plan=strategy(run.p.stageIndex);
    int least=run.p.raid.hp;
    auto attempt=[&](Plan choice,int duration,int health){
        Run trial=run;
        bool ok=duration?rolling(trial,duration,health):fight(trial,choice,0);
        if(ok||trial.p.raid.hp<least){
            least=trial.p.raid.hp;
            std::cerr<<"window="<<duration<<" dist="<<choice.distance<<" lead="<<choice.evade
                     <<" enemy="<<least<<" hp="<<trial.p.hp<<" ";
            ch1::log(trial.p);
        }
        if(ok)run=std::move(trial);
        return ok;
    };
    if(attempt(plan,0,0))return true;
    for(int evade:{1,3,0})for(int dist:{50,54,58,35,44,30,20,13,26}){
        auto c=plan;c.distance=dist;c.evade=evade;
        if(attempt(c,0,0))return true;
    }
    for(int w:{118,76,150,91,172,105})if(attempt(plan,w,7))return true;
    return false;
}
}
