#pragma once
#include <array>

namespace raid23 {

struct HitLedger {
    std::array<int, 6> swings;

    HitLedger() : swings{} {}

    inline bool claim(int slot, int swing) {
        if (slot < 0 || slot > 5) return false;
        if (swing <= 0) return false;
        if (swing <= swings[slot]) return false;
        swings[slot] = swing;
        return true;
    }

    inline void clear() {
        swings.fill(0);
    }
};

}