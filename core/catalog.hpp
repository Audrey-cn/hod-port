#pragma once
#include <cstdint>
namespace world22 {
struct WorldSpec{const char* key; int width,height,rooms;bool far;std::uint64_t hash;};
inline constexpr WorldSpec worlds[]={
#include "../private/worlds.inc"
};
}
