#include "stage.hpp"
#include <algorithm>
#include <bit>
namespace stage18 {
namespace {
Bytes region(Bytes b,size_t start,size_t n) {
    if (start>b.size() || n>b.size()-start) throw std::invalid_argument("truncated table");
    return b.subspan(start,n);
}
uint16_t word(Bytes b,size_t start) {
    auto p=region(b,start,2);
    return uint16_t(uint16_t(p[0])<<8 | p[1]);
}
uint32_t dword(Bytes b,size_t start) {
    return (uint32_t(word(b,start))<<16) | word(b,start+2);
}
std::string key(Bytes b) {
    auto end=std::find(b.begin(),b.end(),0);
    if(end==b.end()) throw std::invalid_argument("missing key terminator");
    return std::string(b.begin(),end);
}
int32_t s16(uint16_t w) {return std::bit_cast<int16_t>(w);}
int32_t s14(uint16_t w) {return int32_t(w&0x1fff) - int32_t(w&0x2000);}
}
uint32_t type_id(std::string_view name) {
    uint32_t h=0x811c9dc5u;
    for(unsigned char c:name) h=(h*0x01000193u)^c;
    return h;
}
Stage Stage::decode(Bytes bytes) {
    if(bytes.size()<64 || dword(bytes,0)!=0x5353442au) throw std::invalid_argument("not SSD*");
    // Bound work and memory before the first allocation. The offsets belong
    // to this file, not a relocated image or an emulated address space.
    const auto fixed_a=dword(bytes,8), fixed_b=dword(bytes,12), variable=dword(bytes,16);
    const auto n=word(bytes,26), m=word(bytes,28);
    if(fixed_a<64 || uint64_t(fixed_a)+40ull*n>fixed_b || uint64_t(fixed_b)+32ull*m>variable)
        throw std::invalid_argument("table overlaps");
    auto a=region(bytes,fixed_a,size_t(n)*40), b=region(bytes,fixed_b,size_t(m)*32);
    auto v=region(bytes,variable,dword(bytes,20));
    Stage result;
    while(!v.empty()) {
        auto prefix=region(v,0,32);
        auto header=word(prefix,0);
        auto payload=region(v,32,header&0x3fff);
        auto name=key(prefix.subspan(6));
        const auto stripped=std::string_view(name).find_first_not_of('+');
        if(stripped==std::string_view::npos) throw std::invalid_argument("empty type name");
        const auto id=type_id(std::string_view(name).substr(stripped));
        Placed p{{s16(word(prefix,2)),s16(word(prefix,4))},
                 {payload.begin(),payload.end()},uint32_t(stripped),id};
        result.requests_.push_back({std::move(name),uint8_t(header>>14),std::move(p)});
        v=v.subspan(32+payload.size());
    }
    for(size_t i=0;i<n;i++) {
        auto row=a.subspan(i*40,40);
        const auto y=word(row,2);
        Region r{{s16(word(row,0)),s14(y)},{s16(word(row,4)),s16(word(row,6))},
                 row[9],row[8],row[10]!=0,dword(row,12)};
        result.requests_.push_back({key(row.subspan(16)),uint8_t(y>>14),r});
    }
    for(size_t i=0;i<m;i++) {
        auto row=b.subspan(i*32,32);
        const auto packed=word(row,4), y=word(row,6);
        Entry e{s16(packed)>>1,s14(y),uint32_t(packed&1),dword(row,0)};
        result.requests_.push_back({key(row.subspan(8)),uint8_t(y>>14),e});
    }
    return result;
}
const World::Object* World::find(Handle h) const {
    if(h.slot>=slots_.size())return nullptr;
    auto& s=slots_[h.slot];
    return s.live && s.version==h.version ? &s.object : nullptr;
}
Handle World::create(const Placed& seed) {
    Handle parent{};
    if(seed.depth) {
        for(auto i=order_.rbegin();i!=order_.rend();++i) {
            const auto depth=find(*i)->seed.depth;
            if(depth==seed.depth-1){parent=*i;break;}
            if(!depth)break;
        }
    }
    Object obj{seed,seed.origin,parent};
    const bool reuse=!free_.empty();
    const size_t slot=reuse?free_.back():slots_.size();
    const Handle h{slot,reuse?slots_[slot].version:1};
    order_.push_back(h);
    if(reuse) {
        free_.pop_back();slots_[slot]={std::move(obj),h.version,true};
    } else {
        try {slots_.push_back({std::move(obj),h.version,true});}
        catch(...) {order_.pop_back();throw;}
    }
    return h;
}
bool World::move(Handle h,Point p) {
    if(!find(h))return false;
    slots_[h.slot].object.position=p;
    return true;
}
bool World::remove(Handle h) {
    if(!find(h))return false;
    auto& item=slots_[h.slot];
    if(item.version<UINT64_MAX) {free_.push_back(h.slot); ++item.version;}
    item.live=false;
    order_.erase(std::find(order_.begin(),order_.end(),h));
    return true;
}
}
