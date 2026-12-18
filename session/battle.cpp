// Headless P23 shared arena fixture. Position and finishing-damage injection
// live only in this test executable. Production owns contacts and all claims.
#include "native.hpp"
#include "peer.hpp"
#include "../core/cooperative.hpp"
#include <iostream>

namespace {
using namespace p22::net;
using namespace native19;
void require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
constexpr Tick limit=1500;
struct Trial {
    Party party{};
    std::unique_ptr<Coop> game;
    topology19::Body prize{},waiting{},outside{};
    sync20::Digest proof;
    int dualTick=0,bonusHits=0,claimants=0;
    uint64_t awardsHash=0;
    Trial(int stage,bool hard,int seats){
        std::string key=world22::worlds[stage].key;
        auto set=ch1::asset((key+(hard?"_set_hard.dat":"_set.dat")).c_str());
        auto hit=ch1::asset((key+"_hit.hit2").c_str());
        game=std::make_unique<Coop>(Play(set,hit,hard,stage,0));
        auto& w=game->world;
        std::array<roster22::Loadout,maxPlayers> gear{};
        for(int slot=0;slot<seats;++slot){
            // The two attackers deliberately use identical swing IDs.
            if(slot)game->join(slot==1?0:(slot+stage)%12);
            gear[slot]=game->player(slot).gear;
        }
        party=startParty(1000+stage*2+hard,stage,hard,set,hit,std::span(gear).first(seats),Simulation::Shared);
        party.revision|=1u<<18;
        auto chest=std::find_if(w.props.list.begin(),w.props.list.end(),[](auto& o){
            return o.kind==stage20::Kind::Chest&&o.type==4;
        });
        require(chest!=w.props.list.end(),"missing gold");
        prize={chest->x,chest->y+32,0,0,true};
        require(w.props.findTarget(prize,false)!=chest-w.props.list.begin(),"premature gold");
        outside=w.foot;
        auto& boss=w.raid;
        if(stage){
            require(!boss.inRoom(w.map,outside.x,outside.y),"spawn is already in arena");
            waiting=prize;
            require(boss.inRoom(w.map,prize.x,prize.y),"reward outside arena");
            // Keep the non-leader in the same room, outside the melee box.
            for(int x=boss.arena.left+20;x<boss.arena.right-16;x+=16){
                if(!boss.inRoom(w.map,x,prize.y)||w.map.wall(x,int(prize.y)-16))continue;
                if(std::abs(x-boss.x)>std::abs(waiting.x-boss.x))waiting.x=x;
            }
        }else{
            waiting={w.boss.x-120,w.boss.y};
            require(w.map.room(int(waiting.x),int(waiting.y)-18)==w.map.room(int(w.boss.x),int(w.boss.y)-1),"tower fixture");
        }
        proof.add(sync20::crc(encodeParty(party)));
        digest();
    }
    void digest(){
        auto hash=game->digest();
        proof.add(uint32_t(hash>>32));proof.add(uint32_t(hash));
    }
    void step(const Frame& f){
        auto& w=game->world;
        auto& raid=w.raid;
        auto& a=game->player(0);auto& b=game->player(1);
        std::array<Input,maxPlayers> controls{};
        std::array<int,maxPlayers> before{};
        for(int i=0;i<party.count;++i){
            controls[i]=unpack(f.down[i],f.pressed[i]);proof.add(f.down[i]);
            before[i]=game->player(i).pouch.total();
        }
        // Only slot one enters on the first frame. Move both new swords
        // onto the same target during the live damage frames of a real swing.
        if(f.tick<10){a.foot=outside;b.foot=waiting;}
        if(f.tick>=10&&f.tick<=18&&!dualTick){
            float x=w.boss.x-40,y=w.boss.y-18;
            if(w.stageIndex){
                auto r=raid.target();
                if(r.w==0||r.h==0)r=raid.limb();
                // Approach from one side. A boss may turn and mirror its
                // hurtbox at the start of the attacking frame.
                x=raid.x-8;y=r.y+.5f*r.h+34;
                y=std::min(y,float(raid.arena.bottom));
                if(!raid.inRoom(w.map,x,y))y=raid.y;
            }
            a.foot=b.foot={x,y};a.dir=b.dir=1;
        }else if(f.tick>18||dualTick){
            // Leave one fighter in the room throughout phase transitions.
            a.foot=outside;b.foot=waiting;
        }
        if(w.defeated())b.foot=prize;
        int hp=w.bossHp();
        game->advance(std::span(controls).first(party.count));
        require(w.ticks==int(f.tick),"world tick");
        if(f.tick==1){
            require(w.stageIndex?raid.engaged():w.boss.active,"non-leader did not awaken boss");
            require(!w.completion.frame&&!w.cleared,"premature clear");
        }
        if(!dualTick&&f.tick>=10){
            if(hp-w.bossHp()==a.gear.damage()+b.gear.damage()){
                require(a.swing==1&&b.swing==1,"expected equal sword IDs");
                if(w.stageIndex)require(raid.melee.swings[0]==1&&raid.melee.swings[1]==1,"missing per-seat sword claims");
                dualTick=f.tick;
            }
            if(f.tick==19)require(dualTick,"two simultaneous sword claims not registered");
        }
        // Accelerate long fights, but leave every transformation, collapse
        // and death timer to the real world. Never set hp, dead or cleared.
        if(dualTick&&int(f.tick)>=dualTick+6&&!w.defeated()){
            if(w.stageIndex&&raid.vulnerable()){
                if(raid.damage({0,0,float(w.map.width()),float(w.map.height())},raid.maxHp,1,-1))++bonusHits;
            }else if(!w.stageIndex&&w.boss.active){
                if(w.boss.strike({0,0,float(w.map.width()),float(w.map.height())},-1,w.boss.maxHp).hit)++bonusHits;
            }
        }
        if(w.cleared){
            require(w.defeated()&&w.completion.owner==1&&w.completion.frame==int(f.tick)&&
                    w.completion.members==party.count&&w.completion.claimed==allSlots(party),"shared clear invariant");
            sync20::Digest receipt;
            auto& co=w.completion;
            require(co.index>=0&&w.bag.chests().at(co.index).type==4&&w.bag.chests().at(co.index).taken,"wrong chest");
            for(int i=0;i<party.count;++i){
                auto& bag=game->player(i).pouch;
                int id=co.awards[i];
                require(id>0&&bag.count(id)>0&&bag.total()==before[i]+1,"missing personal reward");
                auto saved=bag.encode();w.settleShare(i,bag,game->player(i).gear);
                require(saved==bag.encode(),"duplicate settlement");
                receipt.add(i);receipt.add(id);++claimants;
            }
            awardsHash=receipt.value;
        }
        digest();
    }
};
void battle(LocalPeer& peer,int role,int stage,bool hard,int count,bool mismatch){
    Trial sim(stage,hard,count);
    auto room=sim.party;
    if(mismatch&&role==1)room.revision^=1u<<18;
    auto copy=decodeParty(peer.exchange(0,encodeParty(room)));
    if(mismatch){
        require(copy&&*copy!=room,"wrong revision accepted");
        std::cout<<"mismatch_rejected=1 steps=0\n";return;
    }
    require(copy&&*copy==room,"session mismatch");
    Recording tape{room,{}};
    HashWindow history;history.append(0,sim.proof.value);
    Lockstep queue(room);
    auto mine=uint8_t(allSlots(room)&(role?0xaa:0x55)),theirs=uint8_t(allSlots(room)^mine);
    uint32_t seq=1;
    while(!sim.game->world.cleared&&queue.expected()<=limit){
        auto tick=queue.expected();
        Batch batch{tick,history.at(tick-1),mine,12};
        for(int j=0;j<12;++j){
            Tick t=tick+j;
            for(int i=0;i<count;++i)if(mine&(1u<<i)){
                if(i<2&&t==2)batch.rows[j][i]=Strike;
                if(i==1&&j==0&&sim.game->world.defeated())batch.rows[j][i]=Interact;
            }
        }
        auto own=batch.encode(room);
        require(insert(queue,history,mine,own)==Result::accepted&&!queue.ready(),"local slots");
        auto remote=peer.exchange(seq++,own);
        require(insert(queue,history,theirs,remote)==Result::accepted,"peer mismatch");
        for(int j=0;j<12&&!sim.game->world.cleared;++j){
            auto f=queue.take();
            sim.step(f);history.append(f.tick,sim.proof.value);tape.rows.push_back(f.down);
        }
    }
    require(sim.game->world.cleared&&sim.claimants==count&&sim.dualTick&&sim.bonusHits,"battle timeout");
    tape.terminal=sim.proof.value;
    Bytes summary;
    sync20::put32(summary,uint32_t(tape.rows.size()));
    put64(summary,tape.terminal);put64(summary,sim.awardsHash);
    require(peer.exchange(seq,summary,true)==summary,"settlement mismatch");
    auto raw=tape.encode();auto replay=Recording::decode(room,raw);
    auto ordinary=room;ordinary.revision^=1u<<18;
    require(!Recording::decode(ordinary,raw)&&bool(replay),"incompatible tape");
    Trial verify(stage,hard,count);
    Lockstep play(verify.party);
    for(auto row:replay->rows){
        for(int i=0;i<count;++i)play.submit(i,play.expected(),row[i]);
        verify.step(play.take());
    }
    require(verify.proof.value==replay->terminal&&sim.awardsHash==verify.awardsHash,"receipt replay divergence");
    std::cout<<"stage="<<stage<<" hard="<<hard<<" players="<<count<<" shared=1 steps="<<tape.rows.size()
             <<" trigger=1 simultaneous_tick="<<sim.dualTick<<" injected_finishes="<<sim.bonusHits
             <<" owner="<<sim.game->world.completion.owner<<" awards="<<sim.claimants
             <<" digest="<<std::hex<<sim.proof.value<<" receipt="<<sim.awardsHash<<std::dec
             <<" sent="<<peer.sent<<" opened="<<peer.opened<<" loss="<<peer.dropped
             <<" resends="<<peer.retried<<" rejected="<<peer.rejected<<" replay=ok\n";
}
}
int main(int argc,char** argv)try{
    require(argc==7,"role fd stage hard count mismatch");
    int role=std::stoi(argv[1]),fd=std::stoi(argv[2]),stage=std::stoi(argv[3]);
    int hard=std::stoi(argv[4]),count=std::stoi(argv[5]),mismatch=std::stoi(argv[6]);
    require(stage>=0&&size_t(stage)<std::size(world22::worlds)&&(hard==0||hard==1)&&
            count>=2&&count<=6&&mismatch>=0&&mismatch<=1,"parameters");
    LocalPeer peer(fd,role);
    battle(peer,role,stage,hard,count,mismatch);
}catch(const std::exception& e){
    std::cerr<<"battle failure "<<e.what()<<'\n';return 1;
}
