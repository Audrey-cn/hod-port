#include "boss.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace boss20;
using Phase = Boss::Phase;
constexpr int levels[] = {364,816,1200,1584,1776};

auto read(const std::string& root,const char* filename) {
    std::ifstream in(root+"/"+filename,std::ios::binary);
    if(!in)throw std::runtime_error(filename);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in),{});
}
Rect body(float x,float y) {return {x-6,y-36,12,36};}
Rect weapon(float x,float y) {return {x+1,y-40,48,8};}

int main(int argc,char** argv) {
    std::string root=argc>1?argv[1]:"../private/assets";
    auto stage=stage18::Stage::decode(read(root,"stage00_00_set.dat"));
    topology19::Terrain map(read(root,"stage00_00_hit.hit2"));
    Boss seed(stage,map);
    assert(!seed.active && !seed.defeated() && seed.phase()==Phase::Sleeping);
    assert(seed.hp==1200 && seed.maxHp==1200 && seed.x==3356 && seed.y==364);
    assert(seed.sprites().size()==12 && !seed.floorIntact(365));
    for(auto y:levels)assert(seed.floorIntact(y));
    for(int i=0;i<500;++i){
        auto r=seed.tick(map,body(3000,364),weapon(3331,364),i,10);
        assert(!r.hit && !r.hurt && !r.died && !seed.active);
    }
    // A real sword rectangle intersects the foot without contacting the player.
    auto b=seed;
    for(int i=0;i<12;++i) {
        auto r=b.tick(map,body(3331,364),weapon(3331,364),100,10);
        assert(r.hit==(i==0) && !r.hurt && !r.died && b.hp==1190);
    }
    assert(b.tick(map,body(3331,364),weapon(3331,364),101,10).hit && b.hp==1180);
    assert(!b.tick(map,body(3331,364),weapon(3331,364),102,0).hit);
    assert(!b.tick(map,body(3331,364),weapon(3331,364),102,-10).hit);
    assert(!b.tick(map,body(3331,364),{},102,10).hit && b.hp==1180);

    // Let the first bite and volley play all the way through. Compare the
    // same incoming projectile with standing still and a jump.
    b=seed;
    int fire=-1,contact=-1;
    for(int i=0;i<590;++i) {
        auto r=b.tick(map,body(3196,364),{},0,0);
        if(b.phase()==Phase::Fire && fire==-1)fire=i;
        if(r.hurt && contact==-1)contact=i;
        assert(!r.died && !r.hit && b.hp==1200 && b.floorIntact(364));
    }
    assert(fire>0 && contact>fire);
    b=seed;
    float feet=364,vy=0;
    for(int i=0;i<=contact+4;++i) {
        if(i==contact-18)vy=-5.5f;
        feet=std::min(364.f,feet+vy);
        vy+=.235f;
        auto r=b.tick(map,body(3196,feet),{},0,0);
        assert(!r.hurt && !r.hit && !r.died);
    }

    // Swept-volume fixture to isolate the damage/death state machine from
    // route planning. Each swing lasts 29 ticks and can land at most once.
    b=seed;
    int broken=0,hits=0,deaths=0,lastHit=-1;
    bool falling=false;
    for(int tick=0;tick<10000 && !b.defeated();++tick){
        const int swing=tick/29,frame=tick%29;
        Rect blade=frame>=8 && frame<=20?Rect{3088,b.y-150,448,160}:Rect{};
        float oldY=b.y;
        auto r=b.tick(map,body(3196,b.y),blade,swing,10);
        assert(b.y>=oldY && b.y<=oldY+7 && b.floorIntact(1776));
        assert(b.sprites().size()<=24);
        for(const auto& v:b.sprites()){
            assert(v.action>=0 && v.action<73 && v.age>=0 && std::abs(v.dir)==1);
            assert(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.angle));
        }
        if(r.hit){
            assert(swing!=lastHit && std::isfinite(r.x) && std::isfinite(r.y));
            lastHit=swing;
            ++hits;
        }
        assert(b.hp==1200-10*hits);
        if(b.phase()==Phase::Falling && !falling){
            assert(broken<4 && b.hp==960-240*broken);
            assert(!b.floorIntact(levels[broken]) && b.floorIntact(levels[broken+1]));
            ++broken;
        }
        falling=b.phase()==Phase::Falling;
        if(r.died){
            assert(b.hp==0 && !r.hurt && b.phase()==Phase::Dying);
            ++deaths;
        }
    }
    assert(b.defeated() && !b.active && b.sprites().empty());
    assert(b.y==1776 && broken==4 && hits==120 && deaths==1);
    for(int i=0;i<120;++i){
        auto r=b.tick(map,body(3331,1776),weapon(3331,1776),10000+i,10);
        assert(!r.hurt && !r.hit && !r.died);
    }
    std::printf("Fafni: %d sword hits, %d collapses, %d death event, first shot avoided at tick %d\n",
                hits,broken,deaths,contact);
}
