#pragma once
#include "wire.hpp"
#include "hash.hpp"
#include <bit>

namespace p22::net {
using Row=std::array<uint32_t,maxPlayers>;
inline void put64(Bytes& out,uint64_t value){
    sync20::put32(out,uint32_t(value>>32));sync20::put32(out,uint32_t(value));
}
inline uint64_t get64(View in,size_t pos){
    return (uint64_t(sync20::get32(in,pos))<<32)|sync20::get32(in,pos+4);
}
inline uint8_t allSlots(const Party& p){
    if(!valid(p))throw std::invalid_argument("invalid roster");
    return uint8_t((1u<<p.count)-1);
}
// The caller binds each authenticated channel to a fixed subset of the
// session's slots. This codec never interprets peer-provided addresses.
struct Batch {
    Tick first{};
    uint64_t previousHash{};
    uint8_t owner{},count{};
    std::array<Row,sync20::maxBatch> rows{};
    bool bounded(const Party& p)const{
        return valid(p)&&owner&&!(owner&~allSlots(p))&&count&&count<=sync20::maxBatch&&
               first&&first<=sync20::maxTicks&&count<=sync20::maxTicks-first+1;
    }
    Bytes encode(const Party& p)const{
        if(!bounded(p))throw std::invalid_argument("invalid input batch");
        Bytes out{'I','2',1,owner,count};
        sync20::put32(out,p.session);sync20::put32(out,first);put64(out,previousHash);
        for(size_t n=0;n<count;++n)for(size_t i=0;i<p.count;++i)if(owner&(1u<<i)){
            auto m=rows[n][i];
            if(!gameplay(m))throw std::invalid_argument("non-game input");
            out.push_back(uint8_t(m>>8));out.push_back(uint8_t(m));
        }
        sync20::put32(out,sync20::crc(out));
        return out;
    }
};
inline Result insert(Lockstep& q,const HashWindow& history,uint8_t allowed,View raw){
    if(raw.size()<27||raw.size()>25+2*sync20::maxBatch*maxPlayers||
       raw[0]!='I'||raw[1]!='2'||raw[2]!=1)return Result::malformed;
    if(sync20::get32(raw,raw.size()-4)!=sync20::crc(raw.first(raw.size()-4)))return Result::damaged;
    if(sync20::get32(raw,5)!=q.party().session||raw[3]!=allowed)return Result::foreign;
    Batch b{sync20::get32(raw,9),get64(raw,13),raw[3],raw[4]};
    if(!b.bounded(q.party())||raw.size()!=25u+2u*std::popcount(b.owner)*b.count)return Result::malformed;
    if(b.first<q.expected())return Result::stale;
    if(b.first>q.expected())return Result::ahead;
    auto state=history.compare(b.first-1,b.previousHash);
    if(state==HashWindow::Check::Pending)return Result::ahead;
    if(state!=HashWindow::Check::Equal)return Result::conflict;
    bool changed=false;
    size_t pos=21;
    for(Tick n=0;n<b.count;++n)for(uint8_t i=0;i<q.party().count;++i)if(allowed&(1u<<i)){
        uint32_t m=(uint32_t(raw[pos])<<8)|raw[pos+1];pos+=2;
        auto r=q.check(i,b.first+n,m);
        if(r!=Result::accepted&&r!=Result::duplicate)return r;
        b.rows[n][i]=m;
        changed|=r==Result::accepted;
    }
    // Commit only after the entire datagram validates.
    for(Tick n=0;n<b.count;++n)for(uint8_t i=0;i<q.party().count;++i)
        if(allowed&(1u<<i))q.submit(i,b.first+n,b.rows[n][i]);
    return changed?Result::accepted:Result::duplicate;
}

// A recorded input stream is tied to the whole party, stage content and
// loadouts. Decode all records before running a single simulation step.
struct Recording {
    Party party;
    std::vector<Row> rows;
    uint64_t terminal{};
    Bytes encode()const{
        if(rows.empty()||rows.size()>sync20::maxTicks)throw std::invalid_argument("recording length");
        Bytes out=encodeParty(party);
        sync20::put32(out,uint32_t(rows.size()));
        for(auto& row:rows)for(size_t i=0;i<party.count;++i){
            uint32_t m=row[i];
            if(!gameplay(m))throw std::invalid_argument("recording input");
            out.push_back(uint8_t(m>>8));out.push_back(uint8_t(m));
        }
        put64(out,terminal);sync20::put32(out,sync20::crc(out));return out;
    }
    static std::optional<Recording> decode(const Party& expected,View raw){
        if(!valid(expected))return {};
        size_t pos=28u+90u*expected.count;
        if(raw.size()<pos+16||decodeParty(raw.first(pos))!=expected)return {};
        auto count=sync20::get32(raw,pos);pos+=4;
        if(!count||count>sync20::maxTicks||raw.size()!=pos+count*2u*expected.count+12 ||
           sync20::get32(raw,raw.size()-4)!=sync20::crc(raw.first(raw.size()-4)))return {};
        Recording out{expected,std::vector<Row>(count)};
        for(auto& row:out.rows)for(size_t i=0;i<expected.count;++i){
            uint32_t m=(uint32_t(raw[pos])<<8)|raw[pos+1];pos+=2;
            if(!gameplay(m))return {};
            row[i]=m;
        }
        out.terminal=get64(raw,pos);return out;
    }
};
}
