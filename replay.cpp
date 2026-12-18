// Same Play and imported actor tables as the APK, no renderer/device input.
// Each step hashes simulation values, never ABI padding, object pointers or clocks.
#include "app/runtime.hpp"
#include <bit>
#include <cassert>
#include <cstdio>
#include <cinttypes>
using namespace native19;
static std::vector<uint8_t> load() {
    unsigned char b[4];
    if(fread(b,1,4,stdin)!=4)throw std::runtime_error("short header");
    size_t size=0;
    for(auto v:b)size=size*256+v;
    if(size>4*1024*1024)throw std::runtime_error("oversize");
    std::vector<uint8_t> bytes(size);
    if(fread(bytes.data(),1,size,stdin)!=size)throw std::runtime_error("short input");
    return bytes;
}
struct Digest {
    uint64_t h=0xcbf29ce484222325ULL;
    void add(int v){h=(h^uint32_t(v))*0x100000001b3ULL;}
    void f(float v){add(std::bit_cast<int32_t>(v));}
    void body(const topology19::Body& b){
        f(b.x);f(b.y);f(b.vx);f(b.vy);add(b.grounded);add(b.wall);add(b.ceiling);
    }
    void write(Play& w){
        add(w.ticks);body(w.foot);add(w.dir);add(w.anim);add(w.age);add(w.hp);add(w.mp);add(w.score);
        add(w.attack);add(w.stance);add(w.jumps);add(w.stagger);add(w.immune);
        add(w.dash);add(w.land);add(w.drop);add(w.swing);add(w.crouch);add(w.paused);
        if(w.slide)add(0x534c0000u|unsigned(w.slide));
        add(w.events);w.events=0;add(w.zoom);f(w.cameraX);f(w.cameraY);
        for(auto& m:w.mobs){body(m.foot);add(m.hp);add(m.dir);add(m.action);add(m.age);add(m.gone);}
        for(auto& m:w.others.active){
            add(m.stageIndex);add(m.member);add(m.generation);add(m.hp);add(m.action);
            add(m.age);add(m.dir);add(m.visible);f(m.x);f(m.y);
        }
        for(auto& c:w.lights)add(c.broken);
        for(auto& p:w.floors.items()){f(p.x);f(p.y);f(p.dx);f(p.dy);}
        for(auto& s:w.sparks){add(s.type);add(s.age);f(s.x);f(s.y);}
        for(auto& c:w.hearts){body(c.foot);add(c.age);}
        printf("%d %016" PRIx64 "\n",w.ticks,h);
    }
};
int main(){
    auto data=load(),hit=load();Play p(data,hit);Digest d;
    auto step=[&](int x,bool jump=false){
        p.tick({x,0,0,jump?unsigned(Jump):0u});
        d.write(p);
    };
    auto check=[&](int room,int y,bool rider=false){
        auto& b=p.foot;
        assert(b.grounded && b.y==y && p.map.room(int(b.x),int(b.y)-1)==room);
        assert(p.floors.supports(b)==rider && p.hp>0);
        printf("room=%d at=%d x=%.3f y=%d rider=%d hp=%d\n",room,p.ticks,b.x,y,int(rider),p.hp);
    };
    check(47,2352);
    for(int i=0;i<475;++i)step(1,i==109||i==166||i==225);
    check(41,2352);
    for(int i=0;i<149;++i)step(0,i==0||i==22);
    check(41,2200,true);
    for(int i=0;i<58;++i)step(-1,i==0);
    check(41,2144);
    for(int i=0;i<70;++i)step(i>=28&&i<48,i==0||i==22);
    check(41,2048);
    for(int i=0;i<70;++i)step(i>=32&&i<53?-1:0,i==0||i==22);
    check(33,1952);assert(p.hp==303);
    for(int i=0;i<115;++i)step(-1,i==9);
    check(38,1968);assert(p.ticks==937);
}
