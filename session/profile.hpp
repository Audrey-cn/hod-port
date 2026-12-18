#pragma once
#include "party.hpp"
#include "../roster/loadout.hpp"
#include <limits>
namespace p22::net {
// P27 R4: skill upgrade tier travels in the existing spare skills[2] word
// (0..8). Level 0 leaves it zero, so legacy level-0 profiles and party
// packets keep byte-identical encoding and digest. A nonzero tier changes
// Loadout::digest() (tag 0x534C564C), so all seats must run the same version;
// older peers reject it instead of silently dropping the tier.
inline constexpr std::size_t profileLevelSlot=2;
// Wire value zero is an empty slot. Real IDs are sent as source ID + 1,
// independent of the table's in-memory layout and local sorting order.
inline Player describe(const roster22::Loadout& gear){
    if(gear.cooldown!=0||gear.hero<0||gear.hero>=roster22::Loadout::size())
        throw std::invalid_argument("roster must be captured before gameplay");
    Player pl{};
    pl.hero=uint16_t(gear.hero);
    pl.equipment[0]=uint32_t(gear.weaponId()+1);
    pl.equipment[1]=uint32_t(gear.armorId()+1);
    pl.skills[0]=uint32_t(gear.skillId()+1);
    pl.skills[1]=uint32_t(gear.skillFamily()+1);
    pl.skills[profileLevelSlot]=uint32_t(gear.skillLevel());
    pl.profile=gear.digest();
    return pl;
}
inline bool restore(const Player& pl,roster22::Loadout& target){
    for(auto id:{pl.equipment[0],pl.equipment[1],pl.skills[0]})
        if(id>uint32_t(std::numeric_limits<int>::max()))return false;
    if(pl.skills[profileLevelSlot]>8)return false;
    roster22::Loadout next;
    if(!next.restore(pl.hero,int(pl.equipment[0])-1,int(pl.equipment[1])-1,int(pl.skills[0])-1))
        return false;
    if(!next.setSkillLevel(int(pl.skills[profileLevelSlot])))return false;
    if(describe(next)!=pl)return false; // family, reserved fields, and catalog fingerprint
    target=next;
    return true;
}
inline bool restore(const Party& p,std::array<roster22::Loadout,maxPlayers>& slots){
    if(!valid(p))return false;
    std::array<roster22::Loadout,maxPlayers> next{};
    for(size_t i=0;i<p.count;++i)if(!restore(p.players[i],next[i]))return false;
    slots=next;
    return true;
}
}
