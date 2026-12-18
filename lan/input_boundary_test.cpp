// Upstream Commands queue regression: no 128 overflow merge and through does
// not collapse press/release/press transitions into a single tick.
#include "../app/runtime.hpp"
#include <iostream>
int main(){
    using namespace native19;
    bool ok=true;
    // A: 200 queued transitions before any drain (P26 ring lost/merged beyond
    // 128). Drain one transition per through call and verify exact order.
    {
        Commands c;
        for(int i=0;i<200;++i)c.push(1000+i,i%2?(Strike):0u,(i==100||i==150)?Strike:0u);
        int edges=0,transitions=0;bool orderOk=true;
        while(c.queued()){
            auto in=c.throughTransition(99999);
            unsigned expect=(transitions%2)?Strike:0u;
            if(in.down!=expect)orderOk=false;
            ++transitions;
            if(in.pressed&Strike)++edges;
        }
        bool good=transitions==200&&edges==2&&orderOk;
        std::cout<<"A overflow200 transitions="<<transitions<<" strike_edges="<<edges
                 <<" order_ok="<<orderOk<<" exact="<<good<<std::endl;
        ok&=good;
    }
    // B: press, release, press with timestamps all before one deadline must
    // yield three distinct through calls and two strike edges.
    {
        Commands c;
        c.push(2000,Strike,Strike);
        c.push(2001,0,0);
        c.push(2002,Strike,Strike);
        auto a=c.throughTransition(2002);auto b=c.throughTransition(2002);auto d=c.throughTransition(2002);
        auto e=c.throughTransition(9999);
        int edges=int((a.pressed&Strike)!=0)+int((b.pressed&Strike)!=0)+int((d.pressed&Strike)!=0);
        bool good=edges==2&&a.down==Strike&&b.down==0&&d.down==Strike&&e.down==Strike&&!c.queued();
        std::cout<<"B merge 1st_down="<<a.down<<"/edge"<<int((a.pressed&Strike)!=0)
                 <<" 2nd_down="<<b.down<<"/edge"<<int((b.pressed&Strike)!=0)
                 <<" 3rd_down="<<d.down<<"/edge"<<int((d.pressed&Strike)!=0)
                 <<" edges="<<edges<<" exact="<<good<<std::endl;
        ok&=good;
    }
    // C: future timestamp is not consumed before its deadline.
    {
        Commands c;c.push(5000,Strike,Strike);
        auto early=c.throughTransition(4000);bool q1=c.queued();
        auto on=c.throughTransition(5000);bool q2=c.queued();
        bool good=q1&&early.down==0&&!q2&&on.down==Strike&&(on.pressed&Strike);
        std::cout<<"C deadline early_queued="<<q1<<" on_time_edge="<<int((on.pressed&Strike)!=0)
                 <<" drained="<<!q2<<" exact="<<good<<std::endl;
        ok&=good;
    }
    return ok?0:1;
}
