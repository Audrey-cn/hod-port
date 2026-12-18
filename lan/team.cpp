// Each instance owns one Room, one controller and one independent Coop.
// This probe never writes to the live scene. Failure cases change inputs,
// the selected local data, or transport liveness, not health or positions.
#include "room.hpp"
#include "../campaign/scene.hpp"
#include <chrono>
#include <iostream>
#include <thread>
#include <sstream>
using namespace lan24;
using namespace std::chrono_literals;
using Clock=std::chrono::steady_clock;
namespace {
void require(bool ok,const std::string& text){if(!ok)throw std::runtime_error(text);}
int run(int id,int count,int port,int chapter,bool hard,std::string mode,int driver,const char* path){
    std::ifstream f(path);auto tape=ch1::read(f);require(!tape.empty(),"missing input");
    ch1::Tape support;
    if(mode=="dual"){
        std::ifstream stream("tapes/s3.pair.rle");
        support=ch1::read(stream);
        require(count==6&&driver==1&&!support.empty(),"pair");
    }
    Config cfg;cfg.host=!id;cfg.players=id?2:count;cfg.code="208159";
    cfg.ip=cfg.peerIp="127.0.0.1";cfg.port=uint16_t(port);
    cfg.stage=id?(chapter+2)%11:chapter;cfg.hard=id?!hard:hard;
    if(id==driver&&chapter){
        auto g=journey::standard(chapter);
        require(cfg.gear.restore(g.hero,g.weapon,g.armor,g.skill),"unknown driver loadout");
    }else if(mode=="roles"){
        require(cfg.gear.reset((id+1)%12),"hero");
    }
    Room r;
    require(r.start(cfg),"start");
    auto end=Clock::now()+120s;
    int joined=-1,prev=-1,engage=0,kill=0,dual=0;
    bool ready=false,closing=false;
    sync20::Digest timeline;
    while(Clock::now()<end){
        auto state=r.state();
        if(state==State::Failed||state==State::Closed){
            int tick=r.game()?r.game()->world.ticks:0;
            std::cout<<"aborted mode="<<mode<<" seat="<<id<<" tick="<<tick<<" reason="<<r.reason()<<std::endl;
            if(mode=="content"&&!tick)return 0;
            if(mode=="drop"&&tick>=20&&tick<=30)return 0;
            if(mode=="stall"&&tick>=20&&tick<=30)return 0;
            throw std::runtime_error("network failure");
        }
        int n=r.connected();
        if(n!=joined&&n>0&&(state!=State::Connecting)){
            require(r.capacity()==count,"capacity");
            joined=n;
            std::cout<<"lobby "<<n<<"/"<<count<<" slot="<<r.slot()<<std::endl;
        }
        if(state==State::Loading){
            require(r.slot()==id&&joined==count&&r.stage()==chapter&&r.hard()==hard,"sealed room");
            std::string key=world22::worlds[chapter].key;
            auto set=ch1::asset((key+(hard?"_set_hard.dat":"_set.dat")).c_str());
            auto hit=ch1::asset((key+"_hit.hit2").c_str());
            if(mode=="content"&&id==count-1)set.push_back(0);
            require(r.load(set,hit),"load");
            require(r.game()->size()==size_t(count)&&r.game()->world.seats==count&&
                    r.game()->player(id).gear.digest()==cfg.gear.digest(),"roster");
            ready=true;
        }else if(state==State::Playing||state==State::Cleared||state==State::Defeated){
            // state() and connected() each take the worker lock. The peer
            // can time out between those two reads. Consume the terminal state
            // on the next iteration, including its tick and reason checks.
            bool sealed=ready&&r.connected()==count&&r.capacity()==count&&r.slot()==id;
            if(!sealed){
                auto now=r.state();
                if(now==State::Failed||now==State::Closed)continue;
                throw std::runtime_error("seat");
            }
            auto& team=*r.game();
            const auto& p=team.world;
            int tick=p.ticks;
            if(mode=="dual"&&!dual&&team.links[4].active){
                require(team.links[4].partner==5&&team.links[5].partner==4&&team.links[4].action==team.links[5].action,"bad pair");
                require(team.player(4).mp<60&&team.player(5).mp<60,"no MP paid");
                dual=tick;
            }
            if(tick&&!engage&&(chapter?p.raid.engaged():p.fighting()))engage=tick;
            if(!kill&&p.defeated())kill=tick;
            if(!closing&&id==count-1&&tick==24){
                closing=true;
                if(mode=="drop"){
                    r.stop();
                    require(!r.game()&&!r.connected()&&!r.capacity(),"disconnect");
                    std::cout<<"aborted mode=drop seat="<<id<<" tick=24 reason=local-exit"<<std::endl;
                    return 0;
                }
                if(mode=="stall")std::this_thread::sleep_for(6250ms);
                continue;
            }
            if(state!=State::Playing||(!p.cleared&&tick>=int(tape.size())+2)){
                const auto& c=p.completion;
                bool ok=state==State::Cleared&&p.cleared&&p.defeated()&&engage&&kill>engage&&c.owner==driver&&
                        c.index>=0&&c.frame==tick&&p.bag.chests().at(c.index).type==4&&
                        p.bag.chests().at(c.index).taken&&c.members==count&&c.claimed==(1u<<count)-1;
                std::ostringstream out;
                out<<"s"<<chapter<<" hard="<<hard<<" mode="<<mode<<" seats="<<count<<" engaged="<<engage
                   <<" killed="<<kill<<" gold="<<c.frame<<" tick="<<tick<<" owner="<<c.owner<<" mask="<<c.claimed;
                for(int i=0;i<count;++i){
                    const auto& a=team.player(i);
                    ok&=c.awards[i]>0&&a.pouch.count(c.awards[i])>0;
                    if(mode=="assist"||mode=="roles")ok&=a.swing>0;
                    out<<" p"<<i<<"="<<a.gear.hero<<"/hp"<<a.hp<<"/swing"<<a.swing<<"/cast"<<a.spells.serial<<"/item"<<c.awards[i];
                }
                if(mode=="dual"){ok&=dual>0;out<<" dual45="<<dual;}
                const auto& lead=team.player(driver);
                out<<" pos="<<int(lead.foot.x)<<","<<int(lead.foot.y)<<" boss="<<p.bossHp()
                   <<" complete="<<ok<<" timeline="<<std::hex<<timeline.value<<" digest="<<team.digest();
                std::cout<<out.str()<<std::endl;
                if(!ok)std::this_thread::sleep_for(150ms);
                return ok?0:3;
            }
            unsigned mask=0,edge=0;
            if(id==driver&&tick<int(tape.size())){
                mask=tape[tick];edge=mask&~(tick?tape[tick-1]:0u);
            }else if(mode=="dual"&&id>=4&&tick<int(support.size())){
                mask=support[tick];edge=mask&~(tick?support[tick-1]:0u);
            }else if(id!=driver&&(mode=="assist"||mode=="roles")){
                // Unique input schedule per seat, with no relocation.
                int phase=(tick+360-id*9)%360;
                if(phase==8||phase==150)mask=native19::Strike;
                if(phase==71)mask=native19::Jump;
                edge=mask;
            }
            if(prev==tick)edge=0;
            prev=tick;
            if(r.step(native19::unpack(mask,edge))){
                if(p.ticks%60==0){auto h=team.digest();timeline.add(h>>32);timeline.add(h);}
            }else std::this_thread::sleep_for(35us);
        }else std::this_thread::sleep_for(1ms);
    }
    throw std::runtime_error("watchdog");
}
}
int main(int argc,char** argv)try{
    require(argc==9,"seat players port stage hard mode driver tape");
    return run(std::stoi(argv[1]),std::stoi(argv[2]),std::stoi(argv[3]),std::stoi(argv[4]),
               bool(std::stoi(argv[5])),argv[6],std::stoi(argv[7]),argv[8]);
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
