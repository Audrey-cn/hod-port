#include "effects.hpp"
#include <set>
#include <cassert>
#include <climits>
#include <cstdio>
#include <vector>

using namespace roster22;

static void verify(Loadout g,int slot,std::vector<int>& ids){
    auto first=g;
    auto current=[&](){return slot==0?g.weaponId():slot==1?g.armorId():g.skillId();};
    do{
        assert(ids.size()<1000);
        assert(std::find(ids.begin(),ids.end(),current())==ids.end());
        ids.push_back(current());
        Loadout restored;
        assert(restored.restore(g.hero,g.weaponId(),g.armorId(),g.skillId()));
        assert(restored.digest()==g.digest());
        if(slot==2){
            const int cost=g.cost();
            int mp=cost-1;auto initial=g.digest();
            assert(!g.cast(mp)&&g.digest()==initial&&mp==cost-1);
            if(g.hero==5){mp=100;assert(!g.cast(mp)&&mp==100);}
            else{
                assert(cost>=0&&cost<=100&&g.selected());
                mp=100;
                bool ok=g.commit(mp);
                assert(ok&&mp==100-cost&&g.cooldown>0&&g.digest()!=initial);
                auto now=g.digest();
                assert(!g.commit(mp)&&mp==100-cost&&now==g.digest());
                int delay=g.cooldown;
                assert(delay>0&&delay<=1000);
                for(int step=1;step<=delay;step++){g.tick();assert(g.cooldown==delay-step);}
                g.tick();
                assert(g.cooldown==0&&g.digest()==initial);
            }
        }
        if(!g.cycle(slot,1)){assert(ids.size()==1&&g.digest()==first.digest());break;}
    }while(g.digest()!=first.digest());
    for(int delta:{INT_MIN,-1001,-7,-1,0,1,7,1001,INT_MAX}){
        g=first;
        int n=static_cast<int>(ids.size());
        int target=((delta%n)+n)%n;
        assert(g.cycle(slot,delta)==(target!=0));
        assert(current()==ids[target]);
    }
}
int main(){
    std::set<int> actions;
    Loadout g;
    assert(g.hero==0&&g.damage()==10&&g.incoming(12)==12&&g.reach()==0);
    assert(g.weaponId()==56&&g.weaponSprite()==8&&g.armorId()==753&&g.skillId()==1674);
    const int expected[]={1,2,3,6,7,16,4,8,5,9,10,11};
    std::size_t combinations=0;
    for(int i=0;i<g.size();++i){
        assert(g.reset(i)&&g.hero==i&&heroes[i].id==expected[i]);
        auto original=g.digest();
        auto w=g.weaponId(),a=g.armorId(),s=g.skillId();
        for(int x:{INT_MIN,-1,Loadout::size(),INT_MAX}){
            assert(!g.reset(x)&&!g.restore(x,w,a,s)&&original==g.digest());
            assert(!g.cycle(x,1)&&g.digest()==original);
        }
        assert(!g.restore(i,INT_MAX,a,s)&&!g.restore(i,w,INT_MIN,s)&&!g.restore(i,w,a,0));
        assert(original==g.digest());
        std::vector<int> ids[3];
        for(int slot=0;slot<3;++slot)verify(g,slot,ids[slot]);
        std::printf("hero=%s raw=%d initial=%d/%d/%d MP=%d family=%d selectable=%zu/%zu/%zu\n",
                    heroes[i].name,heroes[i].id,w,a,s,g.cost(),g.skillFamily(),
                    ids[0].size(),ids[1].size(),ids[2].size());
        for(int wid:ids[0])for(int aid:ids[1])for(int sid:ids[2]){
            assert(g.restore(i,wid,aid,sid)&&g.cooldown==0);
            assert(g.damage()>0&&g.reach()>=0&&g.reach()<=32);
            assert(g.incoming(INT_MIN)==0&&g.incoming(INT_MAX)>0);
            assert(g.incoming(12)>0&&g.incoming(12)<=12);
            assert(g.weaponId()==wid&&g.armorId()==aid&&g.skillId()==sid);
            assert(action(g)==sid);
            if(sid>=0)actions.insert(sid);
            ++combinations;
        }
    }
    if(auto f=std::fopen("private/cast.ids","w")){
        for(auto id:actions)std::fprintf(f,"%d\n",id);
        assert(!std::fclose(f));
    }else return 2;
    assert(g.reset(0));
    const auto old=g.digest();
    assert(!g.restore(0,98,753,1674)&&!g.restore(0,56,753,1551));
    assert(g.digest()==old);
    std::printf("validated %zu loadouts, source %llx\n",combinations,
                static_cast<unsigned long long>(contentHash));
}
