#include "pouch.hpp"
#include "walls.hpp"
#include "../core/catalog.hpp"
#include "../loot/loot.hpp"
#include "../topology/topology.hpp"
#include <cassert>
#include <climits>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <string>

static std::vector<uint8_t> readAsset(const std::string& name){
    std::string dir=std::getenv("STAGE")?std::getenv("STAGE"):"../private/assets";
    std::ifstream in(dir+"/"+name,std::ios::binary);
    if(!in)throw std::runtime_error(name);
    return {std::istreambuf_iterator<char>(in),{}};
}

int main(){
    using p21::Pouch;
    Pouch full;
    int previous=0;
    for(auto row:p21::catalog){
        assert(row.id>previous);
        for(int i=0;i<99;++i)assert(full.collect(row.id));
        assert(!full.collect(row.id));
        previous=row.id;
    }
    auto saved=full.encode();
    assert(full.rows()==632&&full.total()==99*632&&saved.size()<8192);
    assert(full.decode(saved)&&full.encode()==saved);
    for(int i=0;i<full.rows();++i){
        assert(full.selected()==i&&full.idAt(i)==p21::catalog[i].id);
        full.move(1);
    }
    full.move(INT_MIN);full.move(INT_MAX);assert(full.selected()==631);
    for(int key:{-1,0,0xd0040,0x10007,INT_MAX})assert(!Pouch::known(key)&&!full.collect(key));
    assert(!full.decode(saved+",1=1")&&full.encode()==saved);
    for(auto key:{0xd0022,0xd0025,0xd003f,0xd0035,0xd001a,0xd0015,0x10004,0x10006,0x20001}){
        Pouch bag;
        int hp=101,mp=10;
        bool ok=bag.collect(key);assert(ok);
        int a=Pouch::life(key),b=Pouch::mana(key);
        assert(bag.consume(hp,mp,303,100)==(a+b>0));
        assert(hp==std::min(303,101+a)&&mp==std::min(100,10+b));
        assert(bag.total()==(a+b==0));
    }
    assert(Pouch::life(0xd0022)==9999&&Pouch::mana(0xd0025)==9999);
    assert(Pouch::life(0xd003f)==86&&Pouch::mana(0xd001a)==20);
    assert(!Pouch::life(0xd0021)&&!Pouch::mana(0xd003b));

    std::set<int> graphics,allIds,poolIds;
    int maps=0,walls=0,empty=0,red=0,items=0,boxes=0;
    for(auto spec:world22::worlds)for(bool hard:{false,true}){
        std::string key=spec.key;
        auto set=readAsset(key+(hard?"_set_hard.dat":"_set.dat"));
        auto stage=stage18::Stage::decode(set);
        topology19::Terrain map(readAsset(key+"_hit.hit2"));
        assert(map.valid()&&map.width()==spec.width&&map.height()==spec.height);
        ++maps;
        p21::Walls barriers(stage,map.width(),map.height());
        loot20::Bag drops(stage);
        Pouch collected;
        for(auto& q:barriers.list){
            ++walls;graphics.insert(q.index);
            int cx=q.dropX(),cy=q.dropY()-1;
            auto bounds=topology19::Bounds{q.x,q.y,q.x+q.width(),q.y+q.height()};
            assert(!((bounds.left|bounds.top|bounds.right|bounds.bottom)&15));
            bool prior=map.solid(cx,cy);
            map.block(bounds,true);
            assert(barriers.solid(cx,cy)&&map.solid(cx,cy));
            int i=int(&q-barriers.list.data());
            assert(barriers.strike(q.right,q.top,1,1,1)<0);
            assert(barriers.strike(q.left,q.top,1,1,2)==i);
            map.block(bounds,false);
            assert(!barriers.solid(cx,cy)&&map.solid(cx,cy)==prior);
            assert(barriers.pickup(cx,cy,7)<0);
            if(q.id) {
                assert(barriers.pickup(cx,cy,8)==i&&q.taken);
                assert(collected.collect(q.id));allIds.insert(q.id);
            } else {++empty;assert(!q.taken);}
            assert(barriers.pickup(cx,cy,9)<0);
        }
        for(auto& d:drops.items()){
            ++items;allIds.insert(d.id);
            assert(drops.pickup(d.x,d.y)&&collected.collect(d.id)&&!drops.pickup(d.x,d.y));
        }
        for(auto& d:drops.chests()){
            ++boxes;
            for(auto& c:d.pool){
                poolIds.insert(c.id);allIds.insert(c.id);
                assert(Pouch::known(c.id));
            }
            assert(drops.open(d.x,d.y)&&!drops.open(d.x,d.y));
            if(d.id>0){
                ++red;
                assert(d.id>=0x10004&&d.id<=0x10006&&collected.collect(d.id));
            }
        }
        loot20::Bag restored(stage);
        assert(restored.restore(drops.mask())&&restored.inventory()==drops.inventory());
        Pouch roundtrip;
        assert(roundtrip.decode(collected.encode())&&roundtrip.encode()==collected.encode());
    }
    std::cout<<"layouts="<<maps<<" graphics="<<graphics.size()<<" walls="<<walls<<" empty="<<empty
        <<" fixed="<<items<<" boxes="<<boxes<<" red="<<red<<" candidates="<<poolIds.size()
        <<" IDs="<<allIds.size()<<" catalog="<<full.rows()<<" saved="<<saved.size()<<std::endl;
    assert(maps==22&&graphics.size()==50&&walls==114&&empty>0&&red==76&&poolIds.size()==103&&allIds.size()==136);
}
