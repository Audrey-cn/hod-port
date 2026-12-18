#include "treasure.hpp"
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <vector>

int main() {
    using namespace treasure23;
    static_assert(!eligible(-1,0)&&!eligible(0x30000,-1)&&!eligible(0x30000,12));
    static_assert(eligible(0x10006,5)&&runtime(0x10006)==7);
    static_assert(runtime(0x30039)==108&&runtime(0xd003e)==0xd003e);
    for(int i=0;i<12;++i)assert(eligible(0xd003e,i)==(i==7||i==9));
    assert(additional(-1,-1,0,99)==-1);
    assert(additional(9,301,-1,99)==-1);
    assert(additional(9,301,12,99)==-1);
    assert(additional(INT32_MAX,INT32_MIN,0,0)==-1);
    int rows,draws,guards;
    if(std::scanf("%d%d%d",&rows,&draws,&guards)!=3)return 1;
    for(int i=0;i<rows;++i){
        int raw,hero,key,allowed;
        assert(std::scanf("%d%d%d%d",&raw,&hero,&key,&allowed)==4);
        if(runtime(raw)!=key||eligible(raw,hero)!=bool(allowed)){
            std::fprintf(stderr,"Mismatch: 0x%x hero %d key %d/%d eligible %d/%d\n",raw,hero,
                runtime(raw),key,int(eligible(raw,hero)),allowed);
            return 2;
        }
    }
    std::uint64_t count=0;
    for(int i=0;i<draws;++i){
        int a,b,hero,n;
        assert(std::scanf("%d%d%d%d",&a,&b,&hero,&n)==4);
        std::vector<int> pool(n);
        for(int& item:pool)assert(std::scanf("%d",&item)==1);
        for(unsigned r=0;r<=2*pool.size()+1;++r){
            auto val=(r==2*pool.size()+1)?UINT32_MAX:r;
            auto got=additional(a,b,hero,val);
            auto expected=pool.empty()?-1:pool[val%pool.size()];
            if(got!=expected){
                std::fprintf(stderr,"Mismatch: group %d %d hero %d draw %u got 0x%x expected 0x%x\n",
                             a,b,hero,val,got,expected);
                return 3;
            }
            ++count;
        }
    }
    assert(guards==int(std::size(roster22::guards)));
    for(int i=0;i<guards;++i){
        int id,effect;
        assert(std::scanf("%d%d",&id,&effect)==2);
        const auto& guard=roster22::guards[i];
        assert(id==guard.id&&attribute(id)==effect);
        for(int n:guard.stats){
            int expected;
            assert(std::scanf("%d",&expected)==1&&n==expected);
        }
    }
    std::printf("PASS treasure %d armor, %d predicates, %d groups, %llu draws\n",guards,rows,draws,
        static_cast<unsigned long long>(count));
}
