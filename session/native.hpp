#pragma once
#include "profile.hpp"
#include "../raid/catalog.hpp"
#include "../chapter/catalog.hpp"
#include "../core/catalog.hpp"

namespace p22::net {
// Bind the chosen native layout and loadouts before accepting gameplay.
// The authenticated transport must supply a fresh, nonzero session ID.
// This checksum catches accidental content drift, not malicious edits.
enum class Simulation {Independent,Shared};
inline Party startParty(uint32_t session,uint16_t stage,bool hard,View set,View hit,
                        std::span<const roster22::Loadout> loadouts,
                        Simulation mode=Simulation::Independent) {
    if(!session||stage>=std::size(world22::worlds)||set.empty()||hit.empty()
       ||loadouts.empty()||loadouts.size()>maxPlayers)
        throw std::invalid_argument("invalid native session");
    uint64_t content=0xcbf29ce484222325ULL;
    auto add=[&](uint64_t word){content=(content^word)*0x100000001b3ULL;};
    add(world22::worlds[stage].hash);
    add(roster22::contentHash);
    if(auto* b=raid23::get(stage)){
        add(b->hp);add(b->power);add(b->forms);add(b->x);add(b->y);
        for(int k=0;k<b->forms*3;++k){
            add(raid23::duration(stage,k));add(raid23::event(stage,k));
        }
    }
    add(sync20::crc(set));add(sync20::crc(hit));
    for(auto& row:p21::catalog){add(row.id);add(row.hp);add(row.mp);}
    Party room{session,23,content,stage,hard,uint8_t(loadouts.size())};
    if(mode==Simulation::Shared)room.revision|=1u<<16;
    for(size_t i=0;i<loadouts.size();++i)room.players[i]=describe(loadouts[i]);
    std::array<roster22::Loadout,maxPlayers> verified{};
    if(!restore(room,verified))throw std::invalid_argument("invalid player profile");
    return room;
}
}
