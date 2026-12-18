// Find a guest-only input stream for an idle host with the stock loadout.
// Use the normal controls and target queries even for portals and the prize.
#include "../core/cooperative.hpp"
#include "../campaign/combat/play.hpp"
#include <iostream>
using namespace native19;
namespace {
struct Guest{
    Coop coop;
    ch1::Tape tape;
    explicit Guest(int stage):coop(campaign::fresh(stage)){
        auto& host=coop.world;
        coop.join(host.gear.hero);
        auto& guest=coop.player(1);guest.gear=guest.preview=host.gear;
        if(!host.gear.reset(0))throw std::runtime_error("host profile");
        host.preview=host.gear;
        std::array<Input,2> blank{};coop.advance(blank);coop.advance(blank);
    }
    unsigned last()const{return tape.empty()?0:tape.back();}
    void press(unsigned mask){
        std::array<Input,2> both{{{},unpack(mask,mask&~last())}};
        coop.advance(both);tape.push_back(mask);
    }
    bool entry(const ch1::Tape& nav,int direction){
        auto& p=coop.world;auto& b=coop.player(1);
        bool first=true;
        for(auto m:nav){
            if(!b.hp)return false;
            if(first&&(m&Interact)){
                first=false;
                for(int j=0;j<1100&&b.hp;++j){
                    int i=p.props.findTarget(b.foot,false);
                    if(i>=0&&!b.stagger&&std::abs(p.props.list[i].x-b.foot.x)<10&&(p.props.list[i].kind==stage20::Kind::Painting||
                                           p.props.list[i].kind==stage20::Kind::Frame))break;
                    unsigned down=128;
                    if(direction&&b.foot.grounded&&!(last()&Jump))down|=Jump;
                    press(down);
                }
            }
            press(m);
            if(m&Interact)std::cerr<<"portal "<<b.foot.x<<","<<b.foot.y<<std::endl;
        }
        std::cerr<<"guest="<<b.foot.x<<","<<b.foot.y<<" hp="<<b.hp<<" entry="<<p.ticks<<std::endl;
        return p.raid.inRoom(p.map,b.foot.x,b.foot.y);
    }
    bool battle(int distance,int wait){
        auto& p=coop.world;auto& a=coop.player(1);
        int best=p.raid.hp,stale=0;
        int chest=campaign::gold(p);
        for(int i=0;i<4400&&a.hp&&!p.cleared;++i){
            if(++stale>650)return false;
            if(p.raid.hp<best){best=p.raid.hp;stale=0;}
            unsigned down=0;
            if(p.defeated()){
                float dx=p.props.list[chest].x-a.foot.x;
                down=dx>2?128:dx<-2?64:0;
                if(p.props.findTarget(a.foot,true)==chest&&!(last()&Interact))down|=Interact;
            }else if(i>=wait){
                auto r=p.raid.target(),alt=p.raid.limb();
                if(alt.w&&alt.y+alt.h>r.y+r.h)r=alt;
                float gap=r.x+r.w*.5f-a.foot.x;
                int desired=std::min(90.f,r.w*.5f+distance+a.gear.reach()*.7f);
                if(std::abs(gap)>desired||((gap>=0)!=(a.dir>0)))down|=gap>0?128:64;
                bool jump=a.foot.y-r.y-r.h>32;
                if(jump&&a.foot.grounded&&a.attack<0)down|=Jump;
                if(!(last()&Strike)&&a.attack<0&&std::abs(gap)<desired+26&&(!jump||!a.foot.grounded))down|=Strike;
                if(!a.gear.cooldown&&a.mp>=a.gear.cost()&&!(last()&Skill))down|=Skill;
            }
            press(down);
        }
        return p.cleared&&p.completion.owner==1&&p.completion.claimed==3;
    }
};
}
int main(){
    std::ifstream file("../campaign/tapes/s3.nav.rle");
    auto nav=ch1::read(file);
    if(nav.empty())return 1;
    for(int approach=0;approach<2;++approach){
        Guest stage(3);
        if(!stage.entry(nav,approach))continue;
        for(int d:{13,26,30,50,36,35,44})for(int wait:{0,3,12,23}){
            auto attempt=stage;
            if(!attempt.battle(d,wait))continue;
            std::ofstream file("tapes/s3.guest.rle");
            ch1::write(file,attempt.tape);
            std::cout<<"guest clear tick="<<attempt.coop.world.ticks<<std::endl;
            return file?0:1;
        }
    }
    return 1;
}
