#pragma once
#include <cstdint>

namespace reward23 {
inline constexpr uint64_t splitmix64(uint64_t x) noexcept {
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return x;
}

inline constexpr uint32_t roll(uint64_t fingerprint, uint32_t tick, uint32_t index,
                               uint32_t slot, uint32_t lane) noexcept {
    uint64_t x = splitmix64(fingerprint);
    x = splitmix64(x ^ tick);
    x = splitmix64(x ^ index);
    x = splitmix64(x ^ slot);
    x = splitmix64(x ^ lane);
    return static_cast<uint32_t>(x >> 32);
}
}