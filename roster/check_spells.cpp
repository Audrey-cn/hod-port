#include "../core/spells.hpp"
#include <cassert>
#include <bit>
#include <iostream>
#include <set>
#include <tuple>

using world22::Spells;
using roster22::Loadout;
using roster22::Pattern;
using topology19::Terrain;

static Terrain hall(){
    std::vector<uint8_t> bytes{'*','H','T','*',0,64,0,32,0,0,0,17,0,0,0,1,0};
    for(int j=0;j<32;++j)for(int i=0;i<64;++i){
        bytes.push_back(1);
        bytes.push_back((!i||i==63||!j||j>=25)?3:0);
    }
    return Terrain(bytes);
}
static auto skill(int id,int level=0){
    Loadout g;
    for(int h=0;h<g.size();++h){
        assert(g.reset(h));
        if(g.restore(h,g.weaponId(),g.armorId(),id)){
            assert(g.setSkillLevel(level));
            return g;
        }
    }
    assert(false);return g;
}
struct Trace {
    uint64_t h=0;
    void add(uint32_t n){h=roster22::mix(h,n);}
    void real(float f){add(std::bit_cast<uint32_t>(f));}
    uint64_t read(const Spells& spells){
        h=0;add(spells.serial);spells.captureExtra(*this);
        for(auto& s:spells.active){
            for(int n:{s.serial,s.family,s.effect,s.dir,s.damage,s.age,s.ttl})add(n);
            real(s.x);real(s.y);real(s.vx);real(s.vy);
        }
        return h;
    }
};
struct Trial {
    Spells shots;
    int mp=100,hp=145;
    Loadout gear;
    topology19::Body body{500,400};
    int dir;
    explicit Trial(int id,int face=1,int level=0):gear(skill(id,level)),dir(face){
        auto failedMp=gear.selected()->metered()?0:gear.cost()-1;
        auto expected=failedMp;auto initial=gear.digest();
        assert(!shots.cast(gear,failedMp,hp,303,dir,500,380));
        assert(!shots.serial&&failedMp==expected&&gear.digest()==initial&&hp==145);
        assert(shots.cast(gear,mp,hp,303,dir,500,380));
        shots.settle(gear,mp);
        assert(shots.serial==1&&gear.cooldown>=1);
        assert(mp*60+shots.manaFraction==6000-gear.cost()*(gear.selected()->metered()?1:60));
    }
    void step(const Terrain& map,int n=1){
        for(int j=0;j<n;++j){
            gear.tick();shots.step(map,body.x,body.y-20,dir,mp);shots.relocate(map,body);
            shots.settle(gear,mp);
        }
    }
    auto& first(){assert(!shots.active.empty());return shots.active.front();}
};
static void verifyChannels(const Terrain& map){
    std::set<int> seen;
    for(auto& k:roster22::skills)if(k.metered()){
        seen.insert(k.id);
        assert(k.sustain()&&(k.cost==2||k.cost==3));
        auto a=Trial(k.id);
        auto value=[&](){return a.mp*60+a.shots.manaFraction;};
        Trace trace;
        auto copy=a.shots;
        ++copy.manaFraction;
        assert(trace.read(copy)!=trace.read(a.shots));
        for(int i=1;i<=60;++i){
            assert(value()==6000-i*k.cost);
            if(i<60)a.step(map);
        }
        assert(a.mp==100-k.cost&&a.shots.manaFraction==0);
        a.step(map,3);
        int before=value();
        a.gear.tick();
        a.shots.step(map,500,380,1,a.mp);
        assert(!a.shots.cast(a.gear,a.mp,a.hp,303,1,500,380));
        a.shots.settle(a.gear,a.mp);
        assert(value()==before&&a.first().ttl==0);
        a.step(map);
        assert(a.shots.active.empty());
        // Toggle again. Carry the fractional part across the release.
        assert(a.shots.cast(a.gear,a.mp,a.hp,303,1,500,380));
        a.shots.settle(a.gear,a.mp);
        assert(value()==before-k.cost);
        assert(a.gear.reset(0));
        a.step(map);
        assert(value()==before-k.cost&&!a.first().ttl);
        a.step(map);
        assert(a.shots.active.empty());
        auto load=skill(k.id);
        Spells s;int mp=1,hp=100;
        assert(s.cast(load,mp,hp,303,1,500,380));
        for(int i=1;i<=60/k.cost;++i){
            s.settle(load,mp);
            assert(s.active.front().ttl&&mp*60+s.manaFraction==60-i*k.cost);
            load.tick();s.step(map,500,380,1,mp);
        }
        s.settle(load,mp);
        assert(!s.active.front().ttl&&!s.manaFraction&&mp==0);
        assert(!s.cast(load,mp,hp,303,1,500,380));
        a.mp=100;a.step(map);assert(!a.shots.manaFraction);
    }
    assert(seen==std::set<int>({1653,1656,1669,1684,1688,1692,1694,1708,1713,1715,1717,1723,1729}));
    std::cout<<"13 continuous soul rates, start, release, recast, depletion, equip change and digest PASS\n";
}
int main(){
    Terrain map=hall();
    assert(map.valid()&&map.floor(512,360,420)==400);
    verifyChannels(map);
    std::set<Pattern> programs;
    int all=0;
    Trace t;
    for(auto& s:roster22::skills){
        if(s.pattern==Pattern::Unbound)continue;
        programs.insert(s.pattern);++all;
        for(int dir:{1,-1}){
            Trial a(s.id,dir);
            auto b=a;
            auto before=t.read(a.shots);
            ++b.first().phase;assert(t.read(b.shots)!=before);--b.first().phase;
            for(int frame=0;frame<240;++frame){
                for(auto ptr:{&a,&b}){
                    if(ptr->shots.seeking())ptr->shots.target(525,320);
                    ptr->step(map);
                    assert(ptr->mp>=0&&ptr->mp<=100&&ptr->hp>0&&ptr->hp<=303);
                    assert(ptr->shots.active.size()<=8);
                    for(auto& q:ptr->shots.active){
                        assert(q.effect==s.id&&q.width()>0&&q.height()>0&&q.hitKey()<0);
                        assert(std::isfinite(q.x+q.y+q.vx+q.vy));
                        assert(q.action()==s.id||(q.action()>=3001&&q.action()<=3004));
                    }
                }
                assert(t.read(a.shots)==t.read(b.shots)&&a.mp==b.mp&&a.hp==b.hp);
            }
        }
    }
    assert(all==141&&programs.size()==36);
    Trial knife(1567),axe(1566),cross(1564),spear(1563);
    assert(knife.first().vx==5&&axe.first().vy==-5.5f&&axe.first().vx==1);
    assert(spear.first().vx==350.f/60&&spear.first().vy==-100.f/60);
    spear.step(map);assert(std::abs(spear.first().vy+100.f/60-640.f/3600)<.00001f);
    cross.step(map,18);assert(cross.first().x==536);
    cross.step(map,36);assert(cross.first().vx==-2);
    cross.step(map,24);assert(cross.shots.active.empty());
    Trial grenade(1562);
    grenade.step(map,59);assert(!grenade.first().canHit());
    grenade.step(map);assert(grenade.first().action()==3002&&grenade.first().canHit());
    Trial water(1553);
    water.step(map,32);assert(water.first().action()==3001&&water.first().canHit());
    Trial healing(1863);assert(healing.hp==175&&healing.mp==50&&!healing.first().canHit());
    Trial shield(2214);assert(shield.shots.block()&&!shield.shots.block()&&shield.mp==100);
    Trial channel(1687);assert(channel.shots.block());channel.step(map,10);
    assert(channel.mp==60&&channel.shots.block());channel.step(map,40);assert(!channel.shots.block());
    Trial floating(1698);assert(floating.shots.hovering());floating.step(map,10);
    assert(!floating.shots.cast(floating.gear,floating.mp,floating.hp,303,1,500,380));
    assert(!floating.shots.hovering());
    Trial puppet(1655);puppet.step(map,58);assert(puppet.body.x>535&&puppet.body.y==400);
    Trial drain(1855);drain.first().contact(drain.hp,303);assert(drain.hp==154&&!drain.first().canHit());
    Trial spirits(1854),fan(1879);
    assert(spirits.shots.active.size()==4&&fan.shots.active.size()==3);
    fan.step(map);assert(fan.first().y<fan.shots.active.back().y);
    Trial tracker(2163);tracker.shots.target(548,308);tracker.step(map);assert(tracker.first().vy<0);
    map.block({528,336,544,400},true);
    // P27 shared-emitter upgrade tiers. Layouts and thresholds come from
    // original sub_8252B158/sub_8252B578 byte158 and DLC field516.
    auto knifeAt=[&](int level,int dir){
        Trial t(1551,dir,level);
        t.shots.settle(t.gear,t.mp);
        return t;
    };
    for(int level=0;level<9;++level)for(int dir:{1,-1}){
        auto t=knifeAt(level,dir);
        int expect=level>=8?3:level>=4?2:1;
        assert(int(t.shots.active.size())==expect);
        assert(t.mp==100-t.gear.cost()&&t.shots.serial==1);
        int dx[3],dy[3];
        if(level<4){dx[0]=14;dy[0]=-10;}
        else if(level<8){dx[0]=15;dy[0]=-12;dx[1]=13;dy[1]=-8;}
        else{dx[0]=14;dy[0]=-10;dx[1]=16;dy[1]=-14;dx[2]=12;dy[2]=-6;}
        for(int j=0;j<expect;j++){
            auto& s=t.shots.active[j];
            assert(s.effect==1551&&s.dir==dir&&s.vx==10.f*dir&&s.vy==0);
            assert(s.x==500.f+dir*dx[j]&&s.y==380.f+dy[j]);
            assert(s.lane==j&&s.hitKey()<0);
        }
        for(int a=0;a<expect;++a)for(int b=a+1;b<expect;++b)
            assert(t.shots.active[a].hitKey()!=t.shots.active[b].hitKey());
    }
    assert(knifeAt(0,1).gear.digest()!=knifeAt(4,1).gear.digest());
    // DLC sibling request tables (SubFCaxe/SubFCknife/SoulFCbone). The main
    // shot is field644=0; levels 4..7 and 8 request sibling indexes 1 and 2.
    // Original module probes give the per-index offset/velocity rows below.
    for(int id:{1566,1567,1722})for(int level=0;level<9;++level)for(int dir:{-1,1}){
        Trial t(id,dir,level);
        const int expect=level>=8?3:level>=4?2:1;
        assert(int(t.shots.active.size())==expect);
        assert(t.mp==100-t.gear.cost()&&t.shots.serial==1);
        for(int j=0;j<expect;++j){
            auto& s=t.shots.active[j];
            assert(s.effect==id&&s.dir==dir&&s.lane==j&&s.hitKey()<0);
            float dx=0,dy=0,vx=0,vy=0;
            if(id==1566){
                constexpr float p[][2]={{60,-330},{100,-310},{140,-290}};
                vx=p[j][0]*dir;vy=p[j][1];
            }else if(id==1722){
                constexpr float p[][2]={{60,-330},{80,-330},{100,-330}};
                vx=p[j][0]*dir;vy=p[j][1];
            }else{
                constexpr float xo[]={0,-4,-12},yo[]={-4,0,4};
                dx=dir*(8.f+xo[j]);dy=-4.f+yo[j];
                vx=300.f*dir;vy=0;
            }
            assert(s.x==500.f+dx&&s.y==380.f+dy);
            assert(std::abs(s.vx*60-vx)<1e-4&&std::abs(s.vy*60-vy)<1e-4);
        }
        for(int a=0;a<expect;++a)for(int b=a+1;b<expect;++b)
            assert(t.shots.active[a].hitKey()!=t.shots.active[b].hitKey());
    }
    for(int id:{1551,1566,1567,1722}){
        Trial t(id,1,8);
        t.shots.active.clear();t.gear.cooldown=0;t.mp=100;
        for(int n=0;n<6;++n){
            world22::Spell s;assert(t.shots.room());
            s.effect=id;s.ttl=30;s.x=10*n;s.y=10;s.damage=1;s.serial=900+n;
            t.shots.active.push_back(s);
        }
        // 6 existing + 3 required exceeds 8: reject without charging MP.
        int mp=t.mp,serial=t.shots.serial;
        assert(!t.shots.cast(t.gear,mp,t.hp,303,1,500,380));
        assert(mp==t.mp&&t.shots.serial==serial);
    }
    {
        Trial t(1551,1,4);
        t.shots.active.clear();t.gear.cooldown=0;t.mp=100;
        for(int n=0;n<7;++n){
            world22::Spell s;assert(t.shots.room());
            s.effect=1551;s.ttl=30;s.x=10*n;s.y=10;s.damage=1;s.serial=900+n;
            t.shots.active.push_back(s);
        }
        // 7 existing + 2 required exceeds 8: reject without charging MP.
        int mp=t.mp,serial=t.shots.serial;
        assert(!t.shots.cast(t.gear,mp,t.hp,303,1,500,380));
        assert(mp==t.mp&&t.shots.serial==serial);
    }
    Trial bolt(1555),beam(1867);
    bolt.step(map,6);assert(bolt.first().vx<0);
    beam.step(map,12);assert(beam.first().width()<29);
    std::cout<<all<<" active skills in "<<programs.size()<<" patterns, mirrored 240-step replay parity, guard, heal, drain, tracking, grenade, wall bounce, FC flight PASS\n";
}
