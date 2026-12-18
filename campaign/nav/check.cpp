// Production replay only, no pose, health, enemy or frame injection.
#include "../scene.hpp"
#include "../../core/cooperative.hpp"
#include <cassert>
#include <set>
using namespace ch1;
static void boxes(){
    using namespace raid23;
    for(int i=1;i<=10;++i)for(int a=0;a<3*get(i)->forms+(i==9?4:0);++a){
        for(int t=0;t<duration(i,a);++t){
            auto b=hit(i,a,t),body=hurt(i,a,t);
            std::cout<<i<<' '<<a<<' '<<t<<' '<<event(i,a)<<' '
                <<body.x<<' '<<body.y<<' '<<body.w<<' '<<body.h<<' '
                <<b.x<<' '<<b.y<<' '<<b.w<<' '<<b.h<<'\n';
        }
        assert(hit(i,a,duration(i,a)).w==0);
    }
}
static void replay(int i){
    auto p=journey::start(i,false,journey::standard(i));
    std::ifstream f("campaign/tapes/s"+std::to_string(i)+".rle");
    assert(f);
    unsigned last=0;
    int entries=0,low=0,cost=0,puppets=0,slides=0,guards=0;
    std::set<std::pair<int,int>> matched;
    for(unsigned m:read(f)){
        assert(!p.frozen());
        float x=p.foot.x,y=p.foot.y;
        int mp=p.mp,oldSlide=p.slide,serial=p.spells.serial;
        auto priorRoom=room(p);
        advance(p,m,last);last=m;
        assert(!p.paused&&!p.journal&&p.hp>0);
        if(p.fighting()&&!entries){
            entries=p.ticks;
            std::cout<<"s"<<i<<" entry="<<p.ticks<<" hp="<<p.hp<<" mp="<<p.mp<<" room="<<room(p)<<"\n";
        }
        if(i==7){
            assert(p.gear.skillId()==1655);
            if(p.spells.serial>serial){
                assert((m&2048)&&mp-p.mp==10);
                cost+=mp-p.mp;
                std::cout<<"s7 puppet cast="<<p.ticks<<" room="<<priorRoom<<" mp="<<mp<<"->"<<p.mp<<"\n";
            }
            if(std::abs(x-p.foot.x)>12||std::abs(y-p.foot.y)>12){
                if(p.ticks<entries||!entries){
                    ++puppets;
                    assert(priorRoom==room(p)&&room(p)==15);
                    std::cout<<"s7 puppet land="<<p.ticks<<" room="<<room(p)<<" from="<<x<<","<<y<<" to="<<p.foot.x<<","<<p.foot.y<<"\n";
                }
            }
        }
        if(i==10){
            if(p.slide){
                assert(p.slide<=42&&p.anim==22&&p.age+p.slide==42&&p.contactTop()==16&&p.contactHeight()==12);
                if(!oldSlide){assert(m&16);++slides;}
            }
            if(p.foot.y==352&&p.foot.x>=3824&&p.foot.x<=3936){
                ++low;assert(p.slide&&!p.standingClear());
                for(int col=int(p.foot.x)-6;col<int(std::ceil(p.foot.x))+6;++col)
                    for(int row=336;row<352;++row)assert(!p.map.wall(col,row));
            }
            for(auto& a:p.props.list)if(a.kind==stage20::Kind::EnemyLock&&a.start==p.ticks){
                if(a.x==4128)assert(p.raid.dead()||!p.raid.hp);
                else {
                    assert(a.start>1);
                    ++guards;
                    std::cout<<"s10 guard cleared="<<p.ticks<<" x="<<a.x<<" y="<<a.y<<"\n";
                }
            }
            if(p.foot.x>3632&&p.foot.y<280)assert(guards==3);
        }
        if(p.raid.state==raid23::State::Casting){
            int a=p.raid.action,t=p.raid.age;
            if(!raid23::hit(i,a,t).w)continue;
            if(t==raid23::event(i,a))matched.emplace(a,p.ticks);
        }
    }
    assert(p.cleared&&p.raid.dead()&&entries);
    if(i==7)assert(cost==20&&puppets==2);
    if(i==10)assert(low>0&&guards==3);
    std::cout<<"s"<<i<<" full="<<p.ticks<<" first-contact-ticks="<<matched.size()<<" low-tunnel-ticks="<<low<<" slide-inputs="<<slides<<"\n";
}
static void peers(){
    auto create=[](){
        native19::Coop c(journey::start(10,false,journey::standard(10)));
        c.join(0);
        return c;
    };
    auto a=create(),b=create();
    for(int t=0;t<60;++t){
        const unsigned m=t==0?400u:128u;
        std::array<native19::Input,2> control{native19::unpack(0,0),native19::unpack(m,t?0:m)};
        a.advance(control);b.advance(control);
        assert(a.digest()==b.digest());
        assert(!a.player(0).slide);
        if(t==0)assert(a.player(1).slide==42);
        if(t==42)assert(!a.player(1).slide);
    }
    std::cout<<"PASS co-op slide replay, slot isolation and peer digests 60 ticks\n";
}
int main(int argc,char**){
    if(argc>1){boxes();return 0;}
    setenv("STAGE","private/assets",1);
    for(int i=1;i<=10;++i)replay(i);
    peers();
}
