#pragma once
#include "shared.hpp"
#include <cstdint>
#include <iterator>
namespace raid23 {
struct ActionStep;
// Data-driven action descriptors shared by the generic-boss executor.
// Each descriptor keeps the original selection action/event id, the original
// animation handler/sequence recovered from the TU2 bodies, and the source
// OPD timing. `visual` selects the imported raid clip only for frames and
// contact boxes; selection and timing are never collapsed to mode 1/2.
struct ActionDesc {
    int action;      // original selected action id (or puppet event id)
    int handler;     // asyu handler id (0..9) / puppet animation state
    int anim;        // original OPD sequence base id (pairs anim/anim+1)
    int ticks;       // original OPD sequence frame count
    int trigger;     // original launch event tick inside the sequence (-1 none)
    int visual;      // imported catalog clip offset within the form (0..2)
    Shot shot;       // projectile descriptor fired at the event tick
    int burst;
    const ActionStep* follow=nullptr;
    int followCount=0;
};
// Follow-up OPD sequences of the original asyu handler chain. Handlers call
// sub_82261F40(seq, layer) at entry and then branch to the next handler in
// their timer tail; ticks are the p_asyu.opd sequence totals (same source as
// the initial segment). `anim` is the OPD sequence base (anim/anim+1 pair).
struct ActionStep {
    int anim,ticks,trigger;
};
// (ActionStep defined here; forward declaration above keeps ActionDesc first.)
inline constexpr ActionStep asyuFollow0[]={{8,22,-1}};                         // 0x822624B8 -> 0x822625D0
inline constexpr ActionStep asyuFollow5[]={{10,55,-1}};                        // 0x82262A30 second sub_82261F40
inline constexpr ActionStep asyuFollow6[]={{20,48,-1},{22,5,-1},{10,55,-1}};   // 0x82262B50..0x82263690
inline constexpr ActionStep asyuFollow7[]={{26,23,-1},{28,12,-1}};             // 0x82263F08 -> 0x82263FD0
inline constexpr ActionStep asyuFollow8[]={{42,43,-1}};                        // 0x82264850 -> 0x822648F8
inline constexpr ActionStep asyuFollow9[]={{48,19,-1},{50,25,-1},{52,8,-1},{54,17,-1}}; // 0x82264BE0..0x82264F50
inline constexpr int actionTotalTicks(const ActionDesc& d){
    int total=d.ticks;
    for(int i=0;i<d.followCount;++i)total+=d.follow[i].ticks;
    return total;
}

// asyu: handler addresses in AsyuSelection dispatch animation through
// sub_82261F40(obj, sequence, 1) using p_asyu.opd sequences 6/7, 10/11,
// 12/13, 14/15, 18/19, 24/25, 40/41 and 46/47. Durations below are the OPD
// sequence totals. Attack handler overrides keep the imported attack visuals;
// the launch tick follows the original hit window of the chain sequence.
inline constexpr ActionDesc asyuActions[]={
    {0,0, 6,54,-1,0,Shot::Return,3,asyuFollow0,std::size(asyuFollow0)},
    {2,2,10,55,-1,0,Shot::Return,3},
    {3,3,10,55,-1,0,Shot::Return,3},
    {0,4,12,78, 9,1,Shot::Return,3}, // close override (+62564)
    {0,5,14,35, 0,2,Shot::Fan,3,asyuFollow5,std::size(asyuFollow5)}, // behind override (+62568)
    {6,6,18,56, 9,1,Shot::Return,3,asyuFollow6,std::size(asyuFollow6)},
    {7,7,24,38, 9,1,Shot::Return,3,asyuFollow7,std::size(asyuFollow7)},
    {8,8,40,41, 9,1,Shot::Return,3,asyuFollow8,std::size(asyuFollow8)},
    {9,9,46,27, 0,2,Shot::Fan,3,asyuFollow9,std::size(asyuFollow9)},
};
inline const ActionDesc* asyuDescForHandler(int handler){
    for(const auto& d:asyuActions)if(d.handler==handler)return &d;
    return nullptr;
}

// puppet: event/action states passed to sub_822AFBD8. State 6 uses OPD face
// sequence 3 with hand sequence 6 (union 63), state 7 uses sequence 4 with
// face sequence 3 (union 63). Other states keep the imported visual clips and
// launch windows until their full update chains are ported.
inline constexpr ActionDesc puppetActions[]={
    {3,3, 2,37,-1,0,Shot::Arc,3},
    {5,5, 3,63,20,1,Shot::Arc,3},
    {6,6, 3,63,20,1,Shot::Arc,3},
    {7,7, 4,63,24,2,Shot::Rain,3},
    {8,8, 3,63,20,1,Shot::Arc,3},
    {9,9, 4,63,24,2,Shot::Rain,3},
};
inline const ActionDesc* puppetDesc(int action){
    for(const auto& d:puppetActions)if(d.action==action)return &d;
    return nullptr;
}

// last: selected states from LastSelection (sub_822A67D0 output states
// 2..11,14..17). Each state runs the original Last.jnt2 animation clip
// selected by the raid catalog (clip ids 21/6 for modes 1/2, original
// duration/trigger from p_last/JNT2). Handlers 2..11 and 17 spawn 15 aimed
// projectiles per cast via sub_822A7F40 (bone 31/35); states 14/15/16 are
// position/state modifiers with a single aim shot. Even states use the ranged
// visual, odd states the ground visual (inference from handler/layout).
inline constexpr ActionDesc lastActions[]={
    {2,2,21,duration(2,1),event(2,1),1,Shot::Fan,15},
    {3,3,6, duration(2,2),event(2,2),2,Shot::Volley,15},
    {4,4,21,duration(2,1),event(2,1),1,Shot::Fan,15},
    {5,5,6, duration(2,2),event(2,2),2,Shot::Volley,15},
    {6,6,21,duration(2,1),event(2,1),1,Shot::Fan,15},
    {7,7,6, duration(2,2),event(2,2),2,Shot::Volley,15},
    {8,8,21,duration(2,1),event(2,1),1,Shot::Fan,15},
    {9,9,6, duration(2,2),event(2,2),2,Shot::Volley,15},
    {10,10,21,duration(2,1),event(2,1),1,Shot::Fan,15},
    {11,11,6,duration(2,2),event(2,2),2,Shot::Volley,15},
    {14,14,21,duration(2,1),event(2,1),1,Shot::Aim,1},
    {15,15,6,duration(2,2),event(2,2),2,Shot::Aim,1},
    {16,16,21,duration(2,1),event(2,1),1,Shot::Aim,1},
    {17,17,6,duration(2,2),event(2,2),2,Shot::Fan,15},
};
inline const ActionDesc* lastDescForState(int state){
    for(const auto& d:lastActions)if(d.action==state)return &d;
    return nullptr;
}
}
