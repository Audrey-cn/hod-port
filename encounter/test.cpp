#include "trial.hpp"
#include "../core/cooperative.hpp"
#include <cassert>
#include <iostream>
#include <set>
using namespace native19;
Play scene(int stage,bool hard,int hero){
    std::string key=world22::worlds[stage].key;
    return Play(ch1::asset((key+(hard?"_set_hard.dat":"_set.dat")).c_str()),
            ch1::asset((key+"_hit.hit2").c_str()),hard,stage,hero);
}
int main(){
    int trials=0,opens=0;
    std::set<int> prizes;
    for(int stage=0;stage<11;++stage)for(bool hard:{false,true}){
        auto p=scene(stage,hard,stage);
        auto start=trial23::gold(p);
        int chest=p.props.findTarget(start,true);
        assert(chest>=0&&p.props.list[chest].type==4&&p.props.findTarget(start,false)!=chest);
        for(int h=0;h<12;++h)for(auto& d:p.bag.chests()){
            roster22::Loadout gear;assert(gear.reset(h));
            for(int frame=1;frame<=64;++frame){
                int id=reward23::draw(d,gear,p.seed(),frame,4,h%6);
                assert(p21::Pouch::known(id)&&treasure23::eligible(id,h));
                prizes.insert(id);++opens;
            }
        }
        if(!stage)continue;
        trial23::enter(p);
        p.foot=start;p.updateProps(unpack(Interact,Interact));
        assert(!p.cleared&&!p.completion.frame);
        trial23::enter(p);
        while(!p.ended())p.tick(trial23::input(p));
        assert(p.hp>0&&p.cleared&&p.defeated()&&p.completion.claimed==1&&p.completion.awards[0]>0);
        auto saved=p.pouch.encode();
        p21::Pouch restored;assert(restored.decode(saved)&&restored.encode()==saved);
        int frame=p.ticks;
        p.settleShare(0,p.pouch,p.gear);
        p.tick(unpack(Interact,Interact));
        assert(p.ticks==frame&&saved==p.pouch.encode());
        p.cleared=false;p.completion={};p.bag.restore(0);p.props.list[chest].start=-1;p.foot=start;
        p.ticks=108000;p.updateProps(unpack(Interact,Interact));
        assert(!p.cleared&&!p.completion.frame);
        p.ticks=1080;p.hp=0;p.updateProps(unpack(Interact,Interact));assert(!p.cleared);
        std::cout<<"chapter="<<stage+1<<" hard="<<hard<<" tick="<<frame<<" forms="<<p.raid.form+1<<" bolts="<<p.raid.fired<<std::endl;
        ++trials;
    }
    assert(trials==20);
    std::cout<<"PASS arena="<<trials<<" eligibility_draws="<<opens<<" unique_rewards="<<prizes.size()<<std::endl;
}
