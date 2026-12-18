#include "../../app/runtime.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace native19;
static auto read(const std::filesystem::path& p) {
    std::ifstream in(p,std::ios::binary);
    assert(in);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in),{});
}
int main(){
    assert(std::getenv("STAGE"));
    std::filesystem::path dir=std::getenv("STAGE");
    Play play(read(dir/"stage00_00_set.dat"),read(dir/"stage00_00_hit.hit2"));
    auto& hero=play.foot;
    auto step=[&](int direction, bool jump=false) {
        play.tick({direction,0,0,jump?unsigned(Jump):0u});
    };
    auto check=[&](int room,int level,bool rider=false) {
        assert(hero.grounded && hero.y==level);
        assert(play.map.room(int(hero.x),int(hero.y)-1)==room);
        assert(play.floors.supports(hero)==rider);
        assert(play.hp>0);
        std::cout<<play.ticks<<" "<<hero.x<<" "<<hero.y<<" r"<<int(play.map.room(hero.x,hero.y-1))
                 <<" grounded="<<hero.grounded<<" rider="<<play.floors.supports(hero)<<" hp="<<play.hp<<"\n";
    };
    check(47,2352);
    for(int i=0;i<475;++i) step(1,i==109||i==166||i==225);
    check(41,2352);
    for(int i=0;i<149;++i) step(0,i==0||i==22);
    check(41,2200,true);
    for(int i=0;i<58;++i) step(-1,i==0);
    check(41,2144);
    for(int i=0;i<70;++i) step(i>=28&&i<48,i==0||i==22);
    check(41,2048);
    for(int i=0;i<70;++i) step(i>=32&&i<53?-1:0,i==0||i==22);
    check(33,1952);
    assert(play.hp==303);
    for(int i=0;i<115;++i) step(-1,i==9);
    check(38,1968);
}
