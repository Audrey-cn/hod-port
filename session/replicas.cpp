// Headless integration. Keep independent Play worlds as a regression control
// for the optional one-world cooperative simulation.
#include "peer.hpp"
#include "native.hpp"
#include "../sync/state.hpp"
#include <iostream>
#ifdef HOD_SHARED
#include "../core/cooperative.hpp"
#endif

namespace {
using namespace p22::net;
using native19::Play;

constexpr Tick duration=240;
void verify(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Trial {
    Party party{};
#ifdef HOD_SHARED
    static constexpr Simulation mode=Simulation::Shared;
    std::unique_ptr<native19::Coop> game;
    auto& player(int i){return game->player(i);}
#else
    static constexpr Simulation mode=Simulation::Independent;
    std::vector<Play> worlds;
    Play& player(int i){return worlds[size_t(i)];}
#endif
    sync20::Digest chain;
    uint32_t changedMP=0,activations=0;
    int contested=0;
    Trial(uint16_t stage,bool hard,uint8_t count){
        const auto& scene=world22::worlds[stage];
        const std::string key=scene.key;
        auto set=ch1::asset((key+(hard?"_set_hard.dat":"_set.dat")).c_str());
        auto hit=ch1::asset((key+"_hit.hit2").c_str());
        std::array<roster22::Loadout,maxPlayers> loadouts{};
#ifndef HOD_SHARED
        worlds.reserve(count);
#endif
        for(uint8_t slot=0;slot<count;++slot){
            int hero=(slot+stage+(hard?6:0))%12;
#ifdef HOD_SHARED
            if(slot)game->join(hero);
            else game=std::make_unique<native19::Coop>(Play(set,hit,hard,stage,hero));
            const auto& terrain=game->world;
#else
            const auto& terrain=worlds.emplace_back(set,hit,hard,stage,hero);
#endif
            verify(player(slot).gear.hero==hero&&terrain.hard==hard,"loadout mismatch");
            verify(terrain.map.width()==scene.width&&terrain.map.height()==scene.height,"terrain mismatch");
            loadouts[slot]=player(slot).gear;
        }
        party=startParty(uint32_t(110+2*stage+hard),stage,hard,set,hit,std::span(loadouts).first(count),mode);
#ifdef HOD_SHARED
        if(stage==0&&!hard&&count==2){
            // Only this fixture moves the spawn. Bind it to a distinct rules
            // revision so a normal recording cannot play at the wrong origin.
            party.revision|=1u<<17;
            const auto& d=game->world.bag.items().at(0);
            contested=d.id;
            for(int i=0;i<2;++i)player(i).foot={float(d.x),float(d.y)};
        }
#endif
        chain.add(sync20::crc(encodeParty(party)));
        capture();
    }
    void capture(){
#ifdef HOD_SHARED
        auto sum=game->digest();
        chain.add(uint32_t(sum>>32));chain.add(uint32_t(sum));
#else
        for(auto& p:worlds)chain.capture(p);
#endif
    }
    void apply(const Frame& input){
        chain.add(input.tick);
        std::array<native19::Input,maxPlayers> controls{};
        std::array<int,maxPlayers> mp{},wait{};
        for(int i=0;i<party.count;++i){
            auto& p=player(i);
            mp[i]=p.mp;wait[i]=p.gear.cooldown;
            p.events=0;
            controls[i]=native19::unpack(input.down[i],input.pressed[i]);
            chain.add(input.down[i]);chain.add(input.pressed[i]);
        }
#ifdef HOD_SHARED
        game->advance(std::span(controls).first(party.count));
        verify(game->world.ticks==int(input.tick),"shared world stalled or advanced twice");
        verify(!game->world.paused&&!game->world.journal,"local menu in shared world");
        if(contested&&input.tick==1){
            const auto& bag=game->world.bag;
            verify(bag.mask()==(1u<<bag.chests().size())&&bag.items()[0].taken
                &&bag.inventory().at(contested)==1&&player(0).pouch.count(contested)==1
                &&player(1).pouch.count(contested)==0,"shared pickup duplicated or lost");
        }
#else
        for(int i=0;i<party.count;++i){
            player(i).tick(controls[i]);
            verify(player(i).ticks==int(input.tick),"replica stalled");
        }
#endif
        for(int i=0;i<party.count;++i){
            auto& p=player(i);
            if(mp[i]>p.mp)++changedMP;
            if((input.pressed[i]&skill)&&p.gear.cooldown>wait[i])++activations;
            verify(p.gear.hero==party.players[i].hero,"player slot mismatch");
        }
        capture();
    }
};
uint32_t intention(uint8_t slot,Tick t){
    Tick age=(t+17*slot)%120;
    uint32_t mask=age<30?128:age<45?64:0;
    if(age==12||age==35)mask|=1;
    if(age==55)mask|=2;
    if(age==82)mask|=16;
    if(age==90||age==91)mask|=skill;
    return mask;
}
void play(int role,LocalPeer& peer,uint16_t stage,bool hard,uint8_t count,bool mismatch){
    Trial trial(stage,hard,count);
    Party room=trial.party;
    if(mismatch&&role==1)room.players[0].skills[0]++;
    auto remote=decodeParty(peer.exchange(0,encodeParty(room)));
    if(mismatch){
        verify(remote&&*remote!=room,"party must be rejected");
        std::cout<<"mismatch_rejected=1 steps=0\n";return;
    }
    verify(remote&&*remote==room,"foreign stage/gear");
    Lockstep queue(room);
    HashWindow states;
    states.append(0,trial.chain.value);
    auto mine=uint8_t(allSlots(room)&(role?0xaa:0x55));
    auto theirs=uint8_t(allSlots(room)^mine);
    Recording tape{room,{}};
    uint32_t seq=1;
    while(queue.expected()<=duration){
        Tick start=queue.expected();
        Batch packet{start,states.at(start-1),mine,static_cast<uint8_t>(
            std::min<Tick>(sync20::maxBatch,duration-start+1))};
        for(Tick j=0;j<packet.count;++j)for(uint8_t i=0;i<count;++i)
            if(mine&(1u<<i))packet.rows[j][i]=intention(i,start+j);
        const Bytes local=packet.encode(room);
        verify(insert(queue,states,mine,local)==Result::accepted,"own input");
        verify(!queue.ready(),"advanced without peer");
        auto bytes=peer.exchange(seq++,local);
        verify(insert(queue,states,theirs,bytes)==Result::accepted,"peer state or input mismatch");
        for(int step=0;step<packet.count;++step){
            auto frame=queue.take();
            trial.apply(frame);states.append(frame.tick,trial.chain.value);
            tape.rows.push_back(frame.down);
        }
    }
    tape.terminal=trial.chain.value;
    Bytes check;
    sync20::put32(check,queue.expected()-1);put64(check,tape.terminal);
    verify(peer.exchange(seq,check,true)==check,"terminal state mismatch");
    auto encoded=tape.encode();
    auto otherMode=room;otherMode.revision^=1u<<16;
    verify(!Recording::decode(otherMode,encoded),"cross-mode replay accepted");
    auto replay=Recording::decode(room,encoded);
    verify(bool(replay),"invalid replay");
    Trial restored(stage,hard,count);
    Lockstep playback(restored.party);
    for(auto& row:replay->rows){
        Tick t=playback.expected();
        for(uint8_t i=0;i<count;++i)playback.submit(i,t,row[i]);
        restored.apply(playback.take());
    }
    verify(restored.chain.value==replay->terminal,"local replay divergence");
    verify(trial.activations&&trial.activations==trial.changedMP,"skill consumption mismatch");
    verify(peer.dropped&&peer.retried&&peer.rejected,"faults not exercised");
    std::cout<<"stage="<<stage<<" hard="<<hard<<" players="<<unsigned(count)
             <<" shared="<<((room.revision>>16)&1)<<" contested="<<bool(trial.contested)<<" steps="<<duration<<" digest="<<std::hex<<trial.chain.value<<std::dec
             <<" mp_spent_events="<<trial.changedMP<<" activations="<<trial.activations
             <<" sent="<<peer.sent<<" opened="<<peer.opened<<" loss="<<peer.dropped
             <<" resends="<<peer.retried<<" rejected="<<peer.rejected<<" replay=ok\n";
}
}
int main(int argc,char** argv)try{
    verify(argc==7,"role fd stage hard count mismatch");
    int role=std::stoi(argv[1]),fd=std::stoi(argv[2]),stage=std::stoi(argv[3]);
    int hard=std::stoi(argv[4]),count=std::stoi(argv[5]),mismatch=std::stoi(argv[6]);
    verify(stage>=0&&size_t(stage)<std::size(world22::worlds)&&(hard==0||hard==1)&&
           count>=2&&count<=6&&mismatch>=0&&mismatch<=1,"parameters");
    LocalPeer peer(fd,role);
    play(role,peer,uint16_t(stage),hard,uint8_t(count),mismatch);
}catch(const std::exception& e){
    std::cerr<<"replica failure "<<e.what()<<'\n';return 1;
}
