#include "contact.hpp"
#include "rng.hpp"
#include "debounce.hpp"
#include <climits>
#include <cassert>
int main(){
    raid23::HitLedger h;
    assert(!h.claim(-1,1)&&!h.claim(6,1)&&!h.claim(3,0));
    for(int i=0;i<6;i++){assert(h.claim(i,1));assert(!h.claim(i,1));assert(h.claim(i,INT_MAX));assert(!h.claim(i,3));}
    h.clear();assert(h.claim(4,1));
    raid23::Signal s;
    assert(!s.consume(0)&&!s.emit(-1,0)&&!s.emit(0,-1)&&!s.emit(5,INT_MAX));
    assert(s.emit(55,3)&&!s.emit(55,1)&&!s.consume(57)&&s.consume(58)&&!s.consume(58));
    assert(s.tick==-1&&s.emit(0,0)&&s.consume(5));
    using reward23::roll;
    constexpr auto a=roll(0x123456789ULL,132,4,1,0);
    static_assert(a!=roll(0x123456789ULL,132,1,4,0)&&a!=roll(0x23456789ULL,132,4,1,0));
    for(int i=0;i<1024;++i)assert(roll(2310,i,1,0,0)!=roll(2310,i,1,0,1));
}
