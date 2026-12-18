// Offline controller search. All state comes from loading the two players
// at spawn, and only real paired controls advance it. No placement fixtures.
#include "../core/cooperative.hpp"
#include "../campaign/combat/fight.hpp"
#include <iostream>
using namespace native19;
using ch1::Tape;
namespace {
Tape read(const std::string& path){
    std::ifstream in(path);if(!in)throw std::runtime_error(path);
    return ch1::read(in);
}
struct Run {
    Coop coop;
    Tape tape;
    explicit Run(int stage):coop(campaign::fresh(stage)){
        coop.join(coop.world.gear.hero);
        auto& b=coop.player(1);b.gear=b.preview=coop.world.gear;
        std::array<Input,2> idle{};
        coop.advance(idle);coop.advance(idle);
    }
    auto& play(){return coop.world;}
    unsigned last()const{return tape.empty()?0:tape.back();}
    void press(unsigned m){
        std::array<Input,2> controls{unpack(m,m&~last()),{}};
        coop.advance(controls);tape.push_back(m);
    }
    bool approach(){
        auto& p=play();
        int chest=campaign::gold(p);
        for(int i=0;i<320&&p.hp&&!p.cleared&&p.defeated();++i){
            float dx=p.props.list[chest].x-p.foot.x;
            unsigned down=dx>2?128:dx<-2?64:0;
            if(p.props.nearby==chest&&!(last()&Interact))down|=Interact;
            press(down);
        }
        return p.cleared;
    }
    bool fight(campaign::Plan plan,int wait=0){
        auto& p=play();
        int time=0,record=p.raid.hp;
        for(int i=0;i<6000&&p.hp&&!p.raid.dead();++i){
            unsigned m=plan.hero?campaign::pursuit(p,last(),plan):campaign::closeCombat(p,last(),plan);
            press(i<wait?0:m);
            if(p.raid.hp<record){record=p.raid.hp;time=0;}
            if(++time>500)return false;
        }
        return approach();
    }
    bool rolling(int window){
        auto strategy=campaign::strategy(play().stageIndex);
        int stale=0,start=play().ticks;
        while(play().ticks-start<7200&&play().hp&&!play().raid.dead()){
            Tape best;
            float high=-1e9f;
            Run next=*this;
            for(int dist:{21,26,32,38,44,48,50,53,54,56,58,60,63,71})for(int a=0;a<7;++a){
                auto plan=strategy;plan.distance=dist;plan.evade=a%5;
                plan.headDelay=a%4;plan.charge=28+8*(a%4);
                next=*this;
                auto& q=next.play();
                for(int i=0;i<window&&q.hp&&!q.raid.dead();++i){
                    unsigned b=plan.hero?campaign::pursuit(q,next.last(),plan):campaign::closeCombat(q,next.last(),plan);
                    if(a==5&&i<14)b=0;
                    if(a==6&&i==0)b|=Jump;
                    next.press(b);
                }
                if(!q.hp)continue;
                auto r=q.raid.target();
                float gap=std::abs(q.foot.x-r.x-r.w*.5f);
                float score=-q.raid.hp+q.hp*7+q.immune*.42f-q.stagger*1.1f-
                    std::abs(gap-47)*.14f+(q.raid.dead()?10000:0);
                if(score>high){
                    high=score;
                    best.assign(next.tape.begin()+tape.size(),next.tape.end());
                }
            }
            if(best.empty())return false;
            int hp=play().raid.hp;
            for(auto button:best)press(button);
            if(play().raid.hp==hp){if(++stale>5)return false;}else stale=0;
        }
        return approach();
    }
    bool save(int cut){
        auto& p=play();
        if(!p.cleared||!p.defeated()||p.completion.claimed!=3)return false;
        auto path="tapes/s"+std::to_string(p.stageIndex)+".lan.rle";
        std::ofstream out(path);ch1::write(out,tape);out.close();
        if(!out)throw std::runtime_error(path);
        std::cout<<"s"<<p.stageIndex<<" cut="<<cut<<" ticks="<<p.ticks<<" hp="<<p.hp<<" tape="<<path<<std::endl;
        return true;
    }
};
bool solve(int stage){
    std::string base="../campaign/tapes/s"+std::to_string(stage);
    Tape original=read(base+".rle"),nav=read(base+".nav.rle");
    if(original.size()<nav.size()||!std::equal(nav.begin(),nav.end(),original.begin()))throw std::runtime_error("nav mismatch");
    std::vector<int> cuts{-1};
    for(int i=0;i<int(nav.size())-2;++i)if(nav[i]==0&&nav[i+1]==0&&(!i||nav[i-1]))cuts.push_back(i);
    for(int cut:cuts){
        Run run(stage);
        for(int i=0;i<int(nav.size())&&run.play().hp;++i){
            if(cut>=0&&(i==cut||i==cut+1))continue;
            run.press(nav[i]);
        }
        auto& w=run.play();
        if(!w.hp||!w.raid.inRoom(w.map,w.foot.x,w.foot.y))continue;
        std::cerr<<"s"<<stage<<" cut="<<cut<<" entry="<<w.ticks<<" hp="<<w.hp<<std::endl;
        Run tail=run;
        for(size_t i=nav.size();i<original.size()&&tail.play().hp&&!tail.play().cleared;++i)tail.press(original[i]);
        if(tail.approach()&&tail.save(cut))return true;
        auto plan=campaign::strategy(stage);
        for(int evade:{plan.evade,1,3,0})for(int dist:{plan.distance,50,54,58,35,44,30,20,13,26}){
            auto test=run;auto choice=plan;choice.evade=evade;choice.distance=dist;
            if(test.fight(choice)&&test.save(cut))return true;
        }
        for(int window:{118,76,150,91,172,105}){
            auto test=run;
            if(test.rolling(window)&&test.save(cut))return true;
            std::cerr<<"window="<<window<<" boss="<<test.play().bossHp()<<" own="<<test.play().hp<<std::endl;
        }
        return false;
    }
    return false;
}
}
int main(int argc,char** argv){
    int failed=0;
    for(int i=1;i<argc;++i)if(!solve(std::stoi(argv[i]))){std::cerr<<"failed s"<<argv[i]<<std::endl;++failed;}
    return failed;
}
