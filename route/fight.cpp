// Generate a reproducible, ordinary input stream. This solver is offline only.
#include "route.hpp"
using namespace ch1;
using Phase=boss20::Boss::Phase;
unsigned choose(const Play& p, unsigned prev, int offset, int jump){
    auto& b=p.boss;
    float dx=(b.hp?b.x-offset:3312)-p.foot.x;
    unsigned mask=0;
    if(std::abs(dx)>1.25f)mask=dx>0?128:64;
    else if(!b.hp){if(b.defeated()&&!(prev&1024))mask=1024;}
    else if((offset<0)!=(p.dir<0))mask=offset<0?64:128;
    else if(p.attack<0&&!p.stagger&&!(prev&2)&&b.phase()!=Phase::Stomp&&b.phase()!=Phase::Falling)mask=2;
    if(jump==0&&b.hp)mask|=1;
    return mask;
}
int main(int argc,char** argv){
    auto p=start();auto t=read(std::cin);
    unsigned prev=0;
    for(auto mask:t){advance(p,mask,prev);prev=mask;}
    log(p);
    int period=argc>1?atoi(argv[1]):115;
    float price=argc>2?atof(argv[2]):1.75f;
    while(p.ticks<20000&&!p.ended()){
        Tape winner;float best=-1e9;
        for(int offset:{39,37,32,20,6,-26,-38,45,55,80,115}){
            for(int delay:{-1,0,30,65}){
                auto q=p;auto last=prev;Tape test;
                for(int j=0;j<period&&!q.ended();j++){
                    unsigned m=choose(q,last,offset,delay-j);
                    advance(q,m,last);test.push_back(m);last=m;
                }
                float metric=-q.boss.hp+q.hp*price+q.immune*.05f-std::abs(std::abs(q.foot.x-q.boss.x)-37)*.06f;
                if(q.cleared)metric+=10000;
                if(metric>best){best=metric;winner=test;}
            }
        }
        for(auto m:winner){
            auto hp=p.boss.hp;
            advance(p,m,prev);prev=m;t.push_back(m);
            if((hp!=p.boss.hp&&p.boss.hp%240==0)||p.ticks%1500==0){
                log(p);std::cerr<<"boss "<<p.boss.x<<","<<p.boss.y<<" hp="<<p.boss.hp<<" phase="<<int(p.boss.phase())<<"\n";
            }
        }
    }
    log(p);
    if(!p.cleared)return 1;
    write(std::cout,t);
}
