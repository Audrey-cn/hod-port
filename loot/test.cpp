#include "loot.hpp"
#include <array>
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>

namespace {
using Data=std::vector<std::uint8_t>;
using loot20::Bag;
using stage18::Stage;
Data load(const char* f) {
    std::ifstream in(f,std::ios::binary);
    assert(in.good());
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
void write(Data& data,std::size_t pos,std::uint32_t value) {
    for (int i=0;i<4;++i) data.at(pos+i)=std::uint8_t(value>>(24-8*i));
}
Stage sample(const std::string& name,const Data& payload,int condition=0) {
    Data data(96+payload.size());
    write(data,0,0x5353442a);
    for (int i:{8,12,16})write(data,i,64);
    write(data,20,32+std::uint32_t(payload.size()));
    data[64]=std::uint8_t(condition*64+payload.size()/256);
    data[65]=std::uint8_t(payload.size());
    std::copy(name.begin(),name.end(),data.begin()+70);
    std::copy(payload.begin(),payload.end(),data.begin()+96);
    return Stage::decode(data);
}
void malformed(const Stage& stage) {
    try { Bag bag(stage);assert(false); }
    catch (const std::invalid_argument&) {}
}
void limits() {
    Bag empty{Stage{}};
    assert(empty.mask()==0 && empty.restore(0) && !empty.restore(1));
    assert(!empty.open(0,0) && !empty.pickup(0,0));
    malformed(sample("setItem",Data(11)));
    malformed(sample("setItem",Data(13)));
    malformed(sample("setItem",Data(24))); // duplicate coordinates
    malformed(sample("setItem",Data(12,255))); // negative sentinel
    malformed(sample("treasureBox",Data(8)));
    malformed(sample("treasureBox",Data(19)));
    malformed(sample("treasureBox",Data(24,255)));
    assert(Bag(sample("setItem",Data(11),1)).items().empty());
    Data red(24);
    write(red,0,2);
    write(red,8,0xffffffffu);write(red,12,0xffffffffu);
    write(red,16,0x10004);write(red,20,1000);
    for (int at:{0,4,8,12,16,20,24}) {
        auto changed=red;
        if (at==24) changed.resize(32);
        else changed[at+3]^=1;
        Bag unknown(sample("treasureBox",changed));
        assert(unknown.open(0,0)->id==-1 && unknown.inventory().empty());
        assert(unknown.restore(1) && unknown.inventory().empty());
    }
    Data slots(12*32);
    for (int i=0;i<32;++i)write(slots,12*i,i);
    Bag full{sample("setItem",slots)};
    assert(full.pickup(31,0) && full.mask()==0x80000000u);
    assert(full.restore(0xffffffffu) && full.inventory().at(0)==32);
    slots.resize(12*33);write(slots,12*32,32);
    malformed(sample("setItem",slots));
}
}
int main(int argc,char** argv) {
    assert(argc==2);
    const auto setup=Stage::decode(load(argv[1]));
    Bag bag(setup);
    assert(bag.chests().size()==17 && bag.items().size()==5);
    assert(!bag.mask() && bag.inventory().empty());
    assert(!bag.open(0,0) && !bag.pickup(0,0));
    std::array<int,6> types{};
    int candidates=0;
    for (const auto& c:bag.chests()) {
        assert(!c.taken && c.id==(c.type==2?0x10004:-1) && c.param==0);
        ++types.at(c.type);
        candidates+=int(c.pool.size());
        if (c.type==2) {
            assert(c.tableA==-1 && c.tableB==-1 && c.pool.size()==1);
            assert(c.pool[0].id==0x10004 && c.pool[0].weight==1000);
        }
        if (c.type==4) {
            assert(c.x==3312 && c.y==1744 && c.tableA==9 && c.tableB==301);
            assert(c.pool.size()==5 && c.pool[0].id==0xd0000 && c.pool[1].id==0xd0024);
            assert(c.pool[2].id==0x70001 && c.pool[3].id==0x60001 && c.pool[4].id==0x30039);
        }
        assert(!bag.pickup(c.x,c.y));
        assert(bag.open(c.x,c.y)==&c && c.taken);
        assert(!bag.open(c.x,c.y));
    }
    assert((types==std::array<int,6>{3,2,4,5,1,2}));
    assert(candidates==14 && bag.mask()==0x1ffff && bag.inventory().size()==1 && bag.inventory().at(0x10004)==4);
    constexpr int picks[][3]={{2928,2352,0xd0037},{294,1136,0xd0015},{888,992,0xd0008},
                              {1930,1679,0xd0037},{3616,1376,0xd001f}};
    std::map<int,int> expected={{0x10004,4}};
    for (const auto& p:picks) {
        assert(!bag.open(p[0],p[1]));
        auto* item=bag.pickup(p[0],p[1]);
        assert(item && item->taken && item->id==p[2]);
        ++expected[p[2]];
        assert(!bag.pickup(p[0],p[1]) && bag.inventory()==expected);
        Bag copy(setup);
        assert(copy.restore(bag.mask()) && copy.inventory()==expected && copy.mask()==bag.mask());
        assert(!copy.pickup(p[0],p[1]));
        assert(!copy.open(3312,1744));
    }
    assert(bag.mask()==0x3fffffu && bag.inventory().size()==5 && bag.inventory().at(0xd0037)==2);
    for(auto m:{0x400000u,0x80000000u,0xffffffffu}) {
        assert(!bag.restore(m) && bag.mask()==0x3fffffu && bag.inventory()==expected);
        for(auto& i:bag.items())assert(i.taken);
    }
    assert(bag.restore(1u<<5));
    assert(bag.inventory().size()==1 && bag.inventory().at(0x10004)==1);
    assert(!bag.open(3760,1983));
    assert(bag.restore((1u<<20)|1u));
    assert(bag.inventory().size()==1 && bag.inventory().at(0xd0037)==1);
    assert(!bag.pickup(1930,1679) && bag.pickup(2928,2352));
    assert(bag.inventory().at(0xd0037)==2);
    assert(bag.restore(0) && !bag.mask() && bag.inventory().empty());
    for(auto& c:bag.chests())assert(!c.taken);
    for(auto& i:bag.items())assert(!i.taken);
    limits();
    std::cout<<"PASS 17 chests, 14 raw candidates, 4 guaranteed red chests, 5 placed items, 5 IDs; deduplication, mask restore, malformed inputs, 32-bit boundary.\n";
}
