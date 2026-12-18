#include "accept.hpp"
#include "../lan/view.hpp"
using namespace check24;
int main()try{
    int ticks=0;
    for(int i=1;i<=10;++i){
        std::ifstream f("campaign/tapes/s"+std::to_string(i)+".rle");
        auto t=ch1::read(f);
        auto g=journey::standard(i);
        auto p=journey::start(i,false,g);
        auto result=run(p,t);
        auto q=journey::start(i,false,g);
        insist(run(q,t)==result,"new game divergence");
        std::cout<<result<<std::endl;ticks+=p.ticks;
        Coop pair(journey::start(i,false,g));pair.join(1);
        for(int j=0;j<90;++j){
            std::array<Input,2> input{unpack(64,j==1?1:0),unpack(128,j==3?2:0)};
            pair.advance(input);
            auto hash=pair.digest();
            for(int k:{1,0}){
                auto pos=pair.player(k).foot.x,other=pair.player(1-k).foot.x;
                {
                    lan24::LocalView v(pair,k,j%3,false,99);
                    insist(v.scene().foot.x==pos&&v.partner().foot.x==other&&v.scene().zoom==j%3,"bad viewport");
                }
                insist(pair.digest()==hash&&pair.world.best==0&&pair.world.zoom==0,"view mutated simulation");
            }
        }
        auto joined=lan24::merged(p.pouch,p.pouch);
        auto id=p.completion.awards[0];
        insist(joined.count(id)==std::min(99,2*p.pouch.count(id)),"merge");
    }
    std::cout<<"pass=10 ticks="<<ticks<<" replay=2 viewChecks=1800"<<std::endl;
}catch(std::exception& ex){std::cerr<<ex.what()<<std::endl;return 1;}
