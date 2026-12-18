// Per-frame differential for the original asyu/puppet selection bodies flowing
// through the production Encounter. Written to fail on the R2 Encounter, where
// selection inputs were fixed, the RNG was re-seeded from time on every choice
// and the chosen action was compressed into mode 1/2.
#include "encounter.hpp"
#include "../base/stage.hpp"
#include <bit>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {
using namespace raid23;
using topology19::Terrain;
using Point=stage18::Point;
struct World {const char* key;int w,h,rooms;bool far;std::uint64_t digest;};
constexpr World worlds[]={
#include "../private/worlds.inc"
};
#define CHECK(condition) do {if(!(condition))throw std::runtime_error(\
    std::string("line ")+std::to_string(__LINE__)+" " #condition);}while(false)
std::vector<std::uint8_t> load(std::string file){
    std::ifstream src(file,std::ios::binary);
    if(!src)throw std::runtime_error("missing "+file);
    return {std::istreambuf_iterator<char>(src),{}};
}
std::vector<Point> standing(const Terrain& map,int room){
    auto bounds=map.bounds(room);
    CHECK(bounds.has_value());
    std::vector<Point> points;
    for(int x=bounds->left+8;x<bounds->right-7;x+=8){
        for(int y=bounds->top+32;y<=bounds->bottom;y+=8){
            auto f=map.floor(x,y-7,y);
            if(!f || map.room(x,*f-10)!=room)continue;
            bool clear=true;
            for(int dx:{-6,0,6})for(int dy:{1,10,21,32})
                clear&=!map.solid(x+dx,*f-dy);
            if(clear)points.push_back({x,*f});
        }
    }
    return points;
}
// Same splitmix-based deterministic stream the port will keep per encounter.
// range() follows sub_825C0958/sub_825C0858: one or more raw draws, draw>>7,
// reject above 1<<24, scale by 2^-24, fma into [lo,hi] and clamp at hi.
struct ExpectedRng {
    std::uint64_t key=0;
    std::uint32_t ordinal=0;
    std::uint32_t next(){ return std::uint32_t(reward23::splitmix64(key+ordinal++)); }
    float range(float a,float b){
        float u;
        for(;;){
            std::uint32_t v=next()>>7;
            if(v>0x1000000u)continue;
            u=float(v)*5.960464477539063e-08f;
            break;
        }
        float r=std::fma(u,b-a,a);
        return r>b?b:r;
    }
};
int handler_id(std::uint32_t queued){
    if(queued==AsyuSelection::handler0)return 0;
    if(queued==AsyuSelection::handler2)return 2;
    if(queued==AsyuSelection::handler3)return 3;
    if(queued==AsyuSelection::handler4)return 4;
    if(queued==AsyuSelection::handler5)return 5;
    if(queued==AsyuSelection::handler6)return 6;
    if(queued==AsyuSelection::handler7)return 7;
    if(queued==AsyuSelection::handler8)return 8;
    if(queued==AsyuSelection::handler9)return 9;
    return -1;
}
// Handler -> first OPD animation sequence and frame count from the original
// TU2 handlers (sub_82261F40) + p_asyu.opd sequence table.
int asyu_ticks(int handler){
    switch(handler){
    case 0:return 54;   // anim 6/7
    case 2:case 3:return 55; // anim 10/11
    case 4:return 78;   // anim 12/13
    case 5:return 35;   // anim 14/15
    case 6:return 56;   // anim 18/19
    case 7:return 38;   // anim 24/25
    case 8:return 41;   // anim 40/41
    case 9:return 27;   // anim 46/47
    default:return -1;
    }
}
void checkAsyu(const Terrain& map){
    Encounter e(6,map,false);
    auto points=standing(map,e.room);
    CHECK(!points.empty());
    // Pick a supported target in the boss room so found/sameRoom are true and
    // the horizontal distance is unambiguous.
    Point p=*std::max_element(points.begin(),points.end(),
        [&](Point a,Point b){return std::abs(a.x-e.x)<std::abs(b.x-e.x);});
    for(int i=0;i<8;++i)e.tick(map,p.x,p.y);
    CHECK(e.state==State::Waiting && e.engaged());
    // Model the same geometry with the original selection body and a persistent
    // stream. Each decision advances that stream; time never re-seeds it.
    ExpectedRng rng{std::uint64_t(6)};
    int state=0;
    int decisions=0;
    for(int n=0;n<3;++n){
        bool found=true;
        bool sameRoom=map.room(int(p.x),int(p.y)-10)==e.room;
        bool inFront=e.dir>0?p.x>e.x:p.x<e.x;
        bool targetFront=((float(e.dir)*(p.x-e.x))>0.f);
        auto d=AsyuSelection::select(state,found,sameRoom,e.x,p.x,inFront,targetFront,rng);
        int handler=handler_id(d.queued);
        CHECK(handler>=0);
        int expectedTicks=asyu_ticks(handler);
        // Advance the production encounter to its next choice.
        int guard=0;
        while(e.state!=State::Casting && guard++<2000){
            CHECK(e.engaged());
            e.tick(map,p.x,p.y);
        }
        CHECK(e.state==State::Casting && guard<2000);
        int observedTicks=e.deadline-e.time;
        if(e.turn!=d.action || observedTicks!=expectedTicks){
            std::cerr<<"asyu decision "<<n<<": original action="<<d.action
                     <<" handler="<<handler<<" ticks="<<expectedTicks
                     <<", encounter action="<<e.turn<<" ticks="<<observedTicks
                     <<" stateTime="<<e.time<<"\n";
            CHECK(false);
        }
        state=d.action;
        // Let the cast finish and return to Waiting.
        guard=0;
        while(e.state!=State::Waiting && guard++<4000)e.tick(map,p.x,p.y);
        CHECK(e.state==State::Waiting && guard<4000);
        ++decisions;
    }
    CHECK(decisions==3);
}

void checkPuppet(const Terrain& map){
    Encounter e(1,map,true);
    auto points=standing(map,e.room);
    CHECK(!points.empty());
    Point far{},near{};
    bool hasFar=false,hasNear=false;
    for(auto p:points){
        float dx=std::abs(float(p.x)-e.x);
        float d=std::hypot(float(p.x)-e.x,float(p.y)-e.y);
        if(!hasFar && dx>240 && std::abs(float(p.y)-e.y)<80){far=p;hasFar=true;}
        if(!hasNear && d>=40 && d<=90){near=p;hasNear=true;}
    }
    CHECK(hasFar && hasNear);
    // Hard difficulty makes the original timer always select event 7. Event 7
    // requires a valid target inside the 0..3 distance bucket (20..110 world
    // units in sub_822B5D48). A far target must therefore block the attack.
    for(int i=0;i<300;++i)e.tick(map,far.x,far.y);
    if(e.state!=State::Waiting || e.fired!=0){
        std::cerr<<"puppet hard far target: state="<<int(e.state)<<" fired="<<e.fired
                 <<" time="<<e.time<<" action="<<e.turn<<"\n";
        CHECK(false);
    }
    // Bringing the target into range releases the queued event 7.
    int guard=0;
    while(e.state!=State::Casting && guard++<2000){
        CHECK(e.engaged());
        e.tick(map,near.x,near.y);
    }
    CHECK(e.state==State::Casting && guard<2000);
    int observedTicks=e.deadline-e.time;
    if(e.turn!=7 || observedTicks!=63){
        std::cerr<<"puppet event7: action="<<e.turn<<" ticks="<<observedTicks
                 <<" expected action=7 ticks=63\n";
        CHECK(false);
    }
    int before=e.fired;
    guard=0;
    while(e.fired==before && guard++<100) e.tick(map,near.x,near.y);
    CHECK(e.fired>before);
}
}
int main(int argc,char**argv){
    if(argc!=2)return 2;
    try{
        int stages[2]={1,6};
        for(int stage:stages){
            std::string prefix=std::string(argv[1])+"/"+worlds[stage].key;
            Terrain map(load(prefix+"_hit.hit2"));
            CHECK(map.valid() && map.width()==worlds[stage].w && map.height()==worlds[stage].h);
            if(stage==1)checkPuppet(map);
            else checkAsyu(map);
        }
        // sub_822B5D48 constants: 20..110 accepted, initial best 120, slot index.
        using C=PuppetSelection::Candidate;
        C slots[4]={{true,100.f,150.f},{true,300.f,100.f},{true,130.f,100.f},{false,0,0}};
        CHECK(PuppetSelection::distanceBucket(100.f,100.f,slots,1)==0);
        CHECK(PuppetSelection::distanceBucket(100.f,100.f,slots,4)==2);
        CHECK(PuppetSelection::distanceBucket(500.f,100.f,slots,4)==-1);
        CHECK(PuppetSelection::distanceBucket(100.f,100.f,slots,0)==-1);
        std::cout<<"PASS selection executor bosses=2\n";
        return 0;
    }catch(const std::exception& err){
        std::cerr<<"FAIL "<<err.what()<<"\n";
        return 1;
    }
}
