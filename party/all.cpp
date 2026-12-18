#include "../lan/room.hpp"
#include "all.hpp"
#include <iostream>
#include <thread>
#include <chrono>
using namespace std::chrono_literals;
int main(int argc,char** argv)try{
    using namespace lan24;
    using namespace all26;
    std::string k=world22::worlds[3].key;
    auto set=ch1::asset((k+"_set.dat").c_str()),hit=ch1::asset((k+"_hit.hit2").c_str());
    if(argc==1){
        for(int g=0;g<3;++g)std::cout<<replay(g,set,hit)<<std::endl;
        return 0;
    }
    int i=std::stoi(argv[1]),g=std::stoi(argv[2]);
    Config cfg;cfg.host=i==0;cfg.ip=cfg.peerIp="127.0.0.1";cfg.code="187012";
    cfg.stage=3;cfg.players=6;cfg.port=std::stoi(argv[3]);require(cfg.gear.reset(hero(g,i)),"gear");
    Room room;require(room.start(cfg),"start");
    bool joined=false;int prev=-1;Audit a(g);
    auto until=std::chrono::steady_clock::now()+15s;
    while(std::chrono::steady_clock::now()<until){
        auto state=room.state();
        if(!joined&&room.connected()==i+1){joined=true;std::cout<<"ready "<<i<<std::endl;}
        if(state==State::Loading)require(room.load(set,hit),"load");
        if(state==State::Playing){
            auto& c=*room.game();int t=c.world.ticks;
            require(room.slot()==i,"slot");
            auto in=input(t);if(t==prev)in.pressed=0;prev=t;
            if(room.step(in)){
                a.step(c);
                if(c.world.ticks==ticks){
                    std::cout<<a.report()<<std::endl;
                    std::this_thread::sleep_for(200ms);return 0;
                }
                continue;
            }
        }
        if(state==State::Closed||state==State::Failed)throw std::runtime_error(room.reason());
        std::this_thread::sleep_for(80us);
    }
    return 2;
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
