#pragma once
#include "shared.hpp"
#include <cstdint>
namespace raid23 {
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
};

// asyu: handler addresses in AsyuSelection dispatch animation through
// sub_82261F40(obj, sequence, 1) using p_asyu.opd sequences 6/7, 10/11,
// 12/13, 14/15, 18/19, 24/25, 40/41 and 46/47. Durations below are the OPD
// sequence totals. Attack handler overrides keep the imported attack visuals;
// the launch tick follows the original hit window of the chain sequence.
inline constexpr ActionDesc asyuActions[]={
    {0,0, 6,54,-1,0,Shot::Return,3},
    {2,2,10,55,-1,0,Shot::Return,3},
    {3,3,10,55,-1,0,Shot::Return,3},
    {0,4,12,78, 9,1,Shot::Return,3}, // close override (+62564)
    {0,5,14,35, 0,2,Shot::Fan,3},    // behind override (+62568)
    {6,6,18,56, 9,1,Shot::Return,3},
    {7,7,24,38, 9,1,Shot::Return,3},
    {8,8,40,41, 9,1,Shot::Return,3},
    {9,9,46,27, 0,2,Shot::Fan,3},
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
}
