// Uses the actual SET, HIT2, gate, platform and character movement solvers.
// Entry fixtures bypass the approach through the rest of each stage.
#include "mechanisms.hpp"
#include "../core/catalog.hpp"
#include "../topology/floors.hpp"
#include "../chapter/walls.hpp"
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
using namespace stage20;
using namespace topology19;
using Buffer=std::vector<uint8_t>;
Buffer read(const std::string& name){
    const char* root=std::getenv("STAGE");
    std::ifstream f(std::string(root?root:"../private/assets")+"/"+name,std::ios::binary);
    if(!f)throw std::runtime_error(name);
    return {std::istreambuf_iterator<char>(f),{}};
}
struct Entry {int x,y,switchX,switchY;};
constexpr Entry doors[]={
    {3056,1728,3584,1727},{2016,1152,2432,983},{1920,600,0,0},{3088,624,0,0},
    {1792,624,1792,640},{624,496,624,496},{3104,576,3264,735},{448,2400,448,2400},
    {3856,1024,3856,1023},{728,560,728,560},{3952,528,0,0}
};
static bool walk(int level,const Terrain& terrain, Mechanisms props, MovingFloors floors){
    auto seed=doors[level];
    auto it=std::find_if(props.list.begin(),props.list.end(),[](const Object& o){return o.kind==Kind::Chest&&o.type==4;});
    assert(it!=props.list.end());
    auto& gold=*it;
    auto y=level?props.ground(terrain,int(gold.x),int(gold.y)):std::optional<int>(int(gold.y)+32);
    assert(y);
    if(level)gold.y=*y-32;
    Body actor{float(seed.x),float(seed.y)};
    Body held;bool hold=false;
    if(level==3){
        int i=props.findTarget(actor,false);
        assert(i>=0&&props.list[i].kind==Kind::Mirror&&props.transport(terrain,actor,props.list[i]));
    }
    if(seed.switchX){
        auto s=std::find_if(props.list.begin(),props.list.end(),[&](auto& a){
            return (a.kind==Kind::Lever||a.kind==Kind::Plate)&&a.x==seed.switchX&&a.y==seed.switchY;
        });
        assert(s!=props.list.end());
        auto bottom=terrain.floor(seed.switchX,seed.switchY-16,seed.switchY+16);
        Body contact{s->x,float(bottom.value_or(seed.switchY)),0,0,true};
        if(s->kind==Kind::Plate){props.gates(contact,contact.x,1);held=contact;hold=true;}
        else{
            int selection=props.findTarget(contact,false);
            assert(selection==s-props.list.begin());
            props.trigger(selection,1);
        }
        assert(s->start>=0);
    }
    props.enemyLocks(terrain,1,[](int){return false;});
    int drop=0;
    bool reached=false;
    for(int tick=65;tick<720;++tick){
        if(drop)--drop;
        if(actor.wall&&actor.grounded){actor.vy=-5.5f;actor.grounded=false;}
        if(actor.grounded&&actor.y<*y&&props.supports(actor,tick)){drop=10;actor.vy=1;}
        // The entry fixture starts after a manually triggered switch. A
        // momentary pressure plate needs a held body; its release sequence is
        // covered separately by test_rules.cpp.
        if(hold)props.gates(held,held.x,tick);
        const float oldx=actor.x,oldy=actor.y;
        actor.vx=std::abs(actor.x-gold.x)<2?0.f:actor.x>gold.x?-1.65f:1.65f;
        floors.advance(props,tick);
        floors.move(terrain,actor,actor.vx,actor.vy,6,36,drop>0);
        props.resolve(terrain,actor,oldx,oldy,tick,drop>0,true);
        props.land(actor,oldy,[](float){return true;});
        if(!actor.grounded)actor.vy=std::min(6.5f,actor.vy+.235f);
        if(actor.grounded&&std::abs(actor.x-gold.x)<=8&&std::abs(actor.y-*y)<1){
            int index=int(it-props.list.begin());
            assert(props.findTarget(actor,false)!=index&&props.findTarget(actor,true)==index);
            reached=true;break;
        }
    }
    std::cout<<"chapter="<<level+1<<" entry="<<seed.x<<","<<seed.y
             <<" goal="<<gold.x<<","<<*y<<" at="<<actor.x<<","<<actor.y<<" reached="<<reached<<"\n";
    return reached;
}
int main(){
    int good=0,rails=0,switched=0,links=0,maskCount=0,cells=0,portals=0,exits=0,shutters=0;
    for(int i=0;i<int(std::size(world22::worlds));++i){
        auto& spec=world22::worlds[i];std::string key=spec.key;
        Terrain terrain(read(key+"_hit.hit2"));assert(terrain.valid());
        for(bool hard:{false,true}){
            auto stage=stage18::Stage::decode(read(key+(hard?"_set_hard.dat":"_set.dat")));
            Mechanisms m(stage,spec.width,spec.height);
            MovingFloors f(stage);
            std::cout<<"hard="<<hard<<" ";
            good+=walk(i,terrain,m,f);
            rails+=int(f.items().size());
            const auto initial=f.items();
            std::vector<Platform> platform(initial.begin(),initial.end());
            int k=0;
            std::set<size_t> linked;
            for(auto& r:stage.requests())if(r.enabled(false)&&(r.raw_name=="+moveFloor"||r.raw_name=="moveFloor"||r.raw_name=="moveFloor2")){
                if(r.raw_name=="+moveFloor"){++switched;assert(platform.at(k).action==0);linked.insert(k);}
                ++k;
            }
            assert(k==int(platform.size()));
            f.advance(m,1);
            for(size_t j:linked)assert(f.items()[j].x==platform[j].x&&f.items()[j].y==platform[j].y);
            for(auto& o:m.list){
                if(o.kind==Kind::Cells)++cells;
                if(o.kind==Kind::HitSwitch){
                    assert(o.parent>=0&&m.list[o.parent].kind==Kind::Hammer);
                    const auto& arm=m.list[o.parent];
                    assert(Mechanisms::hammerAngle(arm,30)==0);
                    assert(!m.attackSwitch(o.x+28,o.y-3,6,6,2));
                    assert(m.attackSwitch(o.x,o.y,1,1,3));
                    assert(!m.attackSwitch(o.x,o.y,1,1,4));
                    assert(arm.start==3&&m.list.at(arm.parent).start==3);
                    assert(Mechanisms::hammerAngle(arm,33)<0&&Mechanisms::hammerAngle(arm,123)==0);
                }
                if(o.kind==Kind::Mask){
                    auto d=m.digest();
                    m.eraseWall(o.targetX,o.targetY,2);assert(d!=m.digest()&&o.start==2);++maskCount;
                }
                if(o.kind==Kind::Painting||o.kind==Kind::Frame||o.kind==Kind::Mirror){
                    Body b{o.x,o.y};
                    ++portals;
                    if(m.transport(terrain,b,o)){++exits;assert(b.grounded);}
                    else std::cerr<<"blocked exit "<<i+1<<" "<<o.x<<","<<o.y<<"\n";
                }
            }
            m.enemyLocks(terrain,3,[](int){return true;});
            for(auto& o:m.list)if(o.kind==Kind::EnemyLock)assert(o.start<0);
            m.enemyLocks(terrain,4,[](int){return false;});
            for(size_t q=0;q<m.list.size();++q){
                auto& o=m.list[q];
                if(o.kind==Kind::Plate||o.kind==Kind::Lever)m.trigger(int(q),4);
                if(o.kind==Kind::Gate||o.kind==Kind::Horizontal){
                    ++shutters;
                    if(o.parent>=0){++links;assert(o.start==4&&Mechanisms::rise(o,150)==o.extent);}
                }
            }
            constexpr int release=4+SwitchDrive::delay(false);
            for(int tick=5;tick<release;++tick){
                f.advance(m,tick);
                for(size_t j:linked)assert(f.items()[j].x==platform[j].x&&f.items()[j].y==platform[j].y);
            }
            f.advance(m,release);
            for(size_t j:linked)assert(f.items()[j].x!=platform[j].x||f.items()[j].y!=platform[j].y);
            for(int tick=release+1;tick<1200;++tick)f.advance(m,tick);
            for(auto& a:f.items())assert(std::isfinite(a.x)&&std::isfinite(a.y));
        }
    }
    std::cout<<"layouts="<<good<<" rails="<<rails<<" linked_rails="<<switched<<" devices_with_parent="<<links
             <<" gates="<<shutters<<" masks="<<maskCount<<" cell_groups="<<cells<<" transport="<<exits<<"/"<<portals<<std::endl;
    assert(good==22&&rails==145&&switched==22&&maskCount==12&&cells==116&&portals==exits);
}
