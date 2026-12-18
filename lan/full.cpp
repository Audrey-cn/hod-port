// No fixture state injection. The player's only post-load operation is
// Room::step. Every input travels over the same TCP link as the Android app.
#include "room.hpp"
#include "../campaign/scene.hpp"
#include <chrono>
#include <thread>
#include <iostream>
namespace {
using namespace lan24;
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;
void require(bool valid,const std::string& error){if(!valid)throw std::runtime_error(error);}
int run(bool host,int port,int stage,bool hard,bool follow,const char* path){
    std::ifstream file(path);
    require(bool(file),"missing RLE");
    const auto tape=ch1::read(file);
    require(!tape.empty(),"empty RLE");
    Config c;
    c.host=host;c.ip="127.0.0.1";c.peerIp=c.ip;c.port=uint16_t(port);
    c.code="019643";c.stage=stage;c.hard=hard;
    bool guestDriver=std::getenv("LAN_GUEST_DRIVER")!=nullptr;
    bool driver=host!=guestDriver;
    bool assist=std::getenv("LAN_PARTNER_TAPS")!=nullptr;
    if(stage&&(driver||!std::getenv("LAN_CLASSIC_GUEST"))){
        auto g=journey::standard(stage);
        require(c.gear.restore(g.hero,g.weapon,g.armor,g.skill),"invalid equipment");
    }
    Room r;
    require(r.start(c),"start failed");
    auto until=Clock::now()+90s;
    int sampled=-1,kill=0,engaged=0;
    bool announced=false;
    while(Clock::now()<until){
        State state=r.state();
        if(state==State::Listening&&!announced){std::cout<<"listening"<<std::endl;announced=true;}
        if(state==State::Loading){
            require(r.stage()==stage&&r.hard()==hard,"wrong room");
            std::string key=world22::worlds[stage].key;
            auto set=ch1::asset((key+(hard?"_set_hard.dat":"_set.dat")).c_str());
            auto hit=ch1::asset((key+"_hit.hit2").c_str());
            require(r.load(set,hit),"failed loading room");
        }else if(state==State::Playing||state==State::Cleared||state==State::Defeated){
            auto& game=*r.game();const auto& w=game.world;
            const auto& a=game.player(0);const auto& b=game.player(1);
            int tick=w.ticks;
            if(!kill&&w.defeated())kill=tick;
            if(!engaged&&(stage?w.raid.engaged():w.fighting()))engaged=tick;
            if(state!=State::Playing||(!w.cleared&&tick>=int(tape.size())+2)){
                auto& receipt=w.completion;
                int guardians=0;
                if(stage==10)for(const auto& e:w.field.objects){
                    std::string_view id=world22::species[e.kind].name;
                    if(e.hp==0&&(id=="DLL_FuDokugan"||id=="DLL_FuKyokotsu"||id=="DLL_FuRyukibi"))++guardians;
                }
                int partnerSwings=guestDriver?a.swing:b.swing;
                bool ok=(!assist||partnerSwings>0)&&state==State::Cleared&&w.cleared&&w.defeated()&&receipt.frame==tick&&
                        receipt.members==2&&receipt.owner>=0&&receipt.owner<2&&receipt.index>=0&&
                        w.bag.chests().at(receipt.index).type==4&&w.bag.chests().at(receipt.index).taken&&
                        receipt.claimed==3&&receipt.awards[0]>0&&receipt.awards[1]>0&&
                        a.pouch.count(receipt.awards[0])>0&&b.pouch.count(receipt.awards[1])>0&&(stage!=10||guardians==3);
                std::cout<<"s"<<stage<<" hard="<<hard<<" follow="<<follow<<" partner_swings="<<partnerSwings<<" ticks="<<tick<<" rle="<<tape.size()
                    <<" engaged="<<engaged<<" kill="<<kill<<" cleared="<<ok<<" owner="<<receipt.owner
                    <<" awards="<<receipt.awards[0]<<","<<receipt.awards[1]<<" hp="<<a.hp<<","<<b.hp
                    <<" guardians="<<guardians<<" boss="<<w.bossHp()<<" pos="<<int(a.foot.x)<<","<<int(a.foot.y)
                    <<" digest="<<std::hex<<game.digest()<<std::dec<<std::endl;
                if(!ok)std::this_thread::sleep_for(100ms);
                return ok?0:3;
            }
            unsigned down=0,pressed=0;
            // The Room buffers edges while waiting. Pass each edge exactly once.
            int sample=tick;
            if((driver||follow)&&sample<int(tape.size())){
                down=tape[sample];if(sampled!=tick)pressed=down&~(sample?tape[sample-1]:0u);
            }else if(assist&&!driver){
                // Independent second controller. Remains near spawn while
                // alternating jump and sword attacks throughout the run.
                int phase=tick%360;
                if(phase==24||phase==142)down=native19::Strike;
                if(phase==82)down=native19::Jump;
                if(sampled!=tick)pressed=down;
            }
            sampled=tick;
            if(!r.step(native19::unpack(down,pressed)))std::this_thread::yield();
        }else if(state==State::Failed||state==State::Closed){
            throw std::runtime_error("transport: "+r.reason());
        }else std::this_thread::sleep_for(1ms);
    }
    throw std::runtime_error("RLE watchdog");
}
}
int main(int argc,char** argv)try{
    require(argc==7,"role port stage hard follow tape");
    return run(std::string_view(argv[1])=="host",std::atoi(argv[2]),std::atoi(argv[3]),std::atoi(argv[4]),std::atoi(argv[5]),argv[6]);
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
