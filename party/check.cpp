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
    // P27 R5: all nine fusions end through the production hurt/death path.
    // Both seats keep paid MP, shared links clear, responsive controllers
    // close their damage window, and a recast starts cleanly.
    {
        struct Case {int a,b,id;};
        const Case cases[]={
            {6,8,0},{0,6,1},{0,1,2},{4,2,3},{2,3,4},
            {7,6,5},{3,6,6},{4,6,7},{9,6,8},
        };
        auto pairFor=[&](int a,int b){
            roster22::Loadout ga;assert(ga.reset(a));
            auto p=journey::start(3,false,{a,ga.weaponId(),ga.armorId(),ga.skillId()});
            Coop t(std::move(p));t.join(b);
            std::array<Input,2> idle{};
            for(int n=0;n<20;++n)t.advance(idle);
            return t;
        };
        std::array<Input,2> pin{};
        auto castDual=[&](Coop& c,int id){
            pin.fill({});pin[0]=pin[1]=unpack(Union|512,Union|512);
            c.advance(pin);pin.fill({});
            const int price=dual25::cost(id);
            assert(c.links[0].active&&c.links[1].active);
            assert(c.links[0].action==id&&c.links[1].action==id);
            assert(c.player(0).mp==100-price&&c.player(1).mp==100-price);
            assert(!c.player(0).spells.active.empty());
            const auto& s=c.player(0).spells.active.front();
            assert(s.family==9&&s.phase==id&&!s.cancelPending);
            return price;
        };
        auto waitAge=[&](Coop& c,int age){
            int guard=0;
            while(guard++<300){
                auto& active=c.player(0).spells.active;
                if(!active.empty()&&active.front().age>=age)return;
                std::array<Input,2> idle{};c.advance(idle);
            }
            assert(false&&"fusion wave never reached expected age");
        };
        for(const auto& k:cases){
            for(int victim=0;victim<2;++victim){
                auto c=pairFor(k.a,k.b);
                const int price=castDual(c,k.id);
                waitAge(c,50);
                int before=c.player(victim).hp;
                if(!victim)c.world.hurt(c.world.foot.x+1,10);
                else{
                    {LocalView view(c,1,0,false,0);c.world.hurt(c.world.foot.x+1,10);}
                }
                std::array<Input,2> idle{};c.advance(idle);
                assert(c.player(victim).hp==before-10);
                assert(!c.links[0].active&&!c.links[1].active);
                assert(!c.links[0].wait&&!c.links[1].wait);
                assert(c.player(0).mp==100-price&&c.player(1).mp==100-price);
                assert(!c.player(0).spells.active.empty());
                for(const auto& s:c.player(0).spells.active)
                    if(s.family==9)assert(s.cancelPending);
            }
        }
        for(const auto& k:cases){
            for(int victim=0;victim<2;++victim){
                auto c=pairFor(k.a,k.b);
                const int price=castDual(c,k.id);
                waitAge(c,50);
                if(!victim)c.world.hurt(c.world.foot.x+1,400);
                else{
                    {LocalView view(c,1,0,false,0);c.world.hurt(c.world.foot.x+1,400);}
                }
                assert(c.player(victim).hp==0);
                std::array<Input,2> idle{};c.advance(idle);
                assert(!c.links[0].active&&!c.links[1].active);
                assert(c.player(0).mp==100-price&&c.player(1).mp==100-price);
                if(!victim)assert(c.player(0).spells.active.empty());
                else for(const auto& s:c.player(0).spells.active)
                    if(s.family==9)assert(s.cancelPending);
                assert(c.links[victim].spirit);
                assert(c.player(1-victim).hp==303);
            }
        }
        for(const auto& k:cases){
            auto c=pairFor(k.a,k.b);
            castDual(c,k.id);
            waitAge(c,50);
            c.disconnect(1);
            assert(!c.links[0].active&&!c.links[1].active&&c.links[1].spirit);
            for(const auto& s:c.player(0).spells.active)
                if(s.family==9)assert(s.cancelPending);
        }
        for(const auto& k:cases){
            auto c=pairFor(k.a,k.b);
            castDual(c,k.id);
            waitAge(c,50);
            c.world.hurt(c.world.foot.x+1,10);
            std::array<Input,2> idle{};
            c.advance(idle);
            assert(!c.links[0].active&&!c.links[1].active);
            for(int n=0;n<20;++n)c.advance(idle);
            if(k.id==0||k.id==1||k.id==2||k.id==7){
                int fade=0;
                while(!c.player(0).spells.active.empty()&&fade++<300)c.advance(idle);
                assert(c.player(0).spells.active.empty());
            }
            c.player(0).mp=c.player(1).mp=100;
            c.player(0).foot.x=c.player(1).foot.x;
            c.player(0).foot.y=c.player(1).foot.y;
            c.player(0).foot.vx=c.player(0).foot.vy=0;
            c.player(0).foot.grounded=true;
            for(int n=0;n<13;++n)c.advance(idle); // rebuild 12-tick proximity dwell
            pin.fill({});pin[0]=pin[1]=unpack(Union|512,Union|512);
            c.advance(pin);pin.fill({});
            assert(c.links[0].active&&c.links[1].active);
            assert(c.player(0).spells.serial==2);
            assert(c.player(0).mp==100-dual25::cost(k.id));
            bool fresh=false;
            for(const auto& s:c.player(0).spells.active)if(s.family==9){
                if(s.serial==2){fresh=true;assert(s.phase==k.id&&!s.cancelPending);}
                else assert(s.cancelPending);
            }
            assert(fresh);
        }
        // In-simulation hurt during Coop::advance (real enemy body contact
        // on chapter 3 ya_skl) cancels the shared wave on that same tick,
        // not one tick later.
        for(const auto& k:cases){
            for(int victim=0;victim<2;++victim){
                auto c=pairFor(k.a,k.b);
                castDual(c,k.id);
                waitAge(c,50);
                auto& foot=c.player(victim).foot;
                auto& foe=c.world.others.active[7];
                assert(foe.visible&&foe.hp>0&&foe.hitbox.w>0&&foe.hitbox.h>0);
                foot.x=foe.x;foot.y=foe.y;foot.vx=foot.vy=0;foot.grounded=true;
                const int hp=c.player(victim).hp;
                std::array<Input,2> idle{};
                c.advance(idle);
                assert(c.player(victim).hp<hp);
                assert(!c.links[0].active&&!c.links[1].active);
                assert(!c.links[0].wait&&!c.links[1].wait);
                for(const auto& s:c.player(0).spells.active)
                    if(s.family==9)assert(s.cancelPending);
            }
        }
        // Six-seat summary: production hurt on one pair only cancels that
        // pair's wave; the other two pairs, all MP and the shared digest stay
        // consistent across every LocalView seat.
        {
            auto c=base;
            std::array<Input,6> all{};all.fill(unpack(Union|512,Union|512));
            c.advance(all);all.fill({});
            for(int i=0;i<6;++i)assert(c.links[i].active&&c.player(i).mp==40);
            assert(c.player(2).spells.serial==1&&c.player(4).spells.serial==1);
            auto& foe=c.world.others.active[7];
            c.world.foot.x=foe.x;c.world.foot.y=foe.y;
            c.world.foot.vx=c.world.foot.vy=0;c.world.foot.grounded=true;
            const int before=c.player(0).hp;
            c.advance(all);
            assert(c.player(0).hp<before);
            assert(!c.links[0].active&&!c.links[1].active);
            assert(c.links[2].active&&c.links[3].active);
            assert(c.links[4].active&&c.links[5].active);
            for(const auto& s:c.player(0).spells.active)
                if(s.family==9)assert(s.cancelPending);
            for(int i=0;i<6;++i)assert(c.player(i).mp==40);
            assert(!c.player(0).spells.active.empty());
            assert(!c.player(2).spells.active.empty()&&!c.player(2).spells.active.front().cancelPending);
            assert(!c.player(4).spells.active.empty()&&!c.player(4).spells.active.front().cancelPending);
            const auto digest=c.digest();
            auto copy=c;assert(copy.digest()==digest);
            for(int i=0;i<6;++i){
                {LocalView view(c,i,i%3,false,99);}
                assert(c.digest()==digest);
            }
        }
        // P27 R6 production growth: collecting duplicate SOUL copies in the
        // live P21 pouch raises the category-6 skill tier on the authoritative
        // Coop tick; the next real Skill input fires the extra projectile.
        {
            auto makeSoul=[&](int skill){
                roster22::Loadout g;assert(g.restore(0,g.weaponId(),g.armorId(),skill));
                auto p=journey::start(3,false,{0,g.weaponId(),g.armorId(),skill});
                assert(p.gear.skillId()==skill&&p.gear.skillLevel()==0);
                return p;
            };
            const int raw1722=roster22::proficiency::rawIdOf(1722);
            assert(raw1722==0x60047);
            Coop c(makeSoul(1722));
            for(int n=0;n<5;++n)assert(c.player(0).pouch.collect(raw1722));
            std::array<Input,1> idle{};c.advance(idle);
            assert(c.player(0).gear.skillLevel()==4);
            std::array<Input,1> cast{};
            cast[0]=unpack(Skill,Skill);
            c.advance(cast);
            assert(c.player(0).mp==90&&c.player(0).spells.serial==1);
            assert(c.player(0).spells.active.size()==2);
            assert(c.player(0).spells.active[0].effect==1722&&
                   c.player(0).spells.active[1].effect==1722);
            assert(c.player(0).spells.active[0].lane==0&&c.player(0).spells.active[1].lane==1);
            // Existing P21 bytes reload into a fresh single-player Play and
            // the same helper cast path delivers the grown tier.
            auto saved=c.player(0).pouch.encode();
            auto replay=makeSoul(1722);
            p21::Pouch loaded;assert(loaded.decode(saved));
            replay.pouch=loaded;
            native19::syncSkillProficiency(replay);
            assert(replay.gear.skillLevel()==4);
            replay.tick(unpack(Skill,Skill));
            assert(replay.spells.serial==1&&replay.spells.active.size()==2);
            // Legacy empty pouch stays level0 and single-shot.
            auto legacy=makeSoul(1722);
            p21::Pouch empty;assert(empty.decode("P21/"));
            legacy.pouch=empty;
            native19::syncSkillProficiency(legacy);
            assert(legacy.gear.skillLevel()==0);
            legacy.tick(unpack(Skill,Skill));
            assert(legacy.spells.serial==1&&legacy.spells.active.size()==1);
            // Five more copies reach level8 / three shots.
            for(int n=0;n<4;++n)assert(c.player(0).pouch.collect(raw1722));
            c.player(0).spells.active.clear();c.player(0).mp=100;c.player(0).gear.cooldown=0;
            c.advance(idle);
            assert(c.player(0).gear.skillLevel()==8);
            c.advance(cast);
            assert(c.player(0).spells.active.size()==3);
        }
        // Original controller cancel response: 0/1/2 close damage when the
        // controller processes byte365; 3/4/5/6/8 ignore it and keep timing.
        for(const auto& k:cases){
            auto c=pairFor(k.a,k.b);
            castDual(c,k.id);
            const int readyAge=(k.id==0?80:k.id==1?85:k.id==2?115:k.id==7?50:k.id==8?55:120);
            waitAge(c,readyAge);
            bool hadDamage=c.player(0).spells.active.front().canHit();
            std::array<Input,2> idle{};
            c.world.hurt(c.world.foot.x+1,10);
            c.advance(idle);
            if(k.id==0||k.id==1||k.id==2){
                assert(hadDamage);
                assert(!c.player(0).spells.active.empty());
                assert(!c.player(0).spells.active.front().canHit());
            }
            int guard=0;
            while(!c.player(0).spells.active.empty()&&guard++<400)c.advance(idle);
            assert(c.player(0).spells.active.empty());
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
