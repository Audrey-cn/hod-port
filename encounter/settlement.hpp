#pragma once
#include "../chapter/pouch.hpp"
#include "../loot/loot.hpp"
#include "rng.hpp"
#include "../roster/treasure.hpp"
namespace reward23 {
struct Bonus {int gear=0,soul=0,luck=0;};
// Original sub_823AA600 and sub_823AA6D8. The input candidate uses
// unexpanded SET weights and a category/index pair, not a runtime ID.
inline uint64_t weight(const loot20::Candidate& c,Bonus b){
    if(c.weight<=0||c.id<=0)return 0;
    uint64_t w=uint64_t(c.weight)*10;
    int kind=c.id>>16;
    int gear=std::clamp(b.gear,0,2),soul=std::clamp(b.soul,0,2);
    if(kind==1||kind==2||kind==13||kind==14)
        return std::max<uint64_t>(1,w>>std::min(gear+soul,2));
    w+=std::clamp(b.luck,0,300);
    for(int i=0;i<(kind==6?soul:gear);++i)w=(w+20)*12/10;
    return w;
}
inline int select(const loot20::Drop& d,uint32_t primary,uint32_t secondary,int hero,Bonus bonus){
    if(d.id>0)return d.id;
    uint64_t total=0;
    int first=-1;
    for(auto& c:d.pool)if(treasure23::eligible(c.id,hero)&&c.weight>0){
        total+=weight(c,bonus);if(first<0)first=c.id;
    }
    uint64_t r=primary%std::max<uint64_t>(10000,total);
    for(auto& c:d.pool)if(treasure23::eligible(c.id,hero)){
        auto w=weight(c,bonus);
        if(r<w)return c.id;
        r-=w;
    }
    int id=treasure23::additional(d.tableA,d.tableB,hero,secondary);
    // Original runtime ID 7 is raw category 1, index 6.
    return id>0?id:first>0?first:0x10006;
}
inline int draw(const loot20::Drop& d,const roster22::Loadout& gear,uint64_t seed,int tick,int index,int slot){
    int attr=treasure23::attribute(gear.armorId());
    Bonus bonus{int(attr==14),int(attr==10),treasure23::luck(gear)};
    return select(d,roll(seed,tick,index,slot,0),roll(seed,tick,index,slot,1),gear.hero,bonus);
}
struct Settlement {
    int frame=0,owner=-1,index=-1,members=0;
    std::array<int,6> awards{-1,-1,-1,-1,-1,-1};
    uint32_t claimed=0;
    bool seal(int tick,int slot,int chest,int size){
        if(frame||tick<1||tick>=108000||slot<0||slot>=size||size>6||chest<0)return false;
        frame=tick;owner=slot;index=chest;members=size;
        return true;
    }
    void award(int slot,p21::Pouch& pouch,const loot20::Bag& bag,const roster22::Loadout& gear,uint64_t seed){
        if(!frame||slot<0||slot>=members||(claimed&(1u<<slot)))return;
        const auto& chest=bag.chests().at(index);
        if(!chest.taken||chest.type!=4)return;
        int id=draw(chest,gear,seed,frame,index,slot);
        if(id>0&&pouch.collect(id))awards[slot]=id;
        claimed|=1u<<slot;
    }
    template<class D>void capture(D& d)const{
        d.add(frame);d.add(owner);d.add(index);d.add(members);d.add(claimed);
        for(int n:awards)d.add(n);
    }
};
}
