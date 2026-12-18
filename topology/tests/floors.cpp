#include "../floors.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
namespace fs=std::filesystem;
using namespace topology19;
using Buffer=std::vector<std::uint8_t>;

static Buffer read(const fs::path& name){
    std::ifstream in(name, std::ios::binary);
    assert(in);
    return Buffer(std::istreambuf_iterator<char>(in),{});
}
static void trajectory(const Terrain& map, MovingFloors floors) {
    auto p=floors.items();
    assert(p.size()==12);
    assert(p[0].x==2232 && p[0].y==1326 && p[0].halfWidth==16 && p[0].action==0);
    assert(p[1].x==1184 && p[1].y==2200 && p[1].halfWidth==16 && p[1].action==0);
    assert(p[11].x==1136 && p[11].y==1112 && p[11].halfWidth==24 && p[11].action==3);
    Body riding{1184,2200,0,0,true};
    Body sideways{2864,1136,0,0,true};
    for (int i=1; i<=624; ++i) {
        floors.advance();
        if(i==96) assert(p[0].x==2088 && p[0].y==1326);
        if(i==97) assert(p[0].x==2088 && p[0].y==1324.5f);
        // TU2 rail integration retains single-precision drift at turnarounds.
        if(i==156) assert(p[1].y==2303.9873046875f);
        if(i==176) assert(p[0].x==2088 && p[0].y==1206);
        if(i==312) assert(p[1].y==2200.025390625f);
        if(i==352) assert(p[0].x==2232 && p[0].y==1326);
        assert(p[11].x==1136 && p[11].y==1112);
        floors.move(map,riding,0,0.235f,6,36);
        assert(riding.grounded && floors.supports(riding) && riding.y==p[1].y);
        floors.move(map,sideways,0,0.235f,6,36);
        assert(sideways.grounded && floors.supports(sideways) && std::abs(sideways.x-p[2].x)<.001f);
    }
    floors.advance();
    floors.move(map,riding,0,2.f,6,36,true);
    assert(!riding.grounded && riding.y>p[1].y && !floors.supports(riding));
    Body jumper{1184,2220,0,-32,false};
    floors.move(map,jumper,0,-32,6,36);
    assert(!jumper.ceiling && !jumper.grounded && jumper.y==2188);
    floors.advance();
    floors.move(map,jumper,0,40,6,36);
    assert(jumper.grounded && jumper.y==p[1].y);
    std::cout<<"PASS collision carry, landing, drop-through, fixed and multi-segment paths\n";
}

static void route(const Terrain& map, MovingFloors floors, Body hero) {
    int tick=0;
    map.move(hero,0,24,6,36);
    auto step=[&](int direction, bool jump=false) {
        if(jump) {hero.vy=-5.5f;hero.grounded=false;}
        floors.advance();
        floors.move(map,hero,1.65f*direction,hero.vy,6,36);
        if(!hero.grounded) hero.vy=std::min(6.5f,hero.vy+.235f);
        ++tick;
    };
    auto check=[&](int room,float level,bool rider=false) {
        assert(hero.grounded && hero.y==level);
        assert(map.room(int(hero.x),int(hero.y)-1)==room);
        assert(floors.supports(hero)==rider);
        std::cout<<tick<<" "<<hero.x<<" "<<hero.y<<" r"<<int(map.room(hero.x,hero.y-1))
                 <<" grounded="<<hero.grounded<<" rider="<<floors.supports(hero)<<"\n";
    };
    check(47,2352);
    for(int i=0;i<475;++i) step(1);
    check(41,2352);
    for(int i=0;i<149;++i) step(0,i==0||i==22);
    check(41,2200.05078125f,true);
    for(int i=0;i<58;++i) step(-1,i==0);
    check(41,2144);
    for(int i=0;i<70;++i) step(i>=32&&i<52,i==0||i==22);
    check(41,2048);
    for(int i=0;i<70;++i) step(i>=32&&i<53?-1:0,i==0||i==22);
    check(33,1952);
}
int main() {
    assert(std::getenv("STAGE"));
    auto dir=fs::path(std::getenv("STAGE"));
    Terrain map(read(dir/"stage00_00_hit.hit2"));
    for (auto file: {"stage00_00_set.dat","stage00_00_set_hard.dat"}) {
        auto data=read(dir/file);
        MovingFloors floors(stage18::Stage::decode(data));
        trajectory(map,floors);
        auto first=spawns(data).at(0);
        route(map,floors,{float(first.x),float(first.y)});
    }
}
