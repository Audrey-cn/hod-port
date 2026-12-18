#pragma once
#include <iterator>
namespace raid23 {
struct Box { int x,y,w,h; };
struct Boss { const char* key; const char* sheet; int x,y,hp,power,forms,dir; };
namespace detail {
struct Step { int end; Box hurt,hit; };
struct Clip { int offset,count,ticks,trigger; };
struct Phase { int hp,power; };
#ifdef RAID23_TEST
#include "private/raid.inc"
#else
#include "../private/raid.inc"
#endif
static_assert(std::size(bosses)==10 && std::size(clips)==std::size(phases)*3);
constexpr int phase(int stage,int form) {
    if(stage<1 || stage>10 || form<0 || form>=bosses[stage-1].forms)return -1;
    int first=0;
    for(int i=0;i<stage-1;++i)first+=bosses[i].forms;
    return first+form;
}
constexpr Clip clip(int stage,int action){
    if(stage==10 && action>=100 && action<114)return ryuClips[action-100];
    if(stage==9 && action>=6 && action<6+int(std::size(originsPoses)))return originsPoses[action-6];
    int i=phase(stage,action/3);
    return action<0 || i<0 ? Clip{0,0,0,-1}:clips[3*i+action%3];
}
static_assert(std::size(steps)==std::size(secondary));
constexpr int index(int stage,int action,int age) {
    auto c=clip(stage,action);
    if(age<0||c.count==0)return -1;
    age%=c.ticks;
    int lo=c.offset,hi=lo+c.count;
    while(lo<hi) {
        int m=lo+(hi-lo)/2;
        if(steps[m].end<=age)lo=m+1;
        else hi=m;
    }
    return lo;
}
constexpr Step sample(int stage,int action,int age){
    int i=index(stage,action,age);
    return i<0?Step{}:steps[i];
}
}
constexpr const Boss* get(int stage){return stage>=1&&stage<=10?&detail::bosses[stage-1]:nullptr;}
constexpr int phaseHp(int stage,int form){
    int i=detail::phase(stage,form);return i<0?0:detail::phases[i].hp;
}
constexpr int phasePower(int stage,int form){
    int i=detail::phase(stage,form);return i<0?0:detail::phases[i].power;
}
constexpr int duration(int stage,int action){return detail::clip(stage,action).ticks;}
constexpr int event(int stage,int action){return detail::clip(stage,action).trigger;}
constexpr Box hurt(int stage,int action,int age){return detail::sample(stage,action,age).hurt;}
constexpr Box hurt2(int stage,int action,int age){
    int i=detail::index(stage,action,age);
    return i<0?Box{}:detail::secondary[i];
}
constexpr Box hit(int stage,int action,int age){
    return age>=duration(stage,action)?Box{}:detail::sample(stage,action,age).hit;
}
}
