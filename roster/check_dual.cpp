#include "../core/dual.hpp"
#include <cassert>
#include <cstdio>
#include <string_view>
#include <limits>

static topology19::Terrain hall(){
    std::vector<uint8_t> bytes{'*','H','T','*',0,64,0,32,0,0,0,17,0,0,0,1,0};
    for(int j=0;j<32;++j)for(int i=0;i<64;++i){
        bytes.push_back(1);bytes.push_back((!i||i==63||!j||j>=25)?3:0);
    }
    return topology19::Terrain(bytes);
}
static void events(){
    const auto map=hall();
    for(int dir:{-1,1}){
        world22::Spells pool;
        roster22::Loadout gear;
        assert(gear.reset(2));
        int mp=100,hp=100;
        assert(pool.cast(gear,mp,hp,300,dir,100,200));
        assert(pool.active.size()==1);
        auto& s=pool.active.front();
        assert(s.effect==1551);
        std::printf("9 0 0 0 0 %f %f 0 0 %f %f\n",s.x,s.y,s.vx,s.vy);
    }
    for(int id=0;id<9;++id){
        world22::Spells pool;
        assert(dual25::cast(pool,id,100,180,-1,2));
        int mp=0;
        for(int tick=0;tick<360&&!pool.active.empty();++tick){
            auto& a=pool.active.front();
            int t=a.age-dual25::releaseTick;
            for(const auto& p:a.parts){
                if(p.variant||p.kind<0)continue;
                if(p.age&&!(id==2||(id==1&&p.age==30))&&!(id==5&&p.age==15))continue;
                std::printf("%d %d %d %d %d %.7f %.7f %.7f %.7f %.7f %.7f\n",
                    id,t,p.kind,p.index,p.age,p.x,p.y,p.rx,p.ry,p.vx,p.vy);
            }
            pool.step(map,100,180,-1,mp);
        }
    }
}
int main(int argc,char** argv){
    if(argc==2&&std::string_view(argv[1])=="objects"){events();return 0;}
    if(argc>1){
        roster22::Loadout gear;
        assert(gear.reset(3)&&gear.restore(3,gear.weaponId(),gear.armorId(),2066));
        for(int d:{1,-1}){
            auto g=gear;
            world22::Spells pool;
            int mp=100,hp=100;
            assert(pool.cast(g,mp,hp,303,d,500,380));
            assert(pool.active.size()==2&&mp==88&&pool.serial==1);
            for(auto& shot:pool.active)
                std::printf("%d %d %.8f %.8f %.8f %.8f %.8f\n",d,shot.lane,
                    shot.x,shot.y,shot.vx*60,shot.vy*60,shot.ttl/60.);
        }
        return 0;
    }
    using namespace dual25;
    const auto map=hall();
    int mask=0;
    assert(select(-1,0)==-1&&select(0,12)==-1);
    for(int i=0;i<12;i++)for(int j=0;j<12;j++){
        int id=select(i,j);
        assert(valid(id));
        mask|=1<<id;
        world22::Spells pool;
        assert(cast(pool,id,100,200,1,i));
        assert(pool.active.size()==1&&pool.serial==1);
        const auto s=pool.active.front();
        assert(s.family==9&&s.phase==id&&s.repeat>0&&s.damage>0&&s.action()>0);
        auto a=dispatch(id,true,roster22::heroes[i].id);
        auto b=dispatch(id,false,roster22::heroes[j].id);
        assert(a.variant==s.lane&&b.variant!=a.variant);
        std::printf("%d %d %d %d %d %d %d %d %d %d %d %d %d\n",roster22::heroes[i].id,roster22::heroes[j].id,id,
            cost(id),duration(id),s.damage,s.repeat,s.nextHit,a.category,a.variant,b.variant,a.mode,a.cue);
        int mp=0,hp=10,hits=0,peak=0;
        for(int t=0;t<s.ttl;++t){
            assert(pool.active.size()==1);
            auto& shot=pool.active.front();
            assert(shot.age==t&&shot.width()>0&&shot.height()>0);
            if(t<releaseTick)assert(!shot.canHit()&&shot.parts.empty());
            if(t==releaseTick)assert(shot.pieces()>0);
            for(auto& p:shot.parts){
                assert(p.live()&&std::isfinite(p.x)&&std::isfinite(p.y));
                assert(p.rx>=0&&p.ry>=0&&p.index<64&&p.index>=0);
            }
            peak=std::max(peak,shot.pieces());
            if(shot.canHit()){
                assert(shot.testHit([](float,float,float w,float h){return w>0&&h>0;}));
                const int k=shot.partIndex;
                auto previous=shot.parts;
                assert(shot.hitKey()<0);
                shot.contact(hp,100);
                ++hits;
                assert(!shot.parts[k].ready());
                for(int n=0;n<int(shot.parts.size());++n){
                    assert(shot.parts[n].hits==previous[n].hits-(n==k));
                    if(n!=k)assert(shot.parts[n].nextHit==previous[n].nextHit);
                }
            }
            pool.step(map,100,200,1,mp);
        }
        assert(peak>=2&&hits>0);
        assert(pool.active.empty()&&mp==0&&hp==10);
    }
    assert(mask==511);
    world22::Spells pool;
    assert(!cast(pool,-1,0,0,1)&&!cast(pool,9,0,0,1)&&!cast(pool,0,0,0,0));
    assert(!cast(pool,0,std::numeric_limits<float>::quiet_NaN(),0,1));
    assert(pool.serial==0&&pool.active.empty());
    for(int i=0;i<8;++i)assert(cast(pool,i,0,0,-1));
    assert(!cast(pool,8,0,0,-1)&&pool.active.size()==8&&pool.serial==8);
}
