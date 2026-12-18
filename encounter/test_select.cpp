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
    int intRange(int lo,int hi){
        std::uint32_t draw=next();
        std::uint32_t v=((draw<<16)|(draw>>16))&0x7fffffffu;
        if(hi<=lo)return lo;
        return lo+int(v%std::uint32_t(hi-lo));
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
    const auto* desc=asyuDescForHandler(handler);
    return desc?actionTotalTicks(*desc):-1;
}
// Follow-up OPD segment bases and lengths from the original handler chain.
struct Seg {int anim,ticks;};
int asyu_segments(int handler,Seg out[16]){
    const auto* desc=asyuDescForHandler(handler);
    if(!desc)return 0;
    int n=0;
    out[n++]={desc->anim,desc->ticks};
    for(int i=0;i<desc->followCount&&n<16;++i)out[n++]={desc->follow[i].anim,desc->follow[i].ticks};
    return n;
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
        // Walk the real encounter through every follow-up segment: state must
        // remain Casting (vulnerable), deadline unchanged, and anim advance at
        // the exact original sequence total.
        Seg segs[16]; int segCount=asyu_segments(handler,segs);
        CHECK(segCount>=1);
        int walked=0;
        for(int s=0;s<segCount;++s){
            for(int k=0;k<segs[s].ticks;++k){
                CHECK(e.state==State::Casting);
                CHECK(e.anim==segs[s].anim);
                CHECK(e.deadline-e.time==expectedTicks-walked);
                e.tick(map,p.x,p.y);
                ++walked;
            }
        }
        CHECK(e.state==State::Recover);
        state=d.action;
        // Let the cast finish and return to Waiting.
        guard=0;
        while(e.state!=State::Waiting && guard++<4000)e.tick(map,p.x,p.y);
        CHECK(e.state==State::Waiting && guard<4000);
        ++decisions;
    }
    CHECK(decisions==3);
}

// Exercise every multi-segment asyu action descriptor through the production
// executor. The old R3 descriptor ended at the first OPD sequence, so each
// follow-up segment is a same-input counterexample against the previous code.
void checkAsyuChains(const Terrain& map){
    int checked=0;
    for(const auto& d:asyuActions){
        if(!d.followCount)continue;
        Encounter e(6,map,false);
        auto points=standing(map,e.room);
        CHECK(!points.empty());
        Point p=points[0];
        for(int i=0;i<4;++i)e.tick(map,p.x,p.y);
        e.startAction(map,d,d.action,p.x,p.y);
        int total=actionTotalTicks(d);
        if(e.castTicks!=total || e.deadline-e.time!=total){
            std::cerr<<"asyu chain hr="<<d.handler<<" total="<<total
                     <<" encounter ticks="<<e.castTicks<<"\n";
            CHECK(false);
        }
        int seg=0,segStart=0;
        for(int k=0;k<total;++k){
            int len=seg==0?d.ticks:d.follow[seg-1].ticks;
            while(k>=segStart+len){
                segStart+=len;++seg;
                len=seg==0?d.ticks:d.follow[seg-1].ticks;
            }
            CHECK(e.state==State::Casting);
            CHECK(e.anim==(seg==0?d.anim:d.follow[seg-1].anim));
            CHECK(e.deadline-e.time==total-k);
            e.tick(map,p.x,p.y);
        }
        CHECK(e.state==State::Recover);
        ++checked;
    }
    CHECK(checked==6);
    std::cout<<"PASS asyu follow chains actions=6\n";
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
// Same-input production differential for the last selector (sub_822A67D0
// model in LastSelection). The old Selector::Alternate path picked action id
// 1 (mode1) first; the original decision chooses an original state id 2..17
// from the persisted flags/counters and RNG stream, and the Encounter runs
// the matching ActionDesc.
void checkLast(const Terrain& map){
    Encounter e(2,map,false);
    auto points=standing(map,e.room);
    CHECK(!points.empty());
    bool have=false; Point p{};
    for(auto q:points){
        if(!e.inRoom(map,q.x,q.y))continue;
        if(!have || std::abs(q.x-e.x)+std::abs(q.y-e.y)>
                     std::abs(p.x-e.x)+std::abs(p.y-e.y)){p=q;have=true;}
    }
    CHECK(have);
    ExpectedRng rng{std::uint64_t(2)};
    LastSelection::State st;
    int model=0;
    int draws=0;
    while(model<=0 && draws<1000){
        LastSelection::Inputs in;
        in.bx=e.x;in.by=e.y;in.px=float(p.x);in.py=float(p.y);
        in.tx=float(p.x);in.ty=float(p.y);
        in.state=0;in.gate=true;in.enabled=true;
        model=LastSelection::step(st,in,rng);
        ++draws;
        CHECK(draws<1000);
    }
    e.tick(map,p.x,p.y);
    CHECK(e.engaged());
    int guard=0;
    while(e.state!=State::Casting && guard++<2000){
        CHECK(e.engaged());
        e.tick(map,p.x,p.y);
    }
    CHECK(e.state==State::Casting && guard<2000);
    CHECK(e.turn==model && e.turn>=2);
    const ActionDesc* desc=lastDescForState(model);
    CHECK(desc && desc->handler==e.handler && desc->anim==e.anim &&
          desc->trigger==e.castTrigger && desc->shot==e.castShot &&
          desc->burst==e.castBurst && actionTotalTicks(*desc)==e.castTicks);
    CHECK(e.deadline-e.time==actionTotalTicks(*desc));
    // The R2 rotation would have picked action id 1 (mode1) here.
    CHECK(e.turn!=1);
    std::cout<<"PASS last decision state="<<e.turn<<" anim="<<e.anim
             <<" ticks="<<e.castTicks<<" draws="<<draws
             <<" (old alternation action=1)\n";
}
// Same-input production differential for the death selector (sub_822BC260
// model in DeathSelection). The old Selector::Alternate path rotated action
// ids 1/2; the original state-1 queue selects original attack states 4..9
// with the persisted 1 s timer, queue shuffle and geometry gates.
void checkDeath(const Terrain& map){
    Encounter e(4,map,false);
    auto points=standing(map,e.room);
    CHECK(!points.empty());
    bool have=false; Point p{};
    for(auto q:points){
        if(!e.inRoom(map,q.x,q.y))continue;
        if(!have || std::abs(q.x-e.x)+std::abs(q.y-e.y)>
                     std::abs(p.x-e.x)+std::abs(p.y-e.y)){p=q;have=true;}
    }
    CHECK(have);
    ExpectedRng rng{std::uint64_t(4)};
    DeathSelection::State st;
    DeathSelection::Output out;
    int draws=0,tick=0;
    int guard=0;
    while(e.state!=State::Casting && guard++<2000){
        DeathSelection::Inputs in;
        in.bx=e.x;in.by=e.y;in.tx=float(p.x);in.ty=float(p.y);
        in.b64244=false;in.active=true;in.gate=true;
        in.targetMatch=map.room(int(p.x),int(p.y)-10)==e.room;
        in.fast=false;in.hp=float(e.hp);in.maxHp=float(e.maxHp);
        in.bbb88=float(p.y);
        out=DeathSelection::step(st,in,1.0f/60.0f,rng);
        ++tick;
        e.tick(map,p.x,p.y);
        CHECK(e.engaged());
        if(out.selected)break;
        CHECK(guard<2000);
    }
    CHECK(e.state==State::Casting && out.selected);
    CHECK(e.turn==out.state && e.turn>=4 && e.turn<=9);
    const ActionDesc* desc=deathDescForState(out.state);
    CHECK(desc && desc->handler==e.handler && desc->anim==e.anim &&
          desc->trigger==e.castTrigger && desc->shot==e.castShot &&
          desc->burst==e.castBurst && actionTotalTicks(*desc)==e.castTicks);
    CHECK(e.deadline-e.time==actionTotalTicks(*desc));
    CHECK(e.turn!=1);
    (void)tick;(void)draws;
    std::cout<<"PASS death decision state="<<e.turn<<" anim="<<e.anim
             <<" ticks="<<e.castTicks<<" draws="<<e.selectStream.ordinal
             <<" (old alternation action=1)\n";
}
// Same-input production differential for the brau selector (sub_8226AD30 /
// sub_82269360 gate-clear model). Old Selector::Alternate ran action id 1
// with raid clip 1 (61 ticks); the original phase1 roll selects pattern
// 0..2 and its matching descriptor/timing.
void checkBrau(const Terrain& map){
    Encounter e(3,map,false);
    auto points=standing(map,e.room);
    CHECK(!points.empty());
    Point p=*std::max_element(points.begin(),points.end(),
        [&](Point a,Point b){return std::abs(a.x-e.x)<std::abs(b.x-e.x);});
    ExpectedRng rng{std::uint64_t(3)};
    BrauSelection::State bs;
    BrauSelection::Inputs in;
    auto o0=BrauSelection::step(bs,in,rng);
    CHECK(!o0.selected && bs.phase==1);
    auto o1=BrauSelection::step(bs,in,rng);
    CHECK(o1.selected && bs.phase==2);
    CHECK(o1.pattern>=0 && o1.pattern<=2);
    int guard=0;
    while(e.state!=State::Casting && guard++<2000){
        CHECK(e.engaged() || guard<2);
        e.tick(map,p.x,p.y);
        if(e.engaged() && guard>=1)CHECK(e.state!=State::Defeated);
    }
    CHECK(e.state==State::Casting && guard<2000);
    CHECK(e.turn==o1.pattern);
    const ActionDesc* desc=brauDescForPattern(o1.pattern);
    CHECK(desc && desc->handler==e.handler && desc->anim==e.anim &&
          desc->trigger==e.castTrigger && desc->shot==e.castShot &&
          desc->burst==e.castBurst && actionTotalTicks(*desc)==e.castTicks);
    CHECK(e.deadline-e.time==actionTotalTicks(*desc));
    // Old alternation mode1 ran action id 1 with 61 ticks/trigger 20.
    CHECK(e.castTicks!=duration(3,1) || e.castTrigger!=event(3,1));
    std::cout<<"PASS brau decision pattern="<<e.turn<<" anim="<<e.anim
             <<" ticks="<<e.castTicks<<" draws="<<e.selectStream.ordinal
             <<" (old alternation action=1 ticks=61)\n";
}
int main(int argc,char**argv){
    if(argc!=2)return 2;
    try{
        int stages[5]={1,2,3,4,6};
        for(int stage:stages){
            std::string prefix=std::string(argv[1])+"/"+worlds[stage].key;
            Terrain map(load(prefix+"_hit.hit2"));
            CHECK(map.valid() && map.width()==worlds[stage].w && map.height()==worlds[stage].h);
            if(stage==1)checkPuppet(map);
            else if(stage==2)checkLast(map);
            else if(stage==3)checkBrau(map);
            else if(stage==4)checkDeath(map);
            else {checkAsyu(map);checkAsyuChains(map);}
        }
        // sub_822B5D48 constants: 20..110 accepted, initial best 120, slot index.
        using C=PuppetSelection::Candidate;
        C slots[4]={{true,100.f,150.f},{true,300.f,100.f},{true,130.f,100.f},{false,0,0}};
        CHECK(PuppetSelection::distanceBucket(100.f,100.f,slots,1)==0);
        CHECK(PuppetSelection::distanceBucket(100.f,100.f,slots,4)==2);
        CHECK(PuppetSelection::distanceBucket(500.f,100.f,slots,4)==-1);
        CHECK(PuppetSelection::distanceBucket(100.f,100.f,slots,0)==-1);
        std::cout<<"PASS selection executor bosses=4\n";
        return 0;
    }catch(const std::exception& err){
        std::cerr<<"FAIL "<<err.what()<<"\n";
        return 1;
    }
}
