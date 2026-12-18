// P27 device-rule differentials on the real normal/hard SET and HIT2 files.
// Covers bidirectional switch signals to linked rails and stateful children,
// momentary footSwitch release, and multiple actors sharing a logic tick.
#include "mechanisms.hpp"
#include "../topology/floors.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
using namespace stage20;
using namespace topology19;
using Buffer=std::vector<uint8_t>;
static Buffer read(const std::string& name){
    const char* root=std::getenv("STAGE");
    std::ifstream f(std::string(root?root:"../private/assets")+"/"+name,std::ios::binary);
    if(!f)throw std::runtime_error(name);
    return {std::istreambuf_iterator<char>(f),{}};
}
static int leverAt(const Mechanisms& m,int x,int y){
    for(int i=0;i<int(m.list.size());++i)
        if(m.list[i].kind==Kind::Lever&&int(m.list[i].x)==x&&int(m.list[i].y)==y)return i;
    assert(false);return -1;
}
static std::vector<int> childrenOf(const Mechanisms& m,int parent){
    std::vector<int> out;
    for(int i=0;i<int(m.list.size());++i)if(m.list[i].parent==parent)out.push_back(i);
    return out;
}
static std::vector<int> linkedRails(const stage18::Stage& st,int x,int y){
    std::vector<int> out;int index=0;stage18::Point control{-1,-1};
    for(auto& r:st.requests()){
        auto* seed=std::get_if<stage18::Placed>(&r.body);if(!seed)continue;
        if(!seed->depth)control=(r.raw_name=="switch"&&r.enabled(false))?seed->origin:stage18::Point{-1,-1};
        const bool linked=r.raw_name=="+moveFloor";
        if((!linked&&r.raw_name!="moveFloor"&&r.raw_name!="moveFloor2")||!r.enabled(false)||(linked&&control.x<0))continue;
        if(linked&&control.x==x&&control.y==y)out.push_back(index);
        ++index;
    }
    return out;
}
static void linkedOff(){
    struct Case{const char* file;int x,y;};
    const Case cases[]={
        {"stage00_04_set.dat",2568,2223},{"stage00_04_set_hard.dat",2568,2223},
        {"stage00_05_set.dat",3188,1200},{"stage00_05_set_hard.dat",3188,1200},
        {"stage00_09_set.dat",5344,1807},{"stage00_09_set_hard.dat",5344,1807},
    };
    constexpr int delay=SwitchDrive::delay(false);
    for(auto c:cases){
        auto st=stage18::Stage::decode(read(c.file));
        Mechanisms props(st);MovingFloors floors(st);
        auto linked=linkedRails(st,c.x,c.y);assert(!linked.empty());
        const int lever=leverAt(props,c.x,c.y);
        // A double interaction in one tick is rejected by the switch lockout.
        props.trigger(lever,1);
        std::vector<Platform> first(floors.items().begin(),floors.items().end());
        props.trigger(lever,1);
        floors.advance(props,1);
        for(int j:linked){
            assert(floors.items()[j].x==first[j].x&&floors.items()[j].y==first[j].y);
        }
        bool moved=false;
        for(int t=2;t<=120;++t){
            floors.advance(props,t);
            if(t==80)for(int j:linked){
                if(floors.items()[j].x!=first[j].x||floors.items()[j].y!=first[j].y)moved=true;
            }
        }
        assert(moved);
        // Turn the switch off after its 0.3 s throw+lockout. The rail keeps
        // its motion until the 0.2 s broadcast completes, then freezes.
        const int offTick=200;
        props.trigger(lever,offTick);
        assert(props.list[lever].start<0);
        std::vector<Platform> atOff;
        for(int t=201;t<=offTick+delay+40;++t){
            floors.advance(props,t);
            if(t==offTick+delay){atOff.clear();for(auto& p:floors.items())atOff.push_back(p);}
            if(t>offTick+delay)for(int j:linked)
                assert(floors.items()[j].x==atOff[j].x&&floors.items()[j].y==atOff[j].y);
        }
        std::cout<<"link "<<c.file<<" @ "<<c.x<<","<<c.y<<" off-delay="<<delay<<" PASS\n";
    }
}
static void leverChildren(){
    struct Case{const char* file;int x,y;bool initial;};
    const Case cases[]={
        {"stage00_05_set.dat",1433,1919,false},{"stage00_05_set_hard.dat",1433,1919,false},
        {"stage00_05_set.dat",1903,622,true},{"stage00_05_set_hard.dat",1903,622,true},
    };
    constexpr int delay=SwitchDrive::delay(false);
    for(auto c:cases){
        auto st=stage18::Stage::decode(read(c.file));
        Terrain map(read(std::string(std::string(c.file).substr(0,10))+"_hit.hit2"));
        Mechanisms props(st);
        const int lever=leverAt(props,c.x,c.y);
        assert(props.list[lever].initial==c.initial);
        auto kids=childrenOf(props,lever);assert(!kids.empty());
        for(int k:kids)assert(props.list[k].kind==Kind::Painting);
        Body far{0,0,0,0,true};
        auto step=[&](int t){
            float x=far.x,y=far.y;props.resolve(map,far,x,y,t,false,true);
        };
        props.trigger(lever,1);
        // New level is !initial; child state changes at switch full travel.
        const bool firstLevel=!c.initial;
        assert((props.list[lever].initial!=(props.list[lever].start>=0))==firstLevel);
        for(int t=1;t<1+delay;++t){step(t);}
        step(1+delay);
        for(int k:kids)assert((props.list[k].start>=0)==firstLevel);
        // Second interaction is allowed after 0.2s + 0.1s lockout.
        props.trigger(lever,30);
        assert((props.list[lever].initial!=(props.list[lever].start>=0))==c.initial);
        for(int t=31;t<30+delay;++t){step(t);for(int k:kids)
            assert((props.list[k].start>=0)==firstLevel);}
        step(30+delay);
        for(int k:kids)assert((props.list[k].start>=0)==c.initial);
        std::cout<<"lever "<<c.file<<" @"<<c.x<<","<<c.y<<" initial="<<c.initial<<" PASS\n";
    }
}
static void plates(){
    const char* files[]={"stage00_00_set.dat","stage00_00_set_hard.dat"};
    for(auto file:files){
        auto st=stage18::Stage::decode(read(file));
        Terrain map(read("stage00_00_hit.hit2"));
        Mechanisms props(st);
        int plate=-1;
        for(int i=0;i<int(props.list.size());++i)
            if(props.list[i].kind==Kind::Plate&&int(props.list[i].x)==3040&&int(props.list[i].y)==1919)plate=i;
        assert(plate>=0);
        auto kids=childrenOf(props,plate);assert(!kids.empty());
        int gate=-1;for(int k:kids)if(props.list[k].kind==Kind::Gate)gate=k;
        assert(gate>=0);
        auto y=map.floor(3040,1919-16,1919+16);assert(y);
        Body a{3040,float(*y),0,0,true}, awayA{2000,float(*y),0,0,true};
        auto step=[&](int t,Body& body,bool advance){
            float x=body.x,y0=body.y;props.resolve(map,body,x,y0,t,false,advance);
        };
        // Hold for 12 ticks, then leave. Original state machine: press at 1,
        // broadcast on at 7, release starts at 13, broadcast off at 19.
        for(int t=1;t<=12;++t)step(t,a,true);
        auto& g=props.list[gate];
        assert(props.list[plate].start>=0);
        step(13,awayA,true);step(14,awayA,true);
        step(18,awayA,true);
        assert(props.list[plate].start>=0);
        step(19,awayA,true);
        assert(props.list[plate].start<0);
        assert(!g.drive.requested);
        for(int t=20;t<=70;++t)step(t,awayA,true);
        assert(!g.drive.requested);
        // Same-tick shared pressure: seat 0 off and seat 1 on must not
        // release a plate. Then seat 1 leaves and the off sequence completes.
        Mechanisms shared(st);gate=-1;for(int k:childrenOf(shared,plate))if(shared.list[k].kind==Kind::Gate)gate=k;
        Body s0{3040,float(*y),0,0,true},s1{3040,float(*y),0,0,true},away{2000,float(*y),0,0,true};
        auto run=[&](int t,Body& first,Body& second){
            float x=first.x,y0=first.y;shared.resolve(map,first,x,y0,t,false,true);
            x=second.x;y0=second.y;shared.resolve(map,second,x,y0,t,false,false);
        };
        for(int t=1;t<=12;++t)run(t,s0,s1);
        // At tick 13 seat 0 steps away while seat 1 remains standing.
        for(int t=13;t<=22;++t)run(t,away,s1);
        // Top of tick 23 consumed tick 22's contact; seat 1 leaves now.
        assert(shared.list[plate].start>=0);
        assert(shared.list[gate].drive.requested);
        for(int t=23;t<=40;++t)run(t,away,away);
        assert(shared.list[plate].start<0);
        assert(!shared.list[gate].drive.requested);
        // A plate in the release mirror/latch byte does not fire twice.
        int presses=0;
        for(int t=41;t<=60;++t){
            unsigned before=shared.list[plate].plate.flag;
            run(t,away,away);
            presses+=shared.list[plate].plate.flag&&!before;
        }
        assert(presses==0);
        std::cout<<"plate "<<file<<" press/release exact and shared-tick PASS\n";
    }
}
static void trajectories(){
    // 8239FCD8/8239FF40/823A03A8 guillotine math shared by all chapters.
    auto st=stage18::Stage::decode(read("stage00_09_set.dat"));
    Mechanisms props(st);
    int blades=0;
    for(auto&a:props.list)if(a.kind==Kind::SwingBlade){
        ++blades;
        assert(a.speed!=0);
        auto p0=Mechanisms::bladeEnd(a,0);
        float phase=stage20::BladeDrive::wrap(a.phase);
        float swing=std::sin(phase)*a.amplitude*stage20::BladeDrive::deg2rad;
        float ex=std::fma(std::sin(swing),float(a.extent),a.x);
        float ey=std::fma(std::sin(swing+stage20::BladeDrive::halfPi),float(a.extent),a.y);
        assert(std::abs(p0.first-ex)<1e-3f&&std::abs(p0.second-ey)<1e-3f);
        if(std::abs(a.speed)==1.f){
            auto p1=Mechanisms::bladeEnd(a,60);
            assert(std::abs(p1.first-p0.first)<0.05f&&std::abs(p1.second-p0.second)<0.05f);
        }
    }
    assert(blades==7); // normal stage00_09 guillotine records
    // Mirrored pair: opposite signed period, same initial phase start from the
    // same angle and rotate in opposite directions.
    Object md{};md.kind=Kind::SwingBlade;md.extent=192;md.amplitude=10;md.speed=1;md.phase=3;
    Object mneg=md;mneg.speed=-1;
    auto a0=Mechanisms::bladeEnd(md,0),b0=Mechanisms::bladeEnd(mneg,0);
    assert(std::abs(a0.first-b0.first)<1e-4f&&std::abs(a0.second-b0.second)<1e-4f);
    auto a1=Mechanisms::bladeEnd(md,17),b1=Mechanisms::bladeEnd(mneg,17);
    float p1=stage20::BladeDrive::phaseAt(md,17),pn=stage20::BladeDrive::phaseAt(mneg,17);
    assert((p1-3.f)*(pn-3.f)<0.f);
    assert(std::abs(a1.first-b1.first)>0.5f);
    // footBreakFloor: bbrock OPD action0 is 4 intact frames + debris frame,
    // each 6 ticks; support vanishes at 24, returns at 180.
    using C=stage20::CrumbleDrive;
    int start=100;
    assert(C::solid(-1,500));
    for(int age=0;age<24;++age)assert(C::solid(start,start+age));
    for(int age=24;age<180;++age)assert(!C::solid(start,start+age));
    assert(C::solid(start,start+180));
    assert(C::frame(start,start+0)==0&&C::frame(start,start+6)==1);
    assert(C::frame(start,start+12)==2&&C::frame(start,start+18)==3);
    assert(C::frame(start,start+24)==4&&C::frame(start,start+29)==4);
    assert(C::frame(start,start+30)==-1&&C::frame(start,start+179)==-1);
    assert(C::frame(start,start+180)==0);
    assert(C::debrisDrop(start,start+24)==0);
    assert(C::debrisDrop(start,start+26)>C::debrisDrop(start,start+24));
    assert(C::debrisDrop(start,start+30)==0);
    std::cout<<"trajectory guillotine="<<blades<<" fixtures, crumble OPD frames/drop PASS\n";
}
int main(){
    linkedOff();
    leverChildren();
    plates();
    trajectories();
    std::puts("PASS P27 device rules: linked rails, valve children, momentary plates, shared ticks, trajectories");
}
