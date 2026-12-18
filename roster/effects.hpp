#pragma once
#include "loadout.hpp"
namespace roster22 {
// Skill IDs are stable across DLC directory and picker order. A special-role
// empty slot returns -1. The renderer only sees snapshots of successful casts.
inline int action(const Loadout& gear){return gear.skillId();}
}
