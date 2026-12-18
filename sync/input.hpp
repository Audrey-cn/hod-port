#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace sync20 {
using Tick = uint32_t;
using Mask = uint16_t;
using Bytes = std::vector<uint8_t>;
using View = std::span<const uint8_t>;
constexpr Tick maxTicks=1800*60;
constexpr Tick window=128;
constexpr Tick maxBatch=12;
constexpr size_t header=16, trailer=4, maxPacket=header+2*maxBatch+trailer;
struct Session { uint32_t id, content; Tick ticks; };

inline bool valid(Mask m){
    constexpr unsigned allowed=1|2|16|64|128|256|512|1024|2048;
    return !(m&~allowed) && (m&192)!=192 && (m&768)!=768;
}
inline uint32_t crc(View data){
    uint32_t c=~0u;
    for(uint8_t b:data){
        c^=b;
        for(int i=0;i<8;++i)c=(c>>1)^((c&1)?0xedb88320u:0u);
    }
    return ~c;
}
inline void put32(Bytes& data,uint32_t n){
    for(int shift=24;shift>=0;shift-=8)data.push_back(uint8_t(n>>shift));
}
inline uint32_t get32(View data,size_t i){
    return (uint32_t(data[i])<<24)|(uint32_t(data[i+1])<<16)|(uint32_t(data[i+2])<<8)|data[i+3];
}
inline bool bounded(Session s,Tick first,size_t n){
    return s.id && s.ticks<=maxTicks && first && first<=s.ticks && n && n<=maxBatch && n<=s.ticks-first+1;
}

// SY, version, mask count, session, content, first tick, BE16 masks, CRC32.
inline Bytes encode(Session s,Tick first,std::span<const Mask> masks){
    if(!bounded(s,first,masks.size()))throw std::invalid_argument("invalid batch range");
    Bytes b{'S','Y',1,uint8_t(masks.size())};
    b.reserve(maxPacket);
    put32(b,s.id);put32(b,s.content);put32(b,first);
    for(auto m:masks){
        if(!valid(m))throw std::invalid_argument("invalid gameplay mask");
        b.push_back(uint8_t(m>>8));b.push_back(uint8_t(m));
    }
    put32(b,crc(b));
    return b;
}

enum class Result { accepted, duplicate, stale, ahead, malformed, foreign, damaged, conflict };
class Inbox {
    struct Slot {Tick tick=0;Mask mask=0;};
    Session session;
    std::array<Slot,window> slots{};
    Tick next=1;
public:
    explicit Inbox(Session s):session(s){
        if(!bounded(s,1,1))throw std::invalid_argument("invalid session");
    }
    Tick expected() const {return next;}
    bool ready() const {return next<=session.ticks&&slots[next%window].tick==next;}
    Mask take(){
        if(!ready())throw std::logic_error("input missing");
        return slots[next++%window].mask;
    }
    Result receive(View b){
        if(b.size()<header+2+trailer||b.size()>maxPacket||b[0]!='S'||b[1]!='Y'||b[2]!=1||
           b.size()!=header+2u*b[3]+trailer)return Result::malformed;
        if(get32(b,b.size()-trailer)!=crc(b.first(b.size()-trailer)))return Result::damaged;
        if(get32(b,4)!=session.id||get32(b,8)!=session.content)return Result::foreign;
        Tick first=get32(b,12),n=b[3];
        if(!bounded(session,first,n))return Result::malformed;
        // Reject an entire datagram before inserting any prefix. Never rewrite a consumed tick.
        std::array<Mask,maxBatch> masks{};
        for(Tick i=0;i<n;++i){
            masks[i]=Mask((uint16_t(b[header+2*i])<<8)|b[header+2*i+1]);
            if(!valid(masks[i]))return Result::malformed;
        }
        if(first+n<=next)return Result::stale;
        if(first+n>next+window)return Result::ahead;
        bool add=false;
        for(Tick i=0;i<n;++i){
            Tick t=first+i;
            if(t<next)continue;
            auto& slot=slots[t%window];
            if(slot.tick==t && slot.mask!=masks[i])return Result::conflict;
            if(slot.tick!=t)add=true;
        }
        if(!add)return Result::duplicate;
        for(Tick i=0;i<n;++i)if(first+i>=next)slots[(first+i)%window]={first+i,masks[i]};
        return Result::accepted;
    }
};
}
