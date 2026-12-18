#pragma once

#include <limits>

namespace raid23 {

struct Signal {
    bool pending = false;
    int tick = -1;

    inline bool emit(int now, int delay);
    inline bool consume(int now);
};

inline bool Signal::emit(int now, int delay) {
    if (pending) return false;
    if (now < 0 || delay < 0) return false;
    if (delay > std::numeric_limits<int>::max() - now) return false;
    tick = now + delay;
    pending = true;
    return true;
}

inline bool Signal::consume(int now) {
    if (!pending) return false;
    if (now < tick) return false;
    pending = false;
    tick = -1;
    return true;
}

}  // namespace raid23