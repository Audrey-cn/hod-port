#pragma once
#include "../sync/input.hpp"
#include <array>
#include <cstdint>

namespace p22::net {
using Bytes=sync20::Bytes;
using View=sync20::View;
using Tick=sync20::Tick;
using Result=sync20::Result;
inline constexpr uint8_t maxPlayers=6;
inline constexpr uint32_t skill=1u<<11;
struct Player {
    uint16_t hero{};
    std::array<uint32_t,12> equipment{};
    std::array<uint32_t,8> skills{};
    uint64_t profile{};
    bool operator==(const Player&)const=default;
};
struct Party {
    uint32_t session{}, revision{};
    uint64_t content{};
    uint16_t stage{};
    bool hard{};
    uint8_t count{};
    std::array<Player,maxPlayers> players{};
    bool operator==(const Party&)const=default;
};
inline bool valid(const Party& p){
    if(!p.count || p.count>maxPlayers || !p.session || !p.content || !p.revision)return false;
    // One canonical party description. The game validates all occupied slots
    // against its own roster before starting, including mod/DLC availability.
    for(size_t i=p.count;i<maxPlayers;++i)if(p.players[i]!=Player{})return false;
    return true;
}
struct Frame {
    Tick tick{};
    std::array<uint32_t,maxPlayers> down{},pressed{};
    bool operator==(const Frame&)const=default;
};
inline bool gameplay(uint32_t mask){
    return mask<=4095 && sync20::valid(sync20::Mask(mask&~skill));
}
class Lockstep {
    struct Row {Tick tick{};std::array<uint32_t,maxPlayers> down{};uint8_t occupied{};};
    Party room_;
    std::array<Row,sync20::window> rows_{};
    std::array<uint32_t,maxPlayers> previous_{};
    Tick next_=1;
public:
    explicit Lockstep(const Party& p):room_(p){
        if(!valid(p))throw std::invalid_argument("invalid party");
    }
    const Party& party()const{return room_;}
    Tick expected()const{return next_;}
    Result check(uint8_t slot,Tick tick,uint32_t mask)const{
        if(slot>=room_.count||!tick||tick>sync20::maxTicks||!gameplay(mask))return Result::malformed;
        if(tick<next_)return Result::stale;
        if(tick-next_>=sync20::window)return Result::ahead;
        const auto& row=rows_[tick%sync20::window];
        if(row.tick==tick && (row.occupied&(1u<<slot)))
            return row.down[slot]==mask?Result::duplicate:Result::conflict;
        return Result::accepted;
    }
    Result submit(uint8_t slot,Tick tick,uint32_t mask){
        Result r=check(slot,tick,mask);
        if(r==Result::accepted){
            auto& row=rows_[tick%sync20::window];
            if(row.tick!=tick)row=Row{tick};
            row.down[slot]=mask;
            row.occupied|=uint8_t(1u<<slot);
        }
        return r;
    }
    bool ready()const{
        const auto& row=rows_[next_%sync20::window];
        return row.tick==next_ && row.occupied==(1u<<room_.count)-1;
    }
    Frame take(){
        if(!ready())throw std::logic_error("missing player input");
        Frame f{next_,rows_[next_%sync20::window].down};
        for(size_t i=0;i<room_.count;++i)f.pressed[i]=f.down[i]&~previous_[i];
        previous_=f.down;
        ++next_;
        return f;
    }
};
}
