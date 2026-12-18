#pragma once
#include <cstdint>

namespace roster22 {
template<class Allowed>
constexpr int rotateIndex(int current,int count,int delta,Allowed allowed) noexcept {
    if(count<=0 || current<0 || current>=count || !allowed(current))return -1;
    if(!delta)return current;
    int available=0;
    for(int i=0;i<count;++i)available+=allowed(i)?1:0;
    const auto magnitude=delta<0 ? std::uint64_t{0}-static_cast<std::uint64_t>(delta)
                                 : static_cast<std::uint64_t>(delta);
    auto steps=magnitude%static_cast<std::uint64_t>(available);
    int i=current;
    while(steps){
        if(delta<0)i=i?i-1:count-1;
        else i=(i==count-1)?0:i+1;
        if(allowed(i))--steps;
    }
    return i;
}
constexpr std::uint64_t mix(std::uint64_t state, std::uint32_t raw) noexcept {
    for (unsigned int shift = 32; shift != 0;) {
        shift -= 8;
        state ^= static_cast<std::uint64_t>((raw >> shift) & UINT32_C(0xff));
        state *= UINT64_C(1099511628211);
    }
    return state;
}

}
