// Six independent process clocks. No writes to Coop, no state injection.
#include "pace.hpp"
#include "../campaign/scene.hpp"
#include <chrono>
#include <thread>
#include <iostream>
using namespace lan24;
using namespace std::chrono_literals;
using Clock=std::chrono::steady_clock;
int main(int argc,char** argv)try{
    if(argc!=5)return 1;
    Config cfg;
    cfg.host=std::atoi(argv[1])==0;
    cfg.players=6;cfg.ip=cfg.peerIp="127.0.0.1";cfg.stage=3;
    cfg.code="476219";cfg.port=uint16_t(std::atoi(argv[2]));
    Room room;
    if(!room.start(cfg))throw std::runtime_error("start");
    auto next=Clock::now(),begin=next,limit=next+35s;
    bool ready=false;int announced=0,issued=0;Pace pace;
    constexpr int target=241;
    while(Clock::now()<limit){
        auto st=room.state();
        if(st==State::Failed||st==State::Closed)throw std::runtime_error(room.reason());
        if(cfg.host&&room.connected()>announced){
            announced=room.connected();std::cout<<"joined "<<announced<<std::endl;
        }
        if(st==State::Loading){
            std::string k=world22::worlds[3].key;
            if(!room.load(ch1::asset((k+"_set.dat").c_str()),ch1::asset((k+"_hit.hit2").c_str()),cfg.host))
                throw std::runtime_error("load");
            if(cfg.host){
                std::this_thread::sleep_for(std::chrono::milliseconds(std::atoi(argv[4])));
                if(room.state()!=State::Ready||room.game()->world.ticks||!room.presentable()||room.presentable())
                    throw std::runtime_error("early or repeated ready");
            }
        }
        if(st!=State::Playing){std::this_thread::sleep_for(1ms);continue;}
        if(!ready){next=begin=Clock::now();ready=true;}
        if(issued==70&&room.slot()==4)std::this_thread::sleep_for(std::chrono::milliseconds(std::atoi(argv[3])));
        unsigned a=issued%40==room.slot()*4?native19::Strike:0;
        pace.push(native19::unpack(a,a));++issued;
        for(int i=0;i<3&&pace.advance(room);++i){
            if(room.game()->world.ticks==target){
                auto elapsed=std::chrono::duration<double>(Clock::now()-begin).count();
                auto m=room.timing();
                std::cout<<"slot="<<room.slot()<<" tick="<<m.updates<<" seconds="<<elapsed
                         <<" speed="<<(target-1)/(60*elapsed)<<" gaps="<<m.starved<<" peak_debt="<<pace.peak
                         <<" sim_us="<<m.physicsUs<<" inflight="<<m.deepest
                         <<" digest="<<std::hex<<room.game()->digest()<<std::endl;
                std::this_thread::sleep_for(500ms);return 0;
            }
        }
        next+=16666667ns;std::this_thread::sleep_until(next);
    }
    return 2;
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 3;}
