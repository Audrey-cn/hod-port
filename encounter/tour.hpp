#pragma once
#include "trial.hpp"
namespace trial23 {
struct Tape {int hero,weapon,armor,skill;const unsigned* keys;size_t frames;};
#include "../private/tour.inc"
inline roster22::Loadout load(int i){
    const auto& t=duels[i];
    roster22::Loadout g;
    if(!g.restore(t.hero,t.weapon,t.armor,t.skill))throw std::runtime_error("bad duel profile");
    return g;
}
inline Input replay(Play& p){
    const auto& t=duels[p.stageIndex];
    auto frame=size_t(p.ticks);
    if(frame<t.frames){
        auto now=t.keys[frame];return unpack(now,now&~(frame?t.keys[frame-1]:0));
    }
    if(!p.defeated()||frame!=t.frames)throw std::logic_error("duel replay mismatch");
    // Only after the death event, move to the gold chest for the separate settlement check.
    p.foot=gold(p);
    return unpack(Interact,Interact);
}
}
