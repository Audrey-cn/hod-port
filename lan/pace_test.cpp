// Deterministic Pace queue check. No network or simulation. Verifies bounded
// capacity, gated/backpressured exact delivery, queue accounting, and single
// application of pressed edges across retry (press, release, press again).
#include "pace.hpp"
#include <iostream>
#include <vector>
using namespace lan24;
namespace {
struct Fake {
    std::vector<native19::Input> applied, seen;
    int rejectLeft=0;
    bool step(native19::Input in){
        seen.push_back(in);
        if(rejectLeft){--rejectLeft;return false;}
        applied.push_back(in);
        return true;
    }
};
bool same(const native19::Input& a,const native19::Input& b){
    return a.x==b.x&&a.y==b.y&&a.down==b.down&&a.pressed==b.pressed;
}
int countPressed(const std::vector<native19::Input>& v,unsigned bit){
    int n=0;for(auto& x:v)if(x.pressed&bit)++n;return n;
}
}
int main(int argc,char** argv){
    bool expect=argc>1&&std::string_view(argv[1])=="expect";
    bool ok=true;
    // A: Calling push past capacity must reject explicitly (bounded queue,
    // never silent growth). Accepted prefix stays exact.
    {
        Pace p;Fake r;std::vector<native19::Input> sent;
        for(int i=0;i<600;++i){
            unsigned edge=(i==100||i==110)?native19::Strike:0u;
            unsigned down=(i==100||i==110)?native19::Strike:0u;
            auto in=native19::unpack(down,edge);
            sent.push_back(in);p.push(in);
        }
        int peak=p.peak;
        size_t beforeDrain=p.samples.size();
        while(!p.samples.empty())if(!p.advance(r))break;
        bool exact=r.applied.size()==beforeDrain;
        for(size_t i=0;i<r.applied.size()&&i<beforeDrain;++i)if(!same(r.applied[i],sent[i]))exact=false;
        int presses=countPressed(r.applied,native19::Strike);
        std::cout<<"A unbounded_call pushed=600 accepted="<<beforeDrain<<" rejected="<<p.rejected
                 <<" peak="<<peak<<" strike_edges="<<presses<<" exact="<<exact<<std::endl;
        ok&=beforeDrain==Pace::capacity&&p.rejected==600-Pace::capacity&&peak==int(Pace::capacity)-1
            &&presses==2&&exact;
    }
    // B: Sustained overload with a gated caller: producer pauses while full,
    // consumer runs at half rate until all 900 samples are delivered. Every
    // sample and each press/release/press edge must survive in order, with
    // peak backlog bounded at capacity-1.
    {
        Pace p;Fake r;std::vector<native19::Input> sent;
        for(int i=0;i<900;++i){
            bool hit=i==400||i==450||i==800||i==850;
            auto in=native19::unpack(hit?native19::Strike:0u,hit?native19::Strike:0u);
            sent.push_back(in);
        }
        size_t next=0;int frames=0;
        while(next<sent.size()||!p.samples.empty()){
            if(!p.full()&&next<sent.size()){
                if(!p.push(sent[next])){ok=false;break;}
                ++next;
            }
            if(!p.samples.empty()&&(next>=sent.size()||frames%2==1))
                if(!p.advance(r))break;
            if(++frames>200000){ok=false;break;}
        }
        bool exact=r.applied.size()==sent.size();
        for(size_t i=0;i<r.applied.size()&&i<sent.size();++i)if(!same(r.applied[i],sent[i]))exact=false;
        int presses=countPressed(r.applied,native19::Strike);
        std::cout<<"B gated_overload pushed="<<next<<" applied="<<r.applied.size()
                 <<" peak="<<p.peak<<" rejected="<<p.rejected
                 <<" strike_edges="<<presses<<" exact="<<exact<<std::endl;
        ok&=exact&&next==sent.size()&&presses==4&&p.rejected==0&&p.peak<=int(Pace::capacity)-1;
    }
    // C: Retry with rejected first sample: edge appears once on the first
    // attempt and not again on retry, preserving single-edged semantics.
    {
        Pace p;Fake r;r.rejectLeft=1;
        p.push(native19::unpack(native19::Strike,native19::Strike));
        ok&=!p.advance(r);
        p.push(native19::unpack(0,0));
        ok&=p.advance(r);ok&=p.advance(r);
        bool good=r.seen.size()==3&&r.applied.size()==2&&
                  countPressed(r.seen,native19::Strike)==1&&countPressed(r.applied,native19::Strike)==0;
        std::cout<<"C retry seen="<<r.seen.size()<<" applied="<<r.applied.size()
                 <<" seen_edges="<<countPressed(r.seen,native19::Strike)
                 <<" retry_edges="<<countPressed(r.applied,native19::Strike)
                 <<" exact="<<good<<std::endl;
        ok&=good;
    }
    for(int hz:{60,90}){
        Pace p;
        int issued=0;
        for(int i=0;i<hz*10;i++){
            int64_t t=1000000000LL+i*1000000000LL/hz;
            for(int call=0;call<12;++call)issued+=p.adaptiveDue(t);
        }
        std::cout<<"adaptive hz="<<hz<<" samples="<<issued<<std::endl;
        if(issued!=600)return 1;
    }
    roster22::Loadout a;a.reset(0);auto b=a;b.setSkillLevel(4);b.cooldown=7;
    if(!b.sameEquipment(a)||b.digest()==a.digest())return 1;
    if(expect&&!ok)return 1;
    return 0;
}
