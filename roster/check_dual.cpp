#include "../core/dual.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string_view>
#include <vector>
using namespace dual25;

static topology19::Terrain hall(int floorRow=25){
    std::vector<uint8_t> bytes{'*','H','T','*',0,64,0,32,0,0,0,17,0,0,0,1,0};
    for(int j=0;j<32;++j)for(int i=0;i<64;++i){
        bytes.push_back(1);bytes.push_back((!i||i==63||!j||j>=floorRow)?3:0);
    }
    return topology19::Terrain(bytes);
}

// Original object spawn/box rows consumed by roster/check_objects.py.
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
        for(int tick=0;tick<380&&!pool.active.empty();++tick){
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
static void levels(){
    roster22::Loadout gear;
    int hero=-1;
    for(int h=0;h<gear.size();++h){
        assert(gear.reset(h));
        if(gear.restore(h,gear.weaponId(),gear.armorId(),1551)){hero=h;break;}
    }
    assert(hero>=0);
    for(int dir:{-1,1})for(int level=0;level<9;++level){
        auto g=gear;assert(g.restore(hero,g.weaponId(),g.armorId(),1551));
        assert(g.setSkillLevel(level));
        world22::Spells pool;int mp=100,hp=100;
        assert(pool.cast(g,mp,hp,303,dir,500,380));
        std::printf("%d %d %d %d\n",dir,level,int(pool.active.size()),mp);
        for(const auto& s:pool.active)
            std::printf("shot %d %.4f %.4f %.4f %.4f\n",s.lane,s.x-500,s.y-380,s.vx*60,s.vy*60);
    }
}
static void dlctiers(){
    for(int id:{1566,1567,1722}){
        roster22::Loadout base;int hero=-1;
        for(int h=0;h<base.size();++h){
            assert(base.reset(h));
            if(base.restore(h,base.weaponId(),base.armorId(),id)){hero=h;break;}
        }
        assert(hero>=0);
        for(int dir:{-1,1})for(int level=0;level<9;++level){
            auto g=base;assert(g.restore(hero,g.weaponId(),g.armorId(),id));
            assert(g.setSkillLevel(level));
            world22::Spells pool;int mp=100,hp=100;
            assert(pool.cast(g,mp,hp,303,dir,500,380));
            int expect=level>=8?3:level>=4?2:1;
            assert(int(pool.active.size())==expect);
            assert(mp==100-g.cost()&&pool.serial==1);
            std::printf("%d %d %d %d\n",id,dir,level,expect);
            for(int j=0;j<expect;++j){
                const auto& shot=pool.active[j];
                std::printf("shot %d %.4f %.4f %.4f %.4f\n",j,
                    shot.x-500,shot.y-380,shot.vx*60,shot.vy*60);
            }
        }
    }
}

struct Scenario {const char* name;int id,cancelAt,clearAt;bool hold;int maxT;};
struct Trace {
    int stateAt[5]={0,0,0,0,0};bool seen[5]{};
    int stop=-1,dmgEnd=-1,lastPart=-1,peak=0;
    int lock=0,initTtl=0,ctrlStop=0;
};
static Trace runScenario(const topology19::Terrain& map,const Scenario& sc){
    Trace tr;
    world22::Spells pool;int mp=100;
    assert(dual25::cast(pool,sc.id,100,180,-1,2));
    {
        const auto& s=pool.active.front();
        tr.lock=s.lockTicks;tr.initTtl=s.ttl-dual25::releaseTick;tr.ctrlStop=s.ctrlStop;
    }
    int next=0;
    while(!pool.active.empty()&&next<sc.maxT){
        while(!pool.active.empty()&&pool.active.front().age<dual25::releaseTick+next-1)
            pool.step(map,100,180,-1,mp);
        if(pool.active.empty())break;
        if(sc.cancelAt==next)pool.cancelDual();
        if(sc.clearAt==next)for(auto& p:pool.active.front().parts)p.ttl=0;
        pool.step(map,100,180,-1,mp);
        if(pool.active.empty()){tr.stop=next;break;}
        auto& s=pool.active.front();
        if(s.ctrlState>=0&&s.ctrlState<5&&!tr.seen[s.ctrlState]){
            tr.seen[s.ctrlState]=true;tr.stateAt[s.ctrlState]=next;
        }
        if(!s.parts.empty())tr.lastPart=next;
        tr.peak=std::max(tr.peak,int(s.parts.size()));
        if(s.canHit())tr.dmgEnd=next;
        if(sc.hold)for(auto& p:s.parts)p.ttl=1000000;
        if(s.ctrlStop>tr.stop&&tr.stop<0)tr.ctrlStop=s.ctrlStop;
        ++next;
    }
    if(tr.stop<0&&tr.ctrlStop>0&&tr.ctrlStop<sc.maxT&&pool.active.empty())tr.stop=tr.ctrlStop;
    return tr;
}
static void states(){
    const auto map=hall();
    const Scenario list[]={
        {"id0-default",0,-1,-1,false,600},
        {"id0-cancel5",0,5,-1,false,600},
        {"id0-cancel50",0,50,-1,false,600},
        {"id1-default",1,-1,-1,false,400},
        {"id1-cancel30",1,30,-1,false,400},
        {"id1-cancel60",1,60,-1,false,400},
        {"id2-wait",2,-1,-1,false,400},
        {"id2-cancel61",2,61,-1,false,400},
        {"id2-cancel80",2,80,-1,false,400},
        {"id7-default",7,-1,-1,false,400},
        {"id7-hold",7,-1,-1,true,3620},
        {"id7-hold-cancel50",7,50,-1,true,3620},
        {"id7-hold-cancel50-clear100",7,50,100,true,400},
    };
    for(const auto& sc:list){
        auto tr=runScenario(map,sc);
        std::printf("%s id=%d lock=%d initTtl=%d s0=%d s1=%d s2=%d s3=%d s4=%d stop=%d dmgEnd=%d lastPart=%d peak=%d\n",
            sc.name,sc.id,tr.lock,tr.initTtl,
            tr.seen[0]?tr.stateAt[0]:-1,tr.seen[1]?tr.stateAt[1]:-1,
            tr.seen[2]?tr.stateAt[2]:-1,tr.seen[3]?tr.stateAt[3]:-1,
            tr.seen[4]?tr.stateAt[4]:-1,tr.stop,tr.dmgEnd,tr.lastPart,tr.peak);
    }
}

// Per-skill lifecycle summary used by check_lifecycle.py; original key names
// (id ttl first last spawns peak expiry) are retained and extended.
static void lifecycle(){
    const auto map=hall();
    for(int id=0;id<9;++id){
        world22::Spells pool;int mp=100;
        assert(dual25::cast(pool,id,100,180,-1,2));
        int ttl=pool.active.front().ttl-dual25::releaseTick;
        int lock=pool.active.front().lockTicks;
        int first=-1,last=-1,spawns=0,peak=0,maxExpiry=0,stop=-1,dmgEnd=-1;
        for(int tick=0;tick<4000&&!pool.active.empty();++tick){
            const auto& s=pool.active.front();
            int t=s.age-dual25::releaseTick;
            int fresh=0;
            for(const auto& p:s.parts)if(p.variant==0&&p.kind>=0&&p.ttl>0&&p.age==0)++fresh;
            if(fresh){if(first<0)first=t;last=t;spawns+=fresh;}
            peak=std::max(peak,int(s.parts.size()));
            for(const auto& p:s.parts)if(p.kind>=0)maxExpiry=std::max(maxExpiry,t+p.ttl-p.age);
            if(s.canHit())dmgEnd=t;
            pool.step(map,100,180,-1,mp);
            if(pool.active.empty()){stop=t+1;break;}
        }
        if(stop<0)stop=-1;
        std::printf("%d ttl=%d first=%d last=%d spawns=%d peak=%d expiry=%d lock=%d ctrlStop=%d stop=%d dmgEnd=%d\n",
            id,ttl,first,last,spawns,peak,maxExpiry,lock,
            pool.active.empty()?stop:0,stop,dmgEnd);
    }
}

// Runtime stream for roster/check_nine.py.  Per-skill selected tick samples
// include every independent resource frame family and both sides.
static void nine(){
    static const int sample[][12]={
        {0,17,18,30,100,257,258,300,359,-1,-1,-1},
        {0,15,29,30,60,100,150,210,211,222,-1,-1},
        {0,30,60,61,62,99,100,101,219,-1,-1,-1},
        {0,3,15,42,45,100,150,153,191,-1,-1,-1},
        {0,62,75,100,168,210,-1,-1,-1,-1,-1,-1},
        {0,62,75,100,181,182,192,220,240,-1,-1,-1},
        {0,1,15,60,90,179,-1,-1,-1,-1,-1,-1},
        {0,9,39,100,150,207,250,296,-1,-1,-1,-1},
        {1,5,15,19,25,43,50,78,103,-1,-1,-1},
    };
    const auto map=hall();
    for(int id=0;id<9;++id)for(int dir:{-1,1}){
        world22::Spells pool;int mp=100;
        assert(dual25::cast(pool,id,350,440,dir,2));
        const int initialTtl=pool.active.front().ttl-dual25::releaseTick;
        const int initialLock=pool.active.front().lockTicks;
        int next=0,stop=-1,hits=0,total=0;
        while(!pool.active.empty()&&next<400){
            while(!pool.active.empty()&&pool.active.front().age<dual25::releaseTick+next-1)
                pool.step(map,350,440,dir,mp);
            if(pool.active.empty())break;
            if(id==2&&next==100)pool.cancelDual();
            pool.step(map,350,440,dir,mp);
            if(pool.active.empty()){stop=next;break;}
            auto& s=pool.active.front();
            // P27 R4: every-tick visibility/damage/resource-key sync stream.
            {
                int parts=0,ready=0,open=0,sides=0;
                std::vector<int> keys;
                for(const auto& p:s.parts)if(p.live()){
                    ++parts;
                    if(p.damageOpen)++open;
                    if(p.ready()){++ready;sides|=1<<p.variant;}
                    const int key=dual25::resourceKey(id,p);
                    if(key>=0&&std::find(keys.begin(),keys.end(),key)==keys.end())keys.push_back(key);
                }
                std::sort(keys.begin(),keys.end());
                std::printf("FRAME %d %d %d state=%d parts=%d ready=%d open=%d canHit=%d sides=%d keys=",
                            id,dir,next,s.ctrlState,parts,ready,open,int(s.canHit()),sides);
                if(keys.empty())std::printf("-");
                else for(size_t k=0;k<keys.size();++k)std::printf("%s%d",k?",":"",keys[k]);
                std::printf("\n");
            }
            // Resource frames on the selected update ticks.
            for(int k=0;k<12&&sample[id][k]>=0;++k){
                if(sample[id][k]!=next)continue;
                for(const auto& p:s.parts){
                    if(p.kind<0&&id!=4&&id!=5)continue;
                    std::printf("PART %d %d %d %d %d %d %d %d %d %.4f %.4f %.4f %.4f %d %d\n",
                        id,dir,next,p.variant,p.kind,p.index,p.age,
                        dual25::resourceKey(id,p),dual25::resourceFrame(id,p),
                        p.x,p.y,p.rx,p.ry,p.hits,int(p.ready()));
                }
            }
            // One target covering all parts: record hits and damage per hit.
            auto& shots=pool.active;
            (void)shots;
            ++next;
        }
        // separate deterministic hit/damage run on fresh cast (target covers all)
        {
            world22::Spells hitRun;int m=100;
            assert(dual25::cast(hitRun,id,350,440,dir,2));
            int n=0,hitCount=0,dmg=0;
            while(!hitRun.active.empty()&&n<400){
                if(id==2&&n==100)hitRun.cancelDual();
                hitRun.step(map,350,440,dir,m);
                if(hitRun.active.empty())break;
                auto& s=hitRun.active.front();
                if(s.canHit()&&s.testHit([](float,float,float w,float h){return w>0&&h>0;})){
                    int d=s.damage;s.contact(m,100);dmg+=d;++hitCount;
                }
                ++n;
            }
            hits=hitCount;total=dmg;
        }
        std::printf("RUN %d %d stop=%d initTtl=%d lock=%d hits=%d totalDamage=%d\n",
            id,dir,stop,initialTtl,initialLock,hits,total);
    }
    // Terrain-specific id7 strip snap on a stepped floor and destruction.
    {
        const auto stepMap=hall(13);
        world22::Spells pool;int mp=100;
        assert(dual25::cast(pool,7,100,180,1,2));
        int snapped=0,checked=0,found=0,missed=0,stop=-1;
        for(int next=0;next<400&&!pool.active.empty();++next){
            while(!pool.active.empty()&&pool.active.front().age<dual25::releaseTick+next-1)
                pool.step(stepMap,100,180,1,mp);
            if(pool.active.empty())break;
            pool.step(stepMap,100,180,1,mp);
            if(pool.active.empty()){stop=next;break;}
            const auto& s=pool.active.front();
            for(const auto& p:s.parts)if(p.kind>=0&&p.age==0){
                ++checked;
                auto floor=stepMap.floor(int(p.x),int(p.oy)-12,int(p.oy)+38);
                if(floor){++found;if(std::abs(p.y-(*floor-15))<1e-4f)++snapped;}
                else ++missed;
            }
        }
        std::printf("TERRAIN 7 floor=%d checked=%d found=%d snapped=%d missed=%d stop=%d\n",
            208,checked,found,snapped,missed,stop);
        // Every new node with a supporting floor is snapped to floor-15;
        // nodes moving off the map keep their emitter row (no floor).
        assert(found>0&&snapped==found&&missed>0);
    }
}

int main(int argc,char** argv){
    if(argc==2&&std::string_view(argv[1])=="objects"){events();return 0;}
    if(argc==2&&std::string_view(argv[1])=="levels"){levels();return 0;}
    if(argc==2&&std::string_view(argv[1])=="lifecycle"){lifecycle();return 0;}
    if(argc==2&&std::string_view(argv[1])=="dlc"){dlctiers();return 0;}
    if(argc==2&&std::string_view(argv[1])=="states"){states();return 0;}
    if(argc==2&&std::string_view(argv[1])=="nine"){nine();return 0;}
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
        assert(s.lockTicks==programs[id].ticks);
        auto a=dispatch(id,true,roster22::heroes[i].id);
        auto b=dispatch(id,false,roster22::heroes[j].id);
        assert(a.variant==s.lane&&b.variant!=a.variant);
        std::printf("%d %d %d %d %d %d %d %d %d %d %d %d %d\n",roster22::heroes[i].id,roster22::heroes[j].id,id,
            cost(id),duration(id),s.damage,s.repeat,s.nextHit,a.category,a.variant,b.variant,a.mode,a.cue);
        int mp=0,hp=10,hits=0,peak=0;
        for(int t=0;t<600&&!pool.active.empty();++t){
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
            if(id==2&&t==80)pool.cancelDual();
            if(shot.canHit()){
                assert(shot.testHit([](float,float,float w,float h){return w>0&&h>0;}));
                const int k=shot.partIndex;
                auto previous=shot.parts;
                assert(shot.hitKey()<0);
                shot.contact(hp,100);
                ++hits;
                if(k>=0&&k<int(shot.parts.size())){
                    assert(!shot.parts[k].ready());
                    for(int n=0;n<int(shot.parts.size());++n){
                        assert(shot.parts[n].hits==previous[n].hits-(n==k));
                    }
                }
            }
            pool.step(map,100,200,1,mp);
        }
        assert(peak>=2&&hits>0);
        assert(pool.active.empty()&&mp==0&&hp==10);
    }
    // sub_8254B7F0 writes +532=1 to its four children at tick 181; children
    // shrink along the original field480 curves to the tick241 endpoint.
    {
        assert(std::abs(hammerShrink(181,0)-1.f)<1e-6f);
        assert(std::abs(hammerShrink(182,0)-1.0f)<1e-5f);
        assert(std::abs(hammerShrink(192,0)-0.0f)<1e-5f);
        assert(std::abs(hammerShrink(182,1)-59.f/60.f)<1e-5f);
        assert(std::abs(hammerShrink(240,1)-1.f/60.f)<1e-5f);
        assert(std::abs(hammerShrink(241,1)-0.0f)<1e-5f);
        world22::Spells pool;int mp=100;
        assert(cast(pool,5,100,180,-1,2));
        assert(pool.active.front().ttl==releaseTick+241);
        for(int step=0;step<releaseTick+hammerEndTick;++step)
            pool.step(map,100,180,-1,mp);
        auto& s=pool.active.front();
        assert(!s.parts.empty());
        for(const auto& p:s.parts)if(p.kind>=0)assert(p.hits==0&&!p.ready());
        assert(!s.canHit());
        float before[4]={};
        for(const auto& p:s.parts)if(p.kind>=0&&p.index<4){assert(p.rx>0);before[p.index]=p.rx;}
        for(int step=0;step<10;++step)pool.step(map,100,180,-1,mp);
        {
            const auto& later=pool.active.front();
            for(const auto& p:later.parts)if(p.kind>=0&&p.index<4&&p.index)
                assert(p.rx<=before[p.index]+1e-5f);
        }
        // children 1..3 live until the parent endpoint t241, child0 stays zero
        while(!pool.active.empty()&&pool.active.front().age-releaseTick<240)
            pool.step(map,100,180,-1,mp);
        if(!pool.active.empty()){
            const auto& end=pool.active.front();
            assert(end.age-releaseTick==240);
            int live=0;
            for(const auto& p:end.parts)if(p.kind>=0&&p.index>0){assert(p.live()&&p.rx>0);++live;}
            assert(live==6); // three rays per side
        }
        pool.step(map,100,180,-1,mp);
        assert(pool.active.empty());
    }
    assert(mask==511);
    // Per-skill contract matrix: original UNON power/interval/hits, separate
    // action lock and controller stop ticks.
    {
        constexpr int dmg[9]={45,130,130,16,50,50,40,40,80};
        constexpr int interval[9]={18,50,50,1,20,20,12,30,9};
        constexpr int hits[9]={12,4,4,45,8,8,15,10,3};
        constexpr int stop[9]={360,223,indefiniteTicks,192,211,241,180,clockFallbackTicks,104};
        for(int id=0;id<9;++id){
            assert(programs[id].power==dmg[id]&&programs[id].interval==interval[id]);
            world22::Spells pool;
            assert(cast(pool,id,100,180,-1,2));
            const auto& s=pool.active.front();
            assert(s.damage==dmg[id]&&s.repeat==interval[id]&&s.bounces==hits[id]);
            assert(s.lockTicks==programs[id].ticks);
            assert(s.ttl-releaseTick==stop[id]);
            if(id==3)assert(s.ctrlStop==153);
            assert(s.action()>0);
        }
    }
    world22::Spells pool;
    assert(!cast(pool,-1,0,0,1)&&!cast(pool,9,0,0,1)&&!cast(pool,0,0,0,0));
    assert(!cast(pool,0,std::numeric_limits<float>::quiet_NaN(),0,1));
    assert(pool.serial==0&&pool.active.empty());
    for(int i=0;i<8;++i)assert(cast(pool,i,0,0,-1));
    assert(!cast(pool,8,0,0,-1)&&pool.active.size()==8&&pool.serial==8);
    // Cancel API: id2 waits without cancel, then fades 120 frames and stops.
    {
        world22::Spells p2;int mp=100;
        assert(cast(p2,2,100,180,1,2));
        for(int i=0;i<releaseTick+300;++i)p2.step(map,100,180,1,mp);
        assert(p2.active.size()==1&&p2.active.front().canHit());
        assert(p2.cancelDual(p2.active.front().serial));
        for(int i=0;i<130;++i)p2.step(map,100,180,1,mp);
        assert(p2.active.empty());
    }
    // Left/right coverage and narrow-phase probes.
    for(int id=0;id<9;++id)for(int facing:{-1,1}){
        world22::Spells p;int mp=100;
        assert(cast(p,id,350,440,facing)); // lane=1, variant=1-dir fallback
        bool left=false,right=false;int n=0;
        while(!p.active.empty()&&n<600){
            auto& s=p.active.front();
            for(const auto& b:s.parts)if(b.ready()){
                if(b.variant==0)left=true;else right=true;
            }
            if(id==2&&n==80)p.cancelDual();
            p.step(map,350,440,facing,mp);++n;
        }
        assert(left&&right);
    }
    return 0;
}
