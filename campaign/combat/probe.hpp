#include <rex/ppc/context.h>
#include <array>
#include "../../encounter/fc.hpp"
#include <unordered_map>
#include <cstdio>
#include <cmath>
#include <climits>
#include <cassert>
#include <vector>

namespace {
using std::uint32_t;
using std::uint64_t;
using std::uint8_t;
using std::uint16_t;
constexpr uint32_t entity=0x1000,vt=0x8000,anim=0x9000;
std::array<uint8_t,65536> mem;
std::unordered_map<uint32_t,uint8_t> constants;
template<class T> T load(uint32_t p){
    T n=0;
    if(p>=mem.size() && !constants.contains(p))fprintf(stderr,"missing constant %#x\n",p);
    for(unsigned j=0;j<sizeof(T);++j)
        n=(n<<8)|(p+j<mem.size()?mem[p+j]:constants.at(p+j));
    return n;
}
template<class T> void put(uint32_t p,T n){
    for(unsigned j=sizeof(T);j--;) {if(p+j<mem.size())mem.at(p+j)=uint8_t(n);else constants.at(p+j)=uint8_t(n);if constexpr(sizeof(T)>1)n>>=8;}
}
float get(uint32_t p){return std::bit_cast<float>(load<uint32_t>(p));}
void set(uint32_t p,float f){put(p,std::bit_cast<uint32_t>(f));}
int mode;
struct Script {
    int first,second;
    uint32_t bits;
    int cursor=0;
    int range(int lo,int hi){int v=cursor++?second:first;assert(v>=lo&&v<hi);return v;}
    uint32_t next(){++cursor;return bits;}
};
Script draws{};
void sub_8BF14EF0(PPCContext& c,uint8_t*){
    assert(c.r3.u32==entity && c.r5.u32==1);put(entity+17604,c.r4.u32);
}
bool makuShot=false;
using fc24::Shot;
std::vector<Shot> out;
void sub_8BF17460(PPCContext& c,uint8_t*){
    auto p=c.r4.u32;
    assert(load<uint32_t>(p+16)==11 && load<uint32_t>(p+20)==(makuShot?7:6));
    out.push_back({get(p),get(p+4),get(p+8),get(p+12),load<uint32_t>(p+24),load<uint32_t>(p+32)});
}
void external(PPCContext& c,int n){
    switch(n){
    case 2000:c.r3.s64=draws.range(c.r3.s32,c.r4.s32);break;
    case 2004:c.r3.u64=draws.next();break;
    case 352:case 652:break;
    case 64:c.r3.u64=mode;break;
    case 448:c.r3.u64=0;break;
    case 608:c.f1.f64=1;break;
    case 344:case 388:case 392:case 412:case 716:case 720:break;
    default:std::abort();
    }
}
#define REX_FUNC_PROLOGUE()
#define DEFINE_REX_FUNC(f) void f(PPCContext& ctx,uint8_t* base)
#define REX_CALL_INDIRECT_FUNC(v) external(ctx,v)
#define REX_LOAD_U8 load<uint8_t>
#define REX_LOAD_U16 load<uint16_t>
#define REX_STORE_U16 put<uint16_t>
#define REX_LOAD_U32 load<uint32_t>
#define REX_LOAD_U64 load<uint64_t>
#define REX_STORE_U8 put<uint8_t>
#define REX_STORE_U32 put<uint32_t>
#define REX_STORE_U64 put<uint64_t>
