#pragma once
// P27 R6: original skill growth rules (sub_82459050/sub_823CA6D8).
//
// Two separate mechanisms exist in the original player-data record
// (sub_82223348 pointer, base+4120):
//  * byte +1000+itemId high nibble: owned copy count / proficiency gate,
//    updated by sub_82224B48 on item add/remove (max sub_823C9800 = 9 for
//    categories 3..12/14). Categories 6/7/8 (SOUL/DKMG/LERN) use this
//    nibble directly as the skill rank; dispatcher passes rank-1 to the
//    shot emitter.
//  * 16x50 u32 table at +9784: per-hero, per-item-row XP (max 99999),
//    updated by sub_8245D008 on shot-hit callbacks. Categories
//    5/9/10/11 (SWPN/GLYP/SPRT/BST4) gate on a nonzero high nibble and
//    take rank 1..9 from XP thresholds below.
// The port already persists raw item counts in P21 pouch (encoded as raw
// SET IDs). Category 6/7/8 skill level is therefore derived from the
// existing save on load without adding a new save or wire field.
#include "loadout.hpp"
#include "treasure.hpp"
#include <algorithm>
#include <cstdint>
#include <iterator>

namespace roster22::proficiency {
inline constexpr int maxCopies=9;   // sub_823C9800 categories 3..12/14
inline constexpr int maxLevel=8;    // dispatcher passes rank-1 (0..8)
inline constexpr int maxXp=99999;   // sub_8245D008 clamp 0x1869f
// Original thresholds at 0x821d48c0..: rank 1 at <16, 2 <64, 3 <256,
// 4 <1024, 5 <4096, 6 <16384, 7 <32768, 8 <99999, 9 >=99999.
inline constexpr uint32_t xpThresholds[8]={16,64,256,1024,4096,16384,32768,99999};

constexpr int xpRank(uint32_t xp) {
    int rank=1;
    for(uint32_t t:xpThresholds){ if(xp<t)return rank; ++rank; }
    return 9;
}
constexpr int xpLevel(uint32_t xp) {
    return xpRank(xp)-1;
}
// Runtime skill ID -> original raw inventory category/index (rawID is what
// P21 pouch stores from SET treasure rewards; treasure23::runtime reverses it).
constexpr int categoryOf(int skillId) {
    for(int c=1;c<int(std::size(treasure23::detail::categories));++c){
        auto k=treasure23::detail::categories[c];
        if(k.count>0&&skillId>=k.base&&skillId<k.base+k.count)return c;
    }
    return 0;
}
constexpr int rawIdOf(int skillId) {
    int c=categoryOf(skillId);
    if(!c)return -1;
    auto k=treasure23::detail::categories[c];
    return (c<<16)|(skillId-k.base);
}
constexpr bool copyLeveled(int category) {
    return category==6||category==7||category==8;
}
constexpr bool xpLeveled(int category) {
    return category==5||category==9||category==10||category==11;
}
// Original sub_823C9800 max copies by item category.
constexpr int maxCopiesFor(int category) {
    if(category>=3&&category<=12)return maxCopies;
    if(category==14)return maxCopies;
    if(category==15)return 1;
    return 0; // categories 0..2
}
// High nibble value after an add/remove delta (original sub_82224B48).
constexpr int updatedCopyNibble(int oldCopies,int delta,int category) {
    const int cap=maxCopiesFor(category);
    return std::clamp(oldCopies+delta,0,cap);
}
// Category 6/7/8 effective level from owned copies: original high nibble
// rank minus one (dispatcher r9=r27-1). 0 or 1 copies both give rank 1/level 0;
// 9 copies give rank 9/level 8. Equipped skills count as at least one copy
// (original loadout sync sub_82224C80 raises a zero nibble to 1).
constexpr int copyLevel(int copies) {
    return std::clamp(std::max(copies,1),1,maxCopies)-1;
}
constexpr int effectiveLevel(int skillId,int copies,uint32_t xp=0) {
    const int category=categoryOf(skillId);
    if(copyLeveled(category))return copyLevel(copies);
    if(xpLeveled(category))return xpLevel(std::min<uint32_t>(xp,uint32_t(maxXp)));
    return 0;
}
template<class PouchLike>
inline int copiesFor(const Loadout& gear,const PouchLike& pouch) {
    const int raw=rawIdOf(gear.skillId());
    return raw<0?0:pouch.count(raw);
}
template<class PouchLike>
inline int derivedLevel(const Loadout& gear,const PouchLike& pouch,uint32_t xp=0) {
    if(gear.hero<0||gear.hero>=Loadout::size()||gear.skillId()<0)return 0;
    return effectiveLevel(gear.skillId(),copiesFor(gear,pouch),xp);
}
// Monotonic production sync: pouch counts never decrease for skill items
// (consumables are separate), and old-save/profile explicit levels are kept
// if higher. Returns true when the Loadout level changed.
template<class PouchLike>
inline bool syncSkillLevel(Loadout& gear,const PouchLike& pouch,uint32_t xp=0) {
    const int next=derivedLevel(gear,pouch,xp);
    if(next<=gear.skillLevel())return false;
    return gear.setSkillLevel(next);
}
}
