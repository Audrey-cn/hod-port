#pragma once
#include "loadout.hpp"
#include <cstdint>
#include <iterator>
namespace treasure23 {
namespace detail {
struct Category { int first,count,base; };
struct ArmorMod { std::uint16_t attribute; std::int16_t fifth; };
struct Extra { std::uint16_t group,mask; int raw; };
#include "private/treasure.inc"
constexpr unsigned bit(int heroIndex) {
    if(heroIndex<0 || heroIndex>=roster22::Loadout::size())return 0;
    return 1u<<(roster22::heroes[heroIndex].id-1);
}
constexpr unsigned mask(int raw) {
    if((raw>=0x10003&&raw<=0x10006)||raw==0x20001)return 0xffff;
    unsigned category=static_cast<unsigned>(raw)>>16;
    if(category>=std::size(categories))return 0;
    auto kind=categories[category];
    int index=raw&0xffff;
    return index<kind.count?masks[kind.first+index]:0;
}
}
constexpr int attribute(int armorRuntimeId) {
    auto armor=detail::categories[4];
    if(armorRuntimeId<armor.base||armorRuntimeId>=armor.base+armor.count)return 0;
    return detail::attributes[armorRuntimeId-armor.base].attribute;
}
// The native preset owns one active guard slot. All weapon records in
// this build have a zero modifier. Temporary status modifiers are absent.
inline int luck(const roster22::Loadout& gear) {
    if(gear.hero<0||gear.hero>=roster22::Loadout::size())return 0;
    int sum=roster22::heroes[gear.hero].stats[4];
    auto armor=detail::categories[4];
    int i=gear.armorId()-armor.base;
    if(i>=0&&i<armor.count)sum+=detail::attributes[i].fifth;
    return std::clamp(sum,0,300);
}
constexpr bool eligible(int rawID,int heroIndex) {
    return (detail::bit(heroIndex)&detail::mask(rawID))!=0;
}
// Name lookup key: the local consumables catalog already uses the SET ID.
constexpr int runtime(int rawID) {
    if(!detail::mask(rawID))return -1;
    if((rawID>>16)==13)return rawID;
    return detail::categories[rawID>>16].base+(rawID&0xffff);
}
inline int additional(int tableA,int tableB,int heroIndex,std::uint32_t draw) {
    using namespace detail;
    unsigned role=bit(heroIndex);
    if(!role)return -1;
    auto first=[](int group) {
        return std::lower_bound(std::begin(pool),std::end(pool),group,
            [](const Extra& row,int n){return row.group<n;});
    };
    auto a=first(tableA),b=first(tableB);
    auto each=[&](auto accept){
        int i=0;
        for(auto it:{a,b}){
            int group=i++?tableB:tableA;
            for(;it!=std::end(pool)&&it->group==group;++it)
                if((it->mask&role)&&accept())return it->raw;
        }
        return -1;
    };
    unsigned n=0;
    each([&]{++n;return false;});
    if(!n)return -1;
    unsigned pos=draw%n;
    return each([&]{return pos--==0;});
}
}
