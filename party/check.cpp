#include "../lan/room.hpp"
#include "../lan/view.hpp"
#include "../campaign/scene.hpp"
#include <chrono>
#include <iostream>
#include <thread>
#include <cassert>
using namespace native19;
using namespace std::chrono_literals;
using namespace lan24;
static auto standard(){return journey::standard(5);}
#include "replay.hpp"
using namespace replay25;
static void fixture(){
    Coop c(journey::start(5,false,standard()));
    std::cout<<replay25::play(c)<<std::endl;
}
static void unit(){
    // Boundary fixtures are separate from the above unmodified playthrough.
    Coop base(journey::start(3,false,journey::standard(3)));
    std::array<Input,6> in{};
    for(int i=1;i<6;++i)base.join(i);
    for(int i=0;i<20;++i)base.advance(in);
    {
        auto c=base;
        in.fill(unpack(Union|512,Union|512));c.advance(in);
        int total=0;
        for(int i=0;i<6;++i){
            assert(c.player(i).mp==40&&c.links[i].active>0);
            total+=c.player(i).spells.serial;
        }
        assert(total==3);
        for(auto& s:in)s.pressed=0;
        c.advance(in);
        for(int i=0;i<6;++i)assert(c.player(i).mp==40);
    }
    {
        auto c=base;
        in.fill({});in[5]=unpack(Union|512,Union|512);c.advance(in);
        assert(c.links[5].request==0);
        in.fill({});in[0]=unpack(Union,Union);c.advance(in);
        assert(c.links[0].active&&c.player(5).spells.serial==1&&!c.player(0).spells.serial);
        assert(c.links[0].action==dual25::select(c.player(5).gear.hero,c.player(0).gear.hero));
    }
    for(int fault=0;fault<5;++fault){
        auto c=base;
        in.fill({});in[0]=unpack(Union|512,Union|512);
        c.advance(in);assert(c.links[0].wait);
        in.fill({});in[1]=unpack(Union,Union);
        if(fault==0)c.player(1).mp=59;
        if(fault==1)c.player(1).foot.x+=25;
        if(fault==2)c.player(0).foot.y-=9;
        if(fault==3)in[0]=unpack(Jump,Jump);
        if(fault==4)c.player(0).spells.active.resize(8);
        c.advance(in);assert(!c.links[0].active&&!c.links[0].wait&&c.player(0).mp==100);
    }
    // P27 R4: id2 wave cancel lifecycle (original external cancel path +
    // interruption/death/partner disconnect/consecutive cast/residual).
    // Use a two-seat party so seat 1 is the only candidate partner.
    {
        auto pairBase=[&](){
            Coop t(journey::start(3,false,journey::standard(3)));
            t.join(1);
            std::array<Input,2> idle{};
            for(int n=0;n<20;++n)t.advance(idle);
            return t;
        };
        std::array<Input,2> pin{};
        auto castWave=[&](Coop& c){
            pin.fill({});pin[0]=pin[1]=unpack(Union|512,Union|512);
            c.advance(pin);
            assert(c.links[0].active&&c.links[0].action==2);
            assert(c.player(0).spells.serial==1&&c.player(0).spells.active.size()==1);
            assert(c.player(0).spells.active.front().family==9&&
                   c.player(0).spells.active.front().phase==2&&
                   !c.player(0).spells.active.front().cancelPending);
        };
        {
            auto c=pairBase();castWave(c);
            pin.fill({});
            while(c.player(0).spells.active.front().ctrlState!=1)c.advance(pin);
            assert(!c.player(0).spells.active.front().cancelPending);
            assert(c.player(0).spells.active.front().canHit());
            // Interruption by damage while the pair action is active.
            c.player(0).hp-=10;
            c.advance(pin);
            assert(!c.links[0].active&&!c.links[1].active&&!c.links[0].wait&&!c.links[1].wait);
            assert(!c.player(0).spells.active.empty()&&c.player(0).spells.active.front().cancelPending);
            int fade=0;
            while(!c.player(0).spells.active.empty()&&fade<200){
                for(auto& s:c.player(0).spells.active)assert(!s.canHit());
                c.advance(pin);++fade;
            }
            assert(fade<125&&c.player(0).spells.active.empty());
        }
        {
            auto c=pairBase();castWave(c);
            pin.fill({});for(int n=0;n<5;++n)c.advance(pin);
            c.player(1).hp=0;c.advance(pin);
            assert(!c.links[0].active&&!c.links[1].active&&c.links[1].spirit);
            assert(!c.player(0).spells.active.empty()&&c.player(0).spells.active.front().cancelPending);
        }
        {
            auto c=pairBase();castWave(c);
            pin.fill({});
            while(c.player(0).spells.active.front().ctrlState!=1)c.advance(pin);
            c.disconnect(1);
            assert(!c.links[0].active&&!c.links[1].active&&c.links[1].spirit);
            assert(!c.player(0).spells.active.empty()&&c.player(0).spells.active.front().cancelPending);
            c.advance(pin);
            assert(!c.player(0).spells.active.empty()&&!c.player(0).spells.active.front().canHit());
        }
        {
            auto c=pairBase();castWave(c);
            pin.fill({});
            while(c.player(0).spells.active.front().ctrlState!=1)c.advance(pin);
            c.disconnect(0);
            assert(!c.links[0].active&&!c.links[1].active&&c.links[0].spirit);
            assert(!c.player(0).spells.active.empty()&&c.player(0).spells.active.front().cancelPending);
        }
        {
            auto c=pairBase();castWave(c);
            pin.fill({});for(int n=0;n<10;++n)c.advance(pin);
            c.links[0].active=c.links[1].active=1;
            c.advance(pin);
            assert(!c.links[0].active&&!c.links[1].active);
            assert(c.player(0).spells.active.size()==1&&c.player(0).spells.active.front().cancelPending);
            c.player(0).mp=c.player(1).mp=100;
            for(int n=0;n<13;++n)c.advance(pin);
            assert(c.player(0).spells.active.size()==1);
            pin[0]=pin[1]=unpack(Union|512,Union|512);c.advance(pin);
            assert(c.player(0).spells.serial==2);
            bool fresh=false,old=false;
            for(auto& s:c.player(0).spells.active)if(s.family==9&&s.phase==2){
                if(s.serial==2){fresh=true;assert(!s.cancelPending);}
                else {old=true;assert(s.cancelPending);}
            }
            assert(fresh&&old);
        }
        {
            // Request/response path pre-sets links[0].action=2 before pairUp;
            // the new wave must survive link setup instead of self-canceling.
            auto c=pairBase();
            pin.fill({});pin[0]=unpack(Union|512,Union|512);c.advance(pin);
            assert(c.links[0].wait&&c.links[0].action==2);
            pin.fill({});pin[1]=unpack(Union,Union);c.advance(pin);
            assert(c.links[0].active&&c.links[1].active);
            assert(c.player(0).spells.serial==1&&c.player(0).spells.active.size()==1);
            assert(!c.player(0).spells.active.front().cancelPending);
        }
    }
    {
        auto c=base;
        c.player(5).hp=0;in.fill({});
        for(int i=0;i<120;++i)c.advance(in);
        int mp=c.player(5).mp;
        in[5]=unpack(Interact|Skill,Interact|Skill);c.advance(in);
        assert(!c.player(5).hp&&c.player(5).mp==mp&&!c.player(5).spells.serial);
        c.player(0).water=c.player(1).water=1;
        in.fill({});in[0]=in[1]=unpack(Interact,Interact);c.advance(in);
        assert(c.player(5).hp==303&&!c.player(0).water&&c.player(1).water);
        c.world.ticks=107999;in.fill({});c.advance(in);assert(!c.player(1).water);
    }
    std::cout<<"PASS fixtures: triple fusion, held input, reversed request, full pool, MP, range, cancel, double rescue, expiry\n";
}
static void network(int i,int port){
    Config cfg;cfg.host=i==0;cfg.ip=cfg.peerIp="127.0.0.1";cfg.code="150831";
    cfg.stage=5;cfg.players=6;cfg.port=port;
    auto g=standard();
    if(!i)assert(cfg.gear.restore(g.hero,g.weapon,g.armor,g.skill));
    Room room;assert(room.start(cfg));
    bool waiting=true;int prev=-1;Audit a;
    auto until=std::chrono::steady_clock::now()+50s;
    while(std::chrono::steady_clock::now()<until){
        auto state=room.state();
        if(waiting&&room.connected()==i+1){std::cout<<"ready "<<i<<std::endl;waiting=false;}
        if(state==State::Loading){
            auto key=std::string(world22::worlds[5].key);
            assert(room.load(ch1::asset((key+"_set.dat").c_str()),ch1::asset((key+"_hit.hit2").c_str())));
        }else if(state==State::Playing){
            auto& c=*room.game();int t=c.world.ticks;
            assert(room.slot()==i);
            auto in=sample(i,t);if(prev==t)in.pressed=0;prev=t;
            if(room.step(in)){
                a.step(c);if(c.world.ticks==3350){std::cout<<a.report(c)<<std::endl;std::this_thread::sleep_for(250ms);return;}
                continue;
            }
        }else if(state==State::Closed||state==State::Failed)throw std::runtime_error(room.reason());
        std::this_thread::sleep_for(80us);
    }
    throw std::runtime_error("session timed out");
}
int main(int argc,char**argv){
    if(argc==1){fixture();unit();}
    else network(std::stoi(argv[1]),std::stoi(argv[2]));
}
