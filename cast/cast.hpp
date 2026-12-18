#pragma once
#include <algorithm>
#include <iterator>

namespace cast22 {
struct Blade {int x,y,w,h;};
namespace detail {
struct Window {int begin,end; Blade primary,other;};
struct Clip {int ticks,offset,size;};
#ifdef CAST22_ISOLATED_TEST
#include "private/blades.inc"
#else
#include "../private/blades.inc"
#endif
static_assert(std::size(clips)==18||std::size(clips)==36);
constexpr Clip lookup(int hero,int action){
    if(hero<=0 || hero>=int(std::size(clips)/3) ||
       (action!=114 && action!=116 && action!=118))return {};
    return clips[hero*3+(action-114)/2];
}
constexpr Window sample(int hero,int action,int tick){
    auto c=lookup(hero,action);
    if(tick<0 || tick>=c.ticks)return {};
    for(int i=0;i<c.size;++i){
        const auto& win=windows[c.offset+i];
        if(tick<win.begin)break;
        if(tick<win.end)return win;
    }
    return {};
}
}
inline constexpr int count=int(std::size(detail::clips)/3);
constexpr const char* sheet(int index){
    constexpr const char* names[]={"soma","cast1","cast2","cast3","cast4","cast5",
                                   "cast6","cast7","cast8","cast9","cast10","cast11"};
    return index>=0&&index<count?names[index]:nullptr;
}
constexpr int duration(int hero,int action){
    return hero==0 ? 29 : detail::lookup(hero,action).ticks;
}
constexpr int age(int hero,int action,int ticks){
    int length=duration(hero,action);
    return !hero||!length ? ticks : std::clamp(ticks,0,length-1);
}
constexpr Blade blade(int hero,int action,int tick){
    return detail::sample(hero,action,tick).primary;
}
constexpr Blade blade2(int hero,int action,int tick){
    return detail::sample(hero,action,tick).other;
}
}
