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
    // 823A0A20/823A0D68 guillotine (distinct from 8239FCD8 furiko) and
    // 8239FCD8/8239FF40 furiko across every normal/hard SET.
    int guillotineCount=0,furikoCount=0;
    const char* keys[]={"00","01","02","03","04","05","06","07","08","09","10","11"};
    for(auto key:keys)for(int hard=0;hard<2;++hard){
        std::string file=std::string("stage00_")+key+(hard?"_set_hard.dat":"_set.dat");
        std::ifstream probe(std::string(std::getenv("STAGE")?std::getenv("STAGE"):"../private/assets")+"/"+file);
        if(!probe)continue;
        auto st=stage18::Stage::decode(read(file));
        Mechanisms props(st);
        for(auto& a:props.list){
            if(a.kind==Kind::SwingBlade){
                ++guillotineCount;
                assert(a.amplitude>=0.f);
                assert(std::isfinite(a.speed));
                float amp=a.amplitude*stage20::GuillotineDrive::deg2rad;
                float p0=(a.phase>=-1.f&&a.phase<=1.f)?a.phase*stage20::GuillotineDrive::halfPi:0.f;
                float rate=(a.speed!=0.f&&amp>0.f)?stage20::GuillotineDrive::twoPi/a.speed:0.f;
                assert(std::abs(a.gRate-rate)<1e-5f);
                if(a.speed!=0.f){
                    auto p=Mechanisms::bladeEnd(a,0);
                    float swing=std::sin(p0)*amp;
                    float ex=std::fma(std::sin(swing),float(a.extent),a.x);
                    float ey=std::fma(std::sin(swing+stage20::GuillotineDrive::halfPi),float(a.extent),a.y);
                    assert(std::abs(p.first-ex)<1e-3f&&std::abs(p.second-ey)<1e-3f);
                    // Advanced endpoint is exactly the stored original angle.
                    int t=37;
                    auto q=Mechanisms::bladeEnd(a,t);
                    float ex2=std::fma(std::sin(a.gAngle),float(a.extent),a.x);
                    float ey2=std::fma(std::sin(a.gAngle+stage20::GuillotineDrive::halfPi),float(a.extent),a.y);
                    assert(std::abs(q.first-ex2)<1e-3f&&std::abs(q.second-ey2)<1e-3f);
                }
            }else if(a.kind==Kind::Pendulum){
                ++furikoCount;
                int len=a.extent;
                assert(len>0);
                if(unsigned(a.type)<5){
                    // SET word4==0 selects the TU2 table; explicit lengths also exist.
                    assert(len==stage20::BladeDrive::lengthTable[unsigned(a.type)]);
                }
                auto p=Mechanisms::bladeEnd(a,0);
                float phase=stage20::BladeDrive::phaseAt(a,0);
                float swing=std::sin(phase)*a.amplitude*stage20::BladeDrive::deg2rad;
                float ex=std::fma(std::sin(swing),float(a.extent),a.x);
                float ey=std::fma(std::sin(swing+stage20::BladeDrive::halfPi),float(a.extent),a.y);
                assert(std::abs(p.first-ex)<1e-3f&&std::abs(p.second-ey)<1e-3f);
            }
        }
    }
    assert(guillotineCount==43); // COVERAGE: 19 normal + 24 hard
    assert(furikoCount>0);
    // Guillotine strike window: |swing| crosses 5 degrees toward centre only
    // once per half-cycle; reverse signed period mirrors the sweep; period 0
    // stays static; edge phase fractions 0/+1/-1 are accepted, |fraction|>1
    // falls back to phase 0 like 823A0A20.
    {
        Object g{};g.kind=Kind::SwingBlade;g.extent=192;g.amplitude=40;g.speed=1;g.phase=1;
        stage20::GuillotineDrive::configure(g);
        int crossing=0,firstCross=-1;
        for(int t=1;t<=120;++t){
            stage20::GuillotineDrive::ensure(g,t);
            float oldAbs=std::abs(g.gPrev),newAbs=std::abs(g.gAngle);
            bool hit=oldAbs>=stage20::GuillotineDrive::strikeThreshold&&
                     newAbs<stage20::GuillotineDrive::strikeThreshold;
            crossing+=hit;if(hit&&firstCross<0)firstCross=t;
        }
        assert(crossing==4&&firstCross>0);
        Object rev=g;rev.speed=-1;rev.gTick=-1;
        stage20::GuillotineDrive::configure(rev);
        int crossingRev=0;
        for(int t=1;t<=120;++t){
            stage20::GuillotineDrive::endpoint(rev,t);
            float oldAbs=std::abs(rev.gPrev),newAbs=std::abs(rev.gAngle);
            crossingRev+=oldAbs>=stage20::GuillotineDrive::strikeThreshold&&
                         newAbs<stage20::GuillotineDrive::strikeThreshold;
        }
        assert(crossingRev==4);
        Object edge=g;edge.phase=0;edge.gTick=-1;stage20::GuillotineDrive::configure(edge);
        auto e0=Mechanisms::bladeEnd(edge,0),e1=Mechanisms::bladeEnd(edge,1);
        assert(std::abs(e0.second-(edge.y+edge.extent))<1e-2f);
        assert(std::abs(e1.first-e0.first)<16.f);
        Object bad=g;bad.phase=2;bad.gTick=-1;stage20::GuillotineDrive::configure(bad);
        auto b0=Mechanisms::bladeEnd(bad,0);
        assert(std::abs(b0.second-(bad.y+bad.extent))<1e-2f);
        Object zero=g;zero.speed=0;zero.gTick=-1;stage20::GuillotineDrive::configure(zero);
        auto z0=Mechanisms::bladeEnd(zero,0),z1=Mechanisms::bladeEnd(zero,90);
        assert(std::abs(z0.first-z1.first)<1e-4f&&std::abs(z0.second-z1.second)<1e-4f);
        // 823A1690 hit geometry is three axis-aligned boxes near the tip:
        // main 20x20 at R(0,len+36), side 10x10 at R(+-18,len+32).
        Object bx{};bx.kind=Kind::SwingBlade;bx.x=100;bx.y=200;bx.extent=24;
        bx.amplitude=0;bx.speed=1;bx.phase=0;
        stage20::GuillotineDrive::configure(bx);
        auto bs=stage20::GuillotineDrive::boxes(bx,0);
        assert(std::abs(bs[1].x1-90)<1e-3f&&std::abs(bs[1].x2-110)<1e-3f);
        assert(std::abs(bs[1].y1-250)<1e-3f&&std::abs(bs[1].y2-270)<1e-3f);
        assert(std::abs(bs[0].x1-77)<1e-3f&&std::abs(bs[0].x2-87)<1e-3f);
        assert(std::abs(bs[0].y1-251)<1e-3f&&std::abs(bs[0].y2-261)<1e-3f);
        assert(std::abs(bs[2].x1-113)<1e-3f&&std::abs(bs[2].x2-123)<1e-3f);
        bx.phase=1;bx.amplitude=40;bx.gTick=-1;
        stage20::GuillotineDrive::configure(bx);
        auto rot=stage20::GuillotineDrive::boxes(bx,0);
        float ca=std::cos(bx.gAngle),sa=std::sin(bx.gAngle);
        float cx=100+60*sa,cy=200+60*ca;
        assert(std::abs((rot[1].x1+rot[1].x2)*.5f-cx)<1e-3f);
        assert(std::abs((rot[1].y1+rot[1].y2)*.5f-cy)<1e-3f);
        // Production strike uses those three boxes instead of the old
        // pivot-to-endpoint line segment.
        bx.phase=0;bx.amplitude=0;bx.gTick=-1;stage20::GuillotineDrive::configure(bx);
        Mechanisms probe(stage18::Stage::decode(read("stage00_07_set.dat")));
        assert(!probe.strikes(bx,0,100,205,36,36)); // shaft only
        assert(probe.strikes(bx,0,100,256,36,36));
        bx.x=1648;bx.y=3040;
        Object f{};f.kind=Kind::Pendulum;f.x=594;f.y=2000;f.type=0;
        f.extent=96;f.amplitude=35;f.speed=2.5f;f.phase=0;
        // Real RC1 s4 first diff: tick 229 miss, tick 230 original furiko
        // square [569.84,593.84]x[2083.23,2107.23] overlaps player body.
        assert(!probe.strikes(f,229,563.85f,2093.85f,36,36));
        assert(probe.strikes(f,230,565.5f,2093.29f,36,36));
    }
    // footBreakFloor: bbrock OPD action0 is 4 intact frames + debris frame,
    // each 6 ticks; 82391D58 state 2 accumulates min(contactCount,4)*0.25
    // animation ticks per logic tick, breaks at 24 animation ticks, emits a
    // 6-tick debris frame and state 4 stays hidden until props are rebuilt.
    using C=stage20::CrumbleDrive;
    int start=100;
    assert(C::solid(-1,500));
    assert(!C::solid(start,start+0));
    assert(C::crackFrame(0)==0&&C::crackFrame(6*C::tickDuration)==1);
    assert(C::crackFrame(12*C::tickDuration)==2);
    assert(C::debrisFrame(start,start+0)==4&&C::debrisFrame(start,start+5)==4);
    assert(C::debrisFrame(start,start+6)==-1&&C::debrisFrame(start,start+399)==-1);
    assert(C::debrisDrop(start,start)==0);
    assert(C::debrisDrop(start,start+2)>C::debrisDrop(start,start));
    assert(C::debrisDrop(start,start+6)==0);
    for(const char* file:{"stage00_09_set.dat","stage00_09_set_hard.dat"}){
        auto st=stage18::Stage::decode(read(file));
        Terrain map(read("stage00_09_hit.hit2"));
        Mechanisms props(st);
        int idx=-1;for(int i=0;i<int(props.list.size());++i)
            if(props.list[i].kind==Kind::Crumble){idx=i;break;}
        assert(idx>=0);
        auto& floorObj=props.list[idx];
        Body b{floorObj.x,floorObj.y-10,0,0,false};
        int singleBreak=-1,firstContact=-1;
        for(int t=1;t<=300;++t){
            float oldY=b.y;b.vy+=.235f;b.y+=b.vy;
            props.resolve(map,b,b.x,oldY,t,false,true);
            if(firstContact<0&&props.list[idx].crumbleContacts>0)firstContact=t;
            if(props.list[idx].start>=0&&singleBreak<0)singleBreak=t;
        }
        assert(singleBreak>0&&firstContact>0);
        assert(singleBreak-firstContact>=95&&singleBreak-firstContact<=100); // 96 contact ticks at 0.25/tick
        assert(!C::solid(props.list[idx].start,200));
        // Two seats standing in the same tick deliver two 516 contacts; the
        // 82391D58 state 2 speed doubles and the floor breaks in about half.
        Mechanisms shared(st);
        Body s0{shared.list[idx].x,shared.list[idx].y-10,0,0,false};
        Body s1=s0;
        int doubleBreak=-1,doubleFirst=-1;
        for(int t=1;t<=200;++t){
            float oldY=s0.y;s0.vy+=.235f;s0.y+=s0.vy;
            shared.resolve(map,s0,s0.x,oldY,t,false,true);
            oldY=s1.y;s1.vy+=.235f;s1.y+=s1.vy;
            shared.resolve(map,s1,s1.x,oldY,t,false,false);
            if(doubleFirst<0&&shared.list[idx].crumbleContacts>0)doubleFirst=t;
            if(shared.list[idx].start>=0&&doubleBreak<0)doubleBreak=t;
        }
        assert(doubleBreak>0&&doubleFirst>0);
        int singleSpan=singleBreak-firstContact;
        int doubleSpan=doubleBreak-doubleFirst;
        assert(doubleSpan*2<=singleSpan+2&&doubleSpan*2>=singleSpan-2);
        Mechanisms reset(st);
        int resetIdx=-1;for(int i=0;i<int(reset.list.size());++i)
            if(reset.list[i].kind==Kind::Crumble&&reset.list[i].x==floorObj.x&&reset.list[i].y==floorObj.y){resetIdx=i;break;}
        assert(resetIdx>=0&&C::solid(reset.list[resetIdx].start,0)); // 复位 on scene rebuild
    }
    // 8239D2B8 ceiling trap timing on real stage00_04 normal/hard maps:
    // subtype 1 auto-arms after SET float4 delay, falls with g=800 px/s^2 to
    // the map floor, holds 1.5 s, retracts at 80 px/s, then waits 1.0 s.
    for(const char* file:{"stage00_04_set.dat","stage00_04_set_hard.dat"}){
        std::string key=std::string(file).substr(0,10);
        auto st=stage18::Stage::decode(read(file));
        Terrain map(read(key+"_hit.hit2"));
        int checked=0;
        Body far{0,0,0,0,false};
        for(size_t i=0;i<st.requests().size()*0+4096;++i){
            Mechanisms sim(st);
            if(i>=sim.list.size())break;
            auto& o=sim.list[i];
            if(o.kind!=Kind::CeilingBlade&&o.kind!=Kind::CeilingSpike)continue;
            assert(o.subtype==1&&o.ceilDelay>0.f);
            int delayTicks=0;float acc=0;
            while(acc<o.ceilDelay&&delayTicks<600){acc+=1.f/60;delayTicks++;}
            int fallTick=-1,holdTick=-1,retractTick=-1,postTick=-1,idleTick=-1;
            for(int t=1;t<=delayTicks+900;++t){
                sim.resolve(map,far,0,0,t,false,true);
                auto& c=sim.list[i];
                if(c.ceilState==stage20::CeilingDrive::Falling&&fallTick<0)fallTick=t;
                if(c.ceilState==stage20::CeilingDrive::Hold&&holdTick<0)holdTick=t;
                if(c.ceilState==stage20::CeilingDrive::Retract&&retractTick<0)retractTick=t;
                if(c.ceilState==stage20::CeilingDrive::Post&&postTick<0)postTick=t;
                if(postTick>0&&c.ceilState==stage20::CeilingDrive::Idle){idleTick=t;break;}
            }
            assert(fallTick>0);
            assert(std::abs(fallTick-delayTicks)<=2);
            assert(holdTick>fallTick&&retractTick>holdTick&&postTick>retractTick&&idleTick>postTick);
            auto& c=sim.list[i];
            assert(std::abs((retractTick-holdTick)*1.f/60.f-1.5f)<0.1f);
            float limit=c.ceilLimit;
            assert(limit>0.f);
            assert(std::abs((postTick-retractTick)*80.f/60.f-limit)<5.f);
            assert(std::abs((idleTick-postTick)*1.f/60.f-1.0f)<0.08f);
            checked++;
        }
        // +ceilingEgypt subtype 0 is armed only by switch on; turning the
        // switch off mid-cycle is ignored until retract completes.
        Mechanisms props(st);
        int egypt=-1;
        for(int i=0;i<int(props.list.size());++i)
            if(props.list[i].kind==Kind::FallingCeiling&&props.list[i].parent>=0){egypt=i;break;}
        assert(egypt>=0);
        auto& e=props.list[egypt];
        assert(e.subtype==0&&e.ceilDelay==0.f);
        int par=e.parent;
        bool sawFall=false;
        props.trigger(par,1);
        for(int t=1;t<=40;++t){
            props.resolve(map,far,0,0,t,false,true);
            if(e.ceilState==stage20::CeilingDrive::Falling)sawFall=true;
        }
        assert(e.ceilState!=stage20::CeilingDrive::Idle);
        props.trigger(par,80);
        for(int t=41;t<=120;++t){
            props.resolve(map,far,0,0,t,false,true);
            if(e.ceilState==stage20::CeilingDrive::Falling)sawFall=true;
        }
        assert(e.ceilState!=stage20::CeilingDrive::Idle); // off ignored mid-cycle
        for(int t=121;t<=800;++t){
            props.resolve(map,far,0,0,t,false,true);
            if(e.ceilState==stage20::CeilingDrive::Falling)sawFall=true;
            if(e.ceilState==stage20::CeilingDrive::Idle)break;
        }
        assert(sawFall&&e.ceilState==stage20::CeilingDrive::Idle);
        assert(!e.ceilLatch&&!e.ceilArmed);
        // Collision window: active falling slab hits a body at its current
        // position, idle at the ceiling anchor does not.
        auto [ex,ey]=Mechanisms::bladeEnd(e,2000);
        assert(std::abs(ex-e.x)<0.01f);
        assert(std::abs(ey-(e.y+32+props.list[egypt].ceilPos))<0.2f);
        // Loader +268 = SET y + anchor (32 Egypt / 40 Guillotine / 0 Pocky),
        // and 8239DF68/ECD8/F308 boxes around that base plus fall offset.
        for(auto& c:props.list){
            if(c.kind==Kind::CeilingBlade||c.kind==Kind::CeilingSpike||c.kind==Kind::FallingCeiling){
                float by=c.y+stage20::CeilingDrive::anchor(c)+c.ceilPos;
                auto box=stage20::CeilingDrive::box(c);
                float hw=c.kind==Kind::FallingCeiling?48.f:c.kind==Kind::CeilingBlade?9.f:8.f;
                float up=c.kind==Kind::CeilingSpike?64.f:24.f;
                float dn=c.kind==Kind::CeilingSpike?0.f:4.f;
                assert(std::abs(box.x1-(c.x-hw))<1e-3f&&std::abs(box.x2-(c.x+hw))<1e-3f);
                assert(std::abs(box.y1-(by-up))<1e-3f&&std::abs(box.y2-(by+dn))<1e-3f);
            }
        }
        // Real s6 trap @1648,3040 (anchor 40 => base 3080): retracted box
        // 3056..3084 does not hit a player at y=3004; falling to floor limit
        // 24 => 3080..3108 hits a player standing on the lower floor y=3104.
        {
            Object trap{};trap.kind=Kind::CeilingBlade;trap.x=1648;trap.y=3040;trap.ceilPos=0;
            assert(!props.strikes(trap,0,1656.03f,3004.46f,36,36));
            trap.ceilPos=24;
            assert(props.strikes(trap,1,1648,3104,36,36));
        }
        assert(checked>=6); // 6 ceilingGuillotine + 3 ceilingPocky per mode
        std::cout<<"ceiling "<<file<<" checked="<<checked<<" PASS\n";
    }
    // 823A87A0 + row-increment table 0x821D57B8: type 6 uses action 0 and
    // palette row 0 like wooden type 0 (hard-mode chests).
    for(int t=0;t<=6;++t){
        int expect=t==6?0:t;
        assert(Mechanisms::chestBank(t)==expect);
    }
    std::cout<<"trajectory guillotine="<<guillotineCount<<" furiko="<<furikoCount
             <<" crumble OPD frames/drop/reset chest-banks PASS\n";
}

// R6: original Rock spawner/projectile and +SearchLight linkage/occlusion.
static void rockAndSearchLight(){
    {
        auto st=stage18::Stage::decode(read("stage00_04_set.dat"));
        Terrain map(read("stage00_04_hit.hit2"));
        Mechanisms props(st);
        int spawners=0;
        for(auto& o:props.list)if(o.kind==Kind::Rock){
            ++spawners;
            assert(o.rockDir==-1||o.rockDir==1);
            assert(o.rockUnlimited);
            assert(std::abs(o.rockPeriod-(o.x==3224?8.f:5.f))<1e-4f);
        }
        assert(spawners==5);
        Body far{-500,0,0,0,true};
        for(int t=1;t<=300;++t)props.resolve(map,far,far.x,far.y,t,false,true);
        assert(props.rocks.size()==4); // the 8s spawner has not fired yet
        int minDir=0,maxDir=0;float minY=1e9f,maxY=-1e9f;
        for(auto& s:props.rocks){
            assert(s.active&&s.dir==-1||s.dir==1);
            assert(s.age==1||s.age<=2);
            if(s.active){
                assert(s.x>-64&&s.y>= -32);
                minDir+=s.dir; // mixed directions in stage04
                minY=std::min(minY,s.y);maxY=std::max(maxY,s.y);
                // 82509048 intro: no motion during the 0.2s spawn window.
                assert(std::abs(s.vx)<1e-6f);
            }
        }
        (void)minDir;(void)maxDir;(void)minY;(void)maxY;
        for(int t=301;t<=340;++t)props.resolve(map,far,far.x,far.y,t,false,true);
        bool moved=false;
        for(auto& s:props.rocks){
            assert(s.age>=41);
            if(std::abs(s.vx)>1.f){
                moved=true;
                assert((s.vx<0)==(s.dir<0));
                // hit box follows the original paobj opaque sprite bounds [-8,7]x[-25,0].
                assert(props.rockHits(s.x,s.y,36,36));
                assert(!props.rockHits(s.x+80,s.y,36,36));
                assert(!props.rockHits(s.x,s.y+80,36,36));
            }
        }
        assert(moved);
        // 300 tick period on an unlimited spawner repeats at tick 600.
        for(int t=341;t<=600;++t)props.resolve(map,far,far.x,far.y,t,false,true);
        assert(props.rocks.size()>=8);
        std::cout<<"rock stage00_04 normal spawners=5 period5/8 hitbox=sprite[-8,7]x[-25,0] PASS\n";
    }
    {
        auto st=stage18::Stage::decode(read("stage00_04_set_hard.dat"));
        Terrain map(read("stage00_04_hit.hit2"));
        Mechanisms props(st);
        for(auto& o:props.list)if(o.kind==Kind::Rock){
            assert(std::abs(o.rockPeriod-(o.x==3224?5.f:3.f))<1e-4f);
        }
        Body far{-500,0,0,0,true};
        for(int t=1;t<=185;++t)props.resolve(map,far,far.x,far.y,t,false,true);
        assert(props.rocks.size()==4);
        for(int t=186;t<=305;++t)props.resolve(map,far,far.x,far.y,t,false,true);
        assert(props.rocks.size()==5);
        std::cout<<"rock stage00_04 hard period3(x4)/5 spawn=4+5 PASS\n";
    }
    {
        auto st=stage18::Stage::decode(read("stage00_07_set.dat"));
        Terrain map(read("stage00_07_hit.hit2"));
        Mechanisms props(st);
        int lit=-1,off=-1;
        for(int i=0;i<int(props.list.size());++i){
            auto& o=props.list[i];
            if(o.kind!=Kind::Projector)continue;
            if(int(o.x)==2624)lit=i;
            if(int(o.x)==1344)off=i;
        }
        assert(lit>=0&&off>=0);
        assert(props.list[lit].start==0);   // word0=1 -> initial flag byte232=1
        assert(props.list[off].start<0);    // word0=-1 -> initially dark
        Body far{-500,0,0,0,true};
        props.resolve(map,far,far.x,far.y,1,false,true);
        // +SearchLight beam ends at the first solid ceiling above the fixture
        // (82377178 probe): stage07 room36 top solid ends at y=1807 -> 144px.
        for(int i:{lit,off}){
            auto& o=props.list[i];
            assert(o.beamLength>1.f&&o.beamLength<=1280.f);
            int yy=int(o.y)-1;while(yy>=0&&!map.wall(int(o.x),yy))--yy;
            float expect=std::clamp(float(int(o.y)-(yy+1)),1.f,1280.f);
            assert(std::abs(o.beamLength-expect)<1e-3f);
        }
        assert(std::abs(props.list[off].beamLength-144.f)<1e-3f);
        // footSwitch press -> +SearchLight active on the 6-tick plate delivery
        //; release turns it off on the 6-tick release delivery.
        Body on{1296,1952,0,0,true};
        int parent=props.list[off].parent;assert(parent>=0);
        assert(props.list[parent].kind==Kind::Plate);
        int activeTick=-1;
        for(int t=1;t<=20;++t){
            props.resolve(map,on,on.x,on.y,t,false,true);
            if(props.list[off].start>=0){activeTick=t;break;}
        }
        assert(activeTick==1+PlateDrive::delay);
        assert(props.list[off].pendingTick<0);
        Body away{800,1952,0,0,true};
        int offTick=-1;
        for(int t=21;t<=60;++t){
            props.resolve(map,away,away.x,away.y,t,false,true);
            if(props.list[off].start<0){offTick=t;break;}
        }
        assert(offTick>activeTick);
        std::cout<<"searchlight stage00_07 initial=dark/lit beam=144 toggle="<<activeTick<<".."<<offTick<<" PASS\n";
    }
}

int main(){
    linkedOff();
    leverChildren();
    plates();
    trajectories();
    rockAndSearchLight();
    std::puts("PASS P27 device rules: linked rails, valve children, momentary plates, shared ticks, trajectories");
}
