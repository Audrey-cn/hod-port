#include "ambient.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <utility>
#include <cmath>
#include <limits>

using ambient19::Enemies;
using ambient19::Actor;
using Data=std::vector<std::uint8_t>;
static Data load(const std::string& p) {
    std::ifstream in(p,std::ios::binary);
    assert(in.good());
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
static Actor& at(Enemies& e,const std::string& name,int x,int y) {
    for (auto& a:e.active) if (a.name==name && a.spawnX==x && a.spawnY==y) return a;
    throw std::logic_error("unmatched stage entry "+name);
}
static Actor& alone(Enemies& e,const char* name,int x,int y) {
    auto& a=at(e,name,x,y);
    for (auto& other:e.active) if (&other!=&a) other.visible=false;
    return a;
}

static void combat(const stage18::Stage& stage,const topology19::Terrain& map) {
    // Exercise both orientations and the original frame boundaries at real
    // spawn points. The actor remains alive for the full cooldown cycle.
    struct Trial { const char* name; int x,y,tx,ty,action,release,impact,w; };
    constexpr Trial trials[]={
        {"axe_am",540,1944,636,1968,6,19,45,12},
        {"axe_am",1304,2170,1208,2192,6,19,45,12},
        {"ya_skl",690,1944,786,1968,6,36,74,10},
        {"amala",2032,1864,1936,1978,7,50,73,16},
        {"honeb",3712,1567,3616,1568,5,56,83,34},
        {"fm68",1440,1904,1344,1904,4,110,141,13}
    };
    for (const auto& t:trials) {
        Enemies e(stage,map);
        auto& a=alone(e,t.name,t.x,t.y);
        for (int tick=0;tick<=t.impact;++tick) {
            e.tick(map,t.tx,t.ty);
            assert(e.fired==(tick==t.release));
            if (tick<t.release) assert(e.shots.empty());
            else {
                assert(e.shots.size()==1);
                const auto& q=e.shots[0];
                assert(q.name==t.name && q.action==t.action && q.hitbox.w==t.w);
                assert(q.visible && q.vx*a.dir>0 && q.power==a.power && q.power==10);
                assert(&a==&e.active.at(q.owner));
                assert(map.room(int(q.x),int(q.y))==q.room && !map.solid(int(q.x),int(q.y)));
                if (a.name=="ya_skl") assert(tick==t.release ? q.vy<0 : q.gravity>0);
                if (a.name=="amala") assert(q.vy>0 && q.vx<0);
            }
            assert(!e.contact(0,0,1,1).hit);
            assert(!e.contact(t.tx,t.ty-15,0,10).hit);
            if (a.name=="axe_am")assert(!e.contact(t.tx-6,t.ty-22,12,22).hit);
            const auto h=e.contact(t.tx-6,t.ty-36,12,36);
            assert(h.hit==(tick==t.impact));
            if (h.hit) {
                assert(h.power==a.power && h.from==e.shots[0].x && !e.shots[0].visible);
                assert(!e.contact(t.tx-6,t.ty-36,12,36).hit);
            }
        }
        e.tick(map,t.tx,t.ty);
        assert(e.shots.empty());
        if (a.name=="axe_am") {
            for (int i=t.impact+2;i<=143;i++) {
                e.tick(map,t.tx,t.ty);
                if (i==121) assert(e.fired && e.shots[0].action==7);
                assert(e.contact(t.tx-6,t.ty-22,12,22).hit==(i==143));
            }
        }
    }
    for (bool bull:{false,true}) {
        Enemies e(stage,map);
        auto& a=bull?alone(e,"minoHD",2420,1944):alone(e,"axe_am",540,1944);
        int count=0;
        for(int tick=0;tick<164;++tick) {
            int x=bull?2372:560;
            e.tick(map,x,1968);
            auto h=e.contact(x-6,1932,12,36);
            if (h.hit) {
                ++count;
                assert(h.power==a.power && a.weapon.w>0 && h.from==a.x);
                assert(!e.contact(x-6,1932,12,36).hit);
                a.hp=0;
            }
        }
        assert(count==1 && !a.visible && !a.weapon.w);
    }
    Enemies e(stage,map);
    auto& tower=alone(e,"axe_am",540,1944);
    for(int i=0;i<20;i++) e.tick(map,636,1968);
    assert(e.fired && e.shots.size()==1);
    // A fired axe survives its owner but cannot cross the floor, even if a
    // single step is longer than a tile. A changed room ends the flight too.
    tower.hp=0;
    e.tick(map,636,1968);
    assert(!tower.visible && e.shots.size()==1);
    auto q=e.shots[0];
    assert(map.solid(540,1968));
    e.shots[0].x=540;
    e.shots[0].vy=78;
    e.tick(map,636,1968);
    assert(e.shots.empty());
    ++q.room;
    e.shots.push_back(q);
    e.tick(map,636,1968);
    assert(e.shots.empty());
    // An archer cannot fire from the wrong side of an intervening platform.
    Enemies covered(stage,map);
    alone(covered,"amala",1296,2170);
    for(int i=0;i<180;++i) {
        covered.tick(map,1200,2284);
        assert(!covered.fired && covered.shots.empty());
    }
    std::cout<<"PASS OPD attacks, both axe lanes, crouch, bones, arrows, fireballs, melee, owner death, walls and rooms.\n";
}

int main(int argc,char** argv) {
    assert(argc==2);
    const std::string root=argv[1];
    auto stage=stage18::Stage::decode(load(root+"/stage00_00_set.dat"));
    topology19::Terrain map(load(root+"/stage00_00_hit.hit2"));
    assert(map.valid() && map.width()==4320 && map.height()==2432);
    assert(Enemies(stage,{}).active.empty());
    combat(stage,map);
    Enemies enemies(stage,map),control(stage,map);
    assert(enemies.active.size()==101);
    std::map<std::string,int> count;
    std::set<std::pair<std::uint32_t,std::uint32_t>> identities;
    for (auto& a:enemies.active) {
        ++count[a.name];
        assert(identities.emplace(a.stageIndex,a.member).second);
        assert(a.visible && a.generation==1 && a.hp==a.maxHp && a.hp>0);
        const auto& request=stage.requests().at(a.stageIndex);
        assert(a.name==request.raw_name);
        if (auto* e=std::get_if<stage18::Entry>(&request.body)) {
            assert(a.spawnX==e->arg4 && a.spawnY==e->arg5);
            assert(a.dir==(e->arg6?1:-1) && a.param==e->arg7);
        } else {
            const auto& r=std::get<stage18::Region>(request.body);
            assert(a.name=="sf_bor" && a.member<r.arg6);
            assert(a.x>r.first.x && a.x<r.second.x && a.y>r.first.y && a.y<r.second.y);
        }
    }
    assert(count.size()==12 && count.at("sf_bor")==8 && count.at("axe_am")==22);
    assert(count.at("ya_skl")==11 && count.at("armc02")==9 && count.at("minoHD")==7);
    auto& bat=at(enemies,"armc02",1256,2224);
    auto& axe=at(enemies,"axe_am",540,1944);
    auto& skeleton=at(enemies,"ya_skl",690,1944);
    auto& boss=at(enemies,"fafni",3356,350);
    assert(axe.y==1968 && skeleton.y==1968 && axe.hp==15 && skeleton.hp==12);
    assert(axe.hitbox.w==15 && axe.hitbox.h==37 && axe.hitbox.x==-8 && axe.hitbox.y==-43);
    assert(boss.hp==1200 && boss.hitbox.w==0);
    assert(bat.action==0 && bat.hp==1 && bat.hitbox.w==3 && bat.hitbox.h==12);
    enemies.tick(map,std::numeric_limits<float>::quiet_NaN(),0);
    assert(bat.age==0);
    enemies.tick(map,1240,2240);
    assert(bat.action==1 && bat.age==0);
    for(int i=0;i<18;i++)enemies.tick(map,1240,2240);
    assert(bat.action==2 && bat.age==0 && bat.hitbox.w==13);
    for (auto& a:enemies.active) if (a.name=="sf_bor") assert(a.action==1 && a.hitbox.w==14);
    auto bx=bat.x;
    enemies.tick(map,1240,2240);
    assert(bat.x<bx && bat.y>bat.spawnY);
    auto gen=bat.generation;
    bat.hp=-3;
    enemies.tick(map,540,1968);
    assert(!bat.visible && bat.hp==0 && bat.generation==gen+1 && !bat.hitbox.w);
    assert(axe.x==540.25f && axe.y==1968);
    for(int i=0;i<6000;i++) {
        const float px=float((i*13)%4320),py=float((i*19)%2432);
        enemies.tick(map,px,py);
        for(std::size_t j=0;j<enemies.active.size();++j) {
            auto& a=enemies.active[j];
            auto& b=control.active[j];
            assert(a.name==b.name && a.spawnX==b.spawnX && a.spawnY==b.spawnY);
            assert(a.x>=0 && a.x<=map.width() && a.y>=0 && a.y<=map.height());
            assert(a.hitbox.w>=0 && a.hitbox.h>=0);
            assert(a.stageIndex==b.stageIndex && a.member==b.member);
        }
    }
    assert(!bat.visible && bat.generation==gen+1 && bat.hp==0);
    std::cout<<"PASS 93 fixed, 8 regional, 12 species. 6000 ticks. OPD boxes, floor, animation, HP and generation.\n";
}
