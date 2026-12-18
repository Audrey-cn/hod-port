#include "encounter.hpp"
#include "../cast/cast.hpp"
#include "../base/stage.hpp"
#include <bit>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {
using namespace raid23;
using topology19::Terrain;
using Point=stage18::Point;
struct World {const char* key;int w,h,rooms;bool far;std::uint64_t digest;};
constexpr World worlds[]={
#include "../private/worlds.inc"
};
static_assert(std::size(worlds)==11);
int stage,cycles,casts,bolts,forms;
#define VERIFY(condition) do {if(!(condition))throw std::runtime_error(\
    std::string("line ")+std::to_string(__LINE__)+" " #condition);}while(false)
std::vector<std::uint8_t> load(std::string file){
    std::ifstream src(file,std::ios::binary);
    if(!src)throw std::runtime_error("missing "+file);
    return {std::istreambuf_iterator<char>(src),{}};
}
struct Snapshot {
    std::vector<std::uint32_t> words;
    void add(int x){words.push_back(std::uint32_t(x));}
    void real(float x){words.push_back(std::bit_cast<std::uint32_t>(x));}
};
auto snapshot(const Encounter& e){
    Snapshot s;
    e.capture(s);
    return s.words;
}
int count(const Encounter& e){
    return std::count_if(e.shots.begin(),e.shots.end(),[](auto b){return b.life>0;});
}
void outside(Encounter& e,const Terrain& map,Point out){
    VERIFY(!e.inRoom(map,out.x,out.y));
    auto stable=snapshot(e);
    for(int j=0;j<210;++j)e.tick(map,out.x,out.y);
    VERIFY(stable==snapshot(e));
}
std::vector<Point> standing(const Terrain& map,int room){
    auto bounds=map.bounds(room);
    VERIFY(bounds.has_value());
    std::vector<Point> points;
    for(int x=bounds->left+8;x<bounds->right-7;x+=8){
        for(int y=bounds->top+32;y<=bounds->bottom;y+=8){
            auto f=map.floor(x,y-7,y);
            if(!f || map.room(x,*f-10)!=room)continue;
            bool clear=true;
            for(int dx:{-6,0,6})for(int dy:{1,10,21,32})
                clear&=!map.solid(x+dx,*f-dy);
            if(clear)points.push_back({x,*f});
        }
    }
    return points;
}
Point outsidePoint(const Terrain& map,const Encounter& e){
    for(auto room:map.neighbors(e.room)){
        if(room!=e.room){
            auto points=standing(map,room);
            if(!points.empty())return points[points.size()/2];
        }
    }
    for(int i=1;i<=worlds[stage].rooms;++i)if(i!=e.room && map.bounds(i)){
        auto points=standing(map,i);
        if(!points.empty())return points[0];
    }
    throw std::runtime_error("no outside position");
}
Point standNear(const std::vector<Point>& points,const Encounter& e){
    auto score=[&](Point p){
        return std::abs(float(p.x)-e.x-160*e.dir)+.5f*std::abs(float(p.y)-e.y);
    };
    return *std::min_element(points.begin(),points.end(),[&](Point a,Point b){return score(a)<score(b);});
}
namespace melee {
struct CollisionStep {int end,x,y,w,h;};
#include "../private/combat.inc"
cast22::Blade blade(int hero,int action,int time,bool secondary){
    if(hero)return (secondary?cast22::blade2:cast22::blade)(hero,action,time);
    if(!secondary)for(auto b:weapon)if(time<b.end)return {b.x,b.y,b.w,b.h};
    return {};
}
// Probe a crouching strike, a standing strike, an immediate jump strike and a delayed jump
// strike from real supported points. This is a local reachability test,
// not a traversal test. It excludes boosts, ranged skills and extra reach.
int reach(const Encounter& initial,const Terrain& map,const std::vector<Point>& points){
    std::array<bool,cast22::count> reached{};
    int count=0;
    for(auto p:points){
        if(std::abs(p.x-initial.x)>190 || std::abs(p.y-initial.y)>220)continue;
        for(int wait=-2;wait<=40;++wait){
            Encounter e=initial;
            topology19::Body body{float(p.x),float(p.y),0,wait<0?0.f:-5.5f};
            int action=wait==-2?116:wait<0?114:118;
            for(int j=0;j<55;++j){
                if(wait>=0){
                    map.move(body,0,body.vy,6,36);
                    body.vy=std::min(6.5f,body.vy+.235f);
                    if(body.grounded)break;
                }
                if(!e.inRoom(map,body.x,body.y))break;
                e.tick(map,body.x,body.y);
                int t=j-std::max(0,wait);
                if(t<0)continue;
                for(int i=0;i<cast22::count;++i){
                    if(reached[i] || t>=cast22::duration(i,action))continue;
                    for(bool other:{false,true}){
                        auto b=blade(i,action,t,other);
                        if(!i&&action==116)b.y+=16;
                        if(!b.w)continue;
                        Rect strike{body.x+(body.x<e.x?b.x:-b.x-b.w),body.y+b.y,float(b.w),float(b.h)};
                        if(strike.overlaps(e.target())||strike.overlaps(e.limb())){
                            auto trial=e;
                            VERIFY(trial.damage(strike,1,0,100));
                            VERIFY(!trial.damage(strike,1,0,100));
                            VERIFY(trial.hp==e.hp-1);
                            reached[i]=true;
                            ++count;
                            break;
                        }
                    }
                }
                if(count==cast22::count)return count;
            }
        }
    }
    for(int k=0;k<cast22::count;++k)if(!reached[k])std::cout<<" missHero"<<k;
    return count;
}
}
// Independently verify the stationary normal pose. The airborne attack
// can start at any earlier tick of a single jump, or after the second
// jump near the apex. Check both roots so attacks never predate a jump.
void idleReach(const Encounter& e,const Terrain& map,const std::vector<Point>& points){
    VERIFY(e.state==State::Waiting && (e.dragon()?e.action==100:e.action%3==0));
    std::array<int,cast22::count> jumps{};
    int high=0;
    std::array<bool,cast22::count> floorReach{};
    for(auto p:points){
        if(std::abs(p.x-e.x)>96 || std::abs(p.y-e.y)>180)continue;
        for(int hero=0;hero<cast22::count;++hero){
            if(floorReach[hero])continue;
            for(int action:{114,116}){
                for(int t=0;t<cast22::duration(hero,action);++t){
                    for(bool other:{false,true}){
                        auto r=melee::blade(hero,action,t,other);
                        if(!r.w)continue;
                        if(!hero && action==116)r.y+=16;
                        Rect strike{float(p.x+(p.x<e.x?r.x:-r.x-r.w)),float(p.y+r.y),float(r.w),float(r.h)};
                        if(strike.overlaps(e.target())||strike.overlaps(e.limb()))floorReach[hero]=true;
                    }
                }
            }
        }
    }
    for(int n=1;n<=2;++n){
        for(auto p:points){
            if(std::abs(p.x-e.x)>96 || std::abs(p.y-e.y)>180)continue;
            topology19::Body b{float(p.x),float(p.y),0,-5.5f};
            for(int j=0;j<80;++j){
                int start=n==2?24:0;
                if(n==2 && j==start)b.vy=-5.5f;
                map.move(b,0,b.vy,6,36);
                b.vy=std::min(6.5f,b.vy+.235f);
                if(b.grounded||!e.inRoom(map,b.x,b.y))break;
                if(j<start)continue;
                high=std::max(high,int(std::lround(p.y-b.y)));
                for(int hero=0;hero<cast22::count;++hero){
                    if(jumps[hero])continue;
                    int duration=cast22::duration(hero,118);
                    for(int t=0;t<=j-start && t<duration && !jumps[hero];++t){
                        for(bool other:{false,true}){
                            auto r=melee::blade(hero,118,t,other);
                            if(!r.w)continue;
                            Rect attack{b.x+(b.x<e.x?r.x:-r.x-r.w),b.y+r.y,float(r.w),float(r.h)};
                            if(attack.overlaps(e.target())||attack.overlaps(e.limb())){
                                jumps[hero]=n;
                                break;
                            }
                        }
                    }
                }
            }
        }
    }
    std::cout<<" floor="<<std::count(floorReach.begin(),floorReach.end(),true)<<" idle="<<std::count(jumps.begin(),jumps.end(),1)<<"+"<<std::count(jumps.begin(),jumps.end(),2)
             <<" jump="<<high;
    for(int hero=0;hero<cast22::count;++hero){
        if(!jumps[hero])std::cout<<" groundedOnly="<<hero;
        VERIFY(jumps[hero] || floorReach[hero]);
    }
}
void sequenceChecks(const Encounter& original){
    auto e=original;
    auto r=e.target();
    int hp=e.hp;
    VERIFY(!e.damage(r,0,0,1) && !e.damage(r,-1,0,1));
    VERIFY(!e.damage(r,1,-1,1) && !e.damage(r,1,6,1));
    VERIFY(!e.damage(r,1,0,0));
    VERIFY(!e.damage({},1,0,1));
    for(int slot=0;slot<6;++slot){
        VERIFY(e.damage(r,1,slot,1));
        VERIFY(!e.damage(r,1,slot,1));
        VERIFY(e.damage(r,1,slot,3));
        VERIFY(!e.damage(r,1,slot,2));
        VERIFY(!e.damage(r,1,slot,3));
    }
    VERIFY(hp-e.hp==12);
    if(e.limb().w){
        VERIFY(!e.damage(e.limb(),1,0,3));
        VERIFY(e.damage(e.limb(),1,0,4));
        VERIFY(!e.damage(r,1,0,4));
    }
}
int blockedWaves=0;
void traceBolts(const Encounter& origin,const Terrain& map,Point p){
    auto probe=origin;
    int firstTick=0,hitCount=0;
    const Rect idle{p.x-6.f,p.y-36.f,12,36};
    std::array<bool,32> live{},hitIdle{};
    for(std::size_t i=0;i<probe.shots.size();++i){
        auto b=probe.shots[i];
        live[i]=b.life>0 && b.age==0;
    }
    for(int age=1;age<=190;++age){
        probe.tick(map,p.x,p.y);
        for(std::size_t i=0;i<probe.shots.size();++i){
            if(!live[i])continue;
            auto b=probe.shots[i];
            if(!b.life||b.age!=age){live[i]=false;continue;}
            if(age==1)++firstTick;
            if(!hitIdle[i]&&idle.overlaps({b.x-6,b.y-6,12,12})){
                hitIdle[i]=true;
                ++hitCount;
            }
        }
    }
    if(!firstTick){
        ++blockedWaves;
        std::cerr<<"stage "<<origin.stage<<" action "<<origin.action<<" all shots blocked in arena "
            <<origin.arena.left<<","<<origin.arena.top<<".."<<origin.arena.right<<","<<origin.arena.bottom<<'\n';
        for(auto b:origin.shots)if(!b.age&&b.life){
            auto sx=int(b.x),sy=int(b.y+b.vy),clear=sy;
            while(clear<origin.arena.bottom && map.wall(sx,clear))++clear;
            std::cerr<<"  x="<<sx<<" y="<<int(b.y)<<" tile="<<int(map.tile(sx,sy))<<" first open y="<<clear<<'\n';
        }
    }
    std::cout<<" a"<<origin.action<<"="<<hitCount<<"/"<<firstTick;
}
int selectedMode(const Encounter& e,float px){
    (void)px;
    if(e.rule->selector!=Selector::Alternate)return 1;
    // Remaining generic bosses still use the shared rotation scheduler; the
    // scheduler counter is kept separate from the original action id.
    return 1+(e.rotation%2);
}
void verifyBurst(Encounter& e,const Terrain& map,Point inside,Point out,int mode){
    int prev=e.fired;
    VERIFY(e.state==State::Waiting);
    int guard=0;
    while(e.state==State::Waiting && guard++<400)e.tick(map,inside.x,inside.y);
    VERIFY(e.state==State::Casting && e.age==0 && guard<400);
    int seq=e.action;
    int d=e.castTicks;
    int trigger=e.castTrigger;
    auto kind=e.castShot;
    int expected=trigger>=0?(kind==Shot::Aim?1:e.castBurst):0;
    if(e.rule->selector==Selector::Puppet){
        const auto* desc=puppetDesc(e.selected);
        VERIFY(desc && desc->handler==e.handler && desc->anim==e.anim &&
               actionTotalTicks(*desc)==d && desc->trigger==trigger &&
               desc->shot==kind && desc->burst==e.castBurst);
        VERIFY(seq/3==e.form && seq%3==desc->visual);
    }else if(e.rule->selector==Selector::Asyu){
        const auto* desc=asyuDescForHandler(e.handler);
        VERIFY(desc && desc->anim==e.anim && actionTotalTicks(*desc)==d &&
               desc->trigger==trigger && desc->shot==kind && desc->burst==e.castBurst);
        VERIFY(seq/3==e.form && seq%3==desc->visual);
        VERIFY(e.followCount==desc->followCount && e.followIndex==(desc->followCount?0:-1));
    }else if(e.rule->selector==Selector::Last){
        const auto* desc=lastDescForState(e.selected);
        VERIFY(desc && desc->handler==e.handler && desc->anim==e.anim &&
               actionTotalTicks(*desc)==d && desc->trigger==trigger &&
               desc->shot==kind && desc->burst==e.castBurst);
        VERIFY(seq/3==e.form && seq%3==desc->visual);
    }else if(e.rule->selector==Selector::Death){
        const auto* desc=deathDescForState(e.selected);
        VERIFY(desc && desc->handler==e.handler && desc->anim==e.anim &&
               actionTotalTicks(*desc)==d && desc->trigger==trigger &&
               desc->shot==kind && desc->burst==e.castBurst);
        VERIFY(seq/3==e.form && seq%3==desc->visual);
    }else if(e.rule->selector==Selector::Brau){
        const auto* desc=brauDescForPattern(e.selected);
        VERIFY(desc && desc->handler==e.handler && desc->anim==e.anim &&
               actionTotalTicks(*desc)==d && desc->trigger==trigger &&
               desc->shot==kind && desc->burst==e.castBurst);
        VERIFY(seq/3==e.form && seq%3==desc->visual);
    }else{
        VERIFY(seq==e.form*3+mode);
    }
    VERIFY(d>0 && e.deadline-e.time==d);
    outside(e,map,out);

    for(int k=0;k<d;++k){
        VERIFY(e.state==State::Casting && e.vulnerable() && e.age==k);
        if(e.rule->selector==Selector::Asyu){
            // Follow-up OPD segments advance `anim` at their exact source
            // sequence total while keeping the common cast/interrupt rules.
            int elapsed=0,seg=0;
            const auto* desc=asyuDescForHandler(e.handler);
            VERIFY(desc);
            bool found=false;
            for(seg=0;seg<=desc->followCount;++seg){
                int len=seg==0?desc->ticks:desc->follow[seg-1].ticks;
                if(k<elapsed+len){
                    VERIFY(e.anim==(seg==0?desc->anim:desc->follow[seg-1].anim));
                    found=true;break;
                }
                elapsed+=len;
            }
            VERIFY(found);
        }
        VERIFY(e.signal.pending==(trigger>=0 && k<trigger));
        VERIFY(e.fired-prev==((trigger>=0 && k>=trigger)?expected:0));
        VERIFY(e.target().w>0 && e.target().h>0);
        if(trigger>=0 && k==trigger){
            auto interrupted=e;
            auto fired=e.fired;
            VERIFY(interrupted.damage(interrupted.target(),e.maxHp,0,100));
            VERIFY(!interrupted.signal.pending && count(interrupted)==0);
            for(int step=0;step<10;++step)interrupted.tick(map,inside.x,inside.y);
            VERIFY(interrupted.fired==fired && !count(interrupted));
            VERIFY(hit(stage,seq,k).w>0);
            auto copy=e;
            float source=0;
            int consumed=0;
            for(const auto& b:e.shots)if(b.life && !b.age){
                VERIFY(b.kind==kind && std::isfinite(b.vx) && std::isfinite(b.vy));
                auto before=count(copy);
                VERIFY(copy.contact({b.x-1,b.y-1,2,2},source));
                VERIFY(count(copy)==before-1);
                ++consumed;
            }
            VERIFY(consumed==expected);
            if(expected>0)traceBolts(e,map,inside);
            outside(e,map,out);
            ++casts;
            bolts+=consumed;
        }
        e.tick(map,inside.x,inside.y);

    }
    VERIFY(e.state==State::Recover && e.fired-prev==expected && !e.signal.pending);
    outside(e,map,out);
    for(int k=0;k<24;++k){
        VERIFY(e.state==State::Recover);
        e.tick(map,inside.x,inside.y);
    }
    VERIFY(e.state==State::Waiting && e.vulnerable());

    ++cycles;
}
void verifyDragon(Encounter& e,const Terrain& map,Point inside,Point out){
    VERIFY(e.dragon() && e.state==State::Waiting && e.target().w==14);
    for(int phase:{0,1,2}){
        auto q=e;
        if(phase)VERIFY(q.damage(q.target(),phase*q.maxHp/5,0,-1));
        int start=q.turn;
        auto mirror=q;
        for(int i=0;i<1600 && q.turn<start+2;++i){
            q.tick(map,inside.x,inside.y);mirror.tick(map,inside.x,inside.y);
            VERIFY(snapshot(q)==snapshot(mirror));
            VERIFY(q.ryu.phase==phase);
            VERIFY(q.action>=100&&q.action<=113&&duration(stage,q.action)>0);
            VERIFY(std::isfinite(q.x)&&std::isfinite(q.y));
            if(i==150)outside(q,map,out);
        }
        VERIFY(q.turn==start+2);
        VERIFY(q.ryu.last>0&&q.ryu.last<=(phase==1?3:4));
        // The shared statistics count two sampled casts per ENEM pool.
        if(phase==2){cycles+=2;casts+=2;}
        bolts+=q.fired;
    }
}
void verifyLegion(Encounter& e,const Terrain& map,Point inside,Point out){
    VERIFY(e.legion() && e.state==State::Waiting);
    for(bool broken:{false,true}){
        auto q=e;
        if(broken){
            VERIFY(q.damage(q.plateBox(0),q.maxHp/5,0,-1));
            VERIFY(q.region.mask==1);
            VERIFY(q.damage(q.plateBox(1),q.hp-q.maxHp/2,0,-1));
            VERIFY(q.region.mask!=511);
            VERIFY(q.damage(q.target(),1,0,-1));
            VERIFY(q.region.mask==511 && q.target().w>0);
        }
        while(q.state==State::Waiting)q.tick(map,inside.x,inside.y);
        VERIFY(q.state==State::Casting);
        VERIFY(broken?q.region.mode<3:q.region.mode==5);
        outside(q,map,out);
        auto mirror=q;
        for(int i=0;i<1200&&q.state==State::Casting;++i){
            q.tick(map,inside.x,inside.y);mirror.tick(map,inside.x,inside.y);
            VERIFY(snapshot(q)==snapshot(mirror));
            for(auto& a:q.region.arms){
                VERIFY(a.mouth>=57&&a.mouth<=59&&a.pose>=8&&a.pose<=14);
                VERIFY(a.ray.opacity>=0&&a.ray.opacity<=1);
            }
        }
        VERIFY(q.state==State::Recover&&q.fired>0);
        ++cycles;++casts;bolts+=q.fired;
    }
}
void verifySwarm(Encounter& e,const Terrain& map,Point inside,Point out){
    VERIFY(e.beel() && e.state==State::Waiting);
    auto q=e;
    for(int pattern:{1,2}){
        if(pattern==2){
            // Exercise a depleted pool. The selector must promote the
            // second action for this draw and the 32-fly cap is enforced.
            VERIFY(q.damage(q.target(),q.hp-1,0,-1));
            while(q.state==State::Recover)q.tick(map,inside.x,inside.y);
        }
        while(q.state==State::Waiting)q.tick(map,inside.x,inside.y);
        VERIFY(q.state==State::Casting && q.swarm.action==pattern);
        int start=q.fired;
        VERIFY(q.swarm.count+count(q)==(pattern==1?8:21));
        VERIFY(q.swarm.detached==(pattern==1?0:0x7fc));
        outside(q,map,out);
        q.tick(map,inside.x,inside.y);
        VERIFY(q.fired==start+1);
        auto cancelled=q;
        VERIFY(cancelled.damage(cancelled.target(),q.maxHp,0,-1));
        VERIFY(!count(cancelled));
        auto mirror=q;
        for(int i=0;i<2000 && q.state==State::Casting;++i){
            q.tick(map,inside.x,inside.y);mirror.tick(map,inside.x,inside.y);
            VERIFY(snapshot(q)==snapshot(mirror));
            for(auto b:q.shots)if(b.life){
                VERIFY(b.kind==Shot::Fly && std::isfinite(b.x) && std::isfinite(b.y));
                VERIFY(b.route==0 || (b.route>=5 && b.route<=12 && b.route!=7));
            }
        }
        VERIFY(q.state==State::Recover && q.fired-start==q.swarm.count);
        ++cycles;++casts;bolts+=q.swarm.count;
    }
}
void verifyOrigins(Encounter& e,const Terrain& map,Point inside,Point out){
    VERIFY(e.origins() && e.state==State::Waiting);
    for(bool enhanced:{false,true}){
        auto q=e;
        q.fc.enhanced=enhanced;
        while(q.time<e.deadline)q.tick(map,inside.x,inside.y);
        VERIFY(q.state==State::Casting && q.fc.ai.state==(q.form?8:4));
        int delay=q.form?(70+(enhanced?61:91)):49;
        VERIFY(q.signal.pending && q.signal.tick-q.time==delay);
        outside(q,map,out);
        int start=q.fired;
        for(int i=0;i<delay;++i){
            VERIFY(q.fired==start);
            q.tick(map,inside.x,inside.y);
        }
        int first=q.form?3:enhanced?7:5;
        VERIFY(q.fired-start==first && count(q)==first);
        traceBolts(q,map,inside);
        auto copy=q;
        float source=0;
        for(auto b:q.shots)if(b.life){
            VERIFY(!b.age && b.kind==(q.form?Shot::Maku:Shot::Fire));
            if(!q.form)VERIFY(b.x==q.x-8*q.dir && b.y==q.y-32);
            int before=count(copy);
            VERIFY(copy.contact({b.x-1,b.y-1,2,2},source));
            VERIFY(count(copy)==before-1);
        }
        VERIFY(count(copy)==0);
        auto cancelled=q;
        VERIFY(cancelled.damage(cancelled.target(),q.maxHp,0,999));
        for(int i=0;i<30;++i)cancelled.tick(map,inside.x,inside.y);
        VERIFY(!count(cancelled) && !cancelled.signal.pending && cancelled.fired==q.fired);
        if(!q.form && enhanced){
            for(int i=1;i<=13;++i){
                q.tick(map,inside.x,inside.y);
                VERIFY(q.fired-start==(i==13?21:7));
            }
        }
        for(int n=0;n<250 && q.state==State::Casting;++n)q.tick(map,inside.x,inside.y);
        int total=q.form?(enhanced?63:48):(enhanced?21:5);
        VERIFY(q.state==State::Recover && q.fired-start==total);
        outside(q,map,out);
        ++casts;bolts+=total;++cycles;
    }
    auto q=e,mirror=e;
    unsigned states=0,actions=0;
    // No damage. Exercise whichever selectors the deterministic stream
    // chooses, including retreat, chained jumps and room-limited charges.
    for(int i=0;i<20000;++i){
        int px=(i/120)%2?q.fc.left+24:q.fc.right-24;
        q.tick(map,px,inside.y);
        mirror.tick(map,px,inside.y);
        VERIFY(q.x>=q.fc.left && q.x<=q.fc.right && q.y<=q.baseY);
        VERIFY(q.target().w>0 && q.target().h>0);
        VERIFY(q.fc.ai.state>=1 && q.fc.ai.state<=10 && q.action>=0 && q.action<10);
        states|=1u<<q.fc.ai.state;
        actions|=1u<<q.action;
        if(!(i%50))VERIFY(snapshot(q)==snapshot(mirror));
    }
    if(!q.form){
        for(int id:{2,3,4})VERIFY(states&(1u<<id));
    }else{
        for(int id:{6,7,8,9})VERIFY(states&(1u<<id));
        for(int id:{5,6,7,8,9})VERIFY(actions&(1u<<id));
    }
}
void checkStage(const std::string& dir){
    std::string prefix=dir+"/"+worlds[stage].key;
    Terrain map(load(prefix+"_hit.hit2"));
    VERIFY(map.valid() && map.width()==worlds[stage].w && map.height()==worlds[stage].h);
    auto set=stage18::Stage::decode(load(prefix+"_set.dat"));
    if(stage==1){
        Encounter legacy(0,map);
        legacy.tick(map,0,0);
        VERIFY(!legacy.rule && !legacy.engaged() && !legacy.dead());
        for(int index:{-1,11}){
            bool rejected=false;
            try { (void)Encounter(index,map); } catch(const std::invalid_argument&) {rejected=true;}
            VERIFY(rejected);
        }
        bool rejected=false;
        try { (void)Encounter(stage,Terrain{}); } catch(const std::invalid_argument&) {rejected=true;}
        VERIFY(rejected);
    }
    Encounter e(stage,map);
    const auto& boss=*get(stage);
    int matched=0;
    for(const auto& req:set.requests()){
        if(req.raw_name!=boss.key || !req.enabled(false))continue;
        const auto& p=std::get<stage18::Entry>(req.body);
        VERIFY(p.arg4==boss.x && p.arg5==boss.y && e.dir==(p.arg6?1:-1));
        ++matched;
    }
    VERIFY(matched==1 && e.rule && e.room>0 && e.time==0 && !e.engaged());
    VERIFY(!e.damage(e.target(),200,0,1));
    auto points=standing(map,e.room);
    VERIFY(!points.empty());
    auto inside=standNear(points,e);
    if(stage==1){
        // sub_822B5D48 only returns bucket 0..3 for targets 20..110 world
        // units away; event 7 stays queued outside that band.
        for(auto p:points){
            float d=std::hypot(float(p.x)-e.x,float(p.y)-e.y);
            if(d>=40&&d<=90){inside=p;break;}
        }
    }
    auto out=outsidePoint(map,e);
    outside(e,map,out);
    e.tick(map,inside.x,inside.y);
    VERIFY(e.state==State::Waiting && e.engaged() && e.hp==boss.hp);
    outside(e,map,out);
    std::cout<<stage<<" "<<boss.key<<" room="<<e.room<<" foot=("<<int(e.x)<<","<<int(e.y)
             <<") stand=("<<inside.x<<","<<inside.y<<")";
    for(int form=0;form<boss.forms;++form){
        VERIFY(e.form==form && e.action==(e.dragon()?100:3*form) && e.power()==phasePower(stage,form));
        const int expected=stage==5?(form==0?2700:form==1?1200:0):stage==9&&!form?1680:0;
        VERIFY(e.nextForm==expected);
        int best=100000;
        for(auto p:points)for(auto r:{e.target(),e.limb()})if(r.w>0){
            if(std::abs((r.x+r.w*.5f)-p.x)>54+r.w*.5f)continue;
            best=std::min(best,int(std::max(0.f,p.y-(r.y+r.h))));
        }
        auto reachable=melee::reach(e,map,points);
        std::cout<<" gap"<<form<<"="<<best<<" melee="<<reachable;
        VERIFY(reachable==cast22::count);
        idleReach(e,map,points);
        if(!form)sequenceChecks(e);
        if(stage==10)verifyDragon(e,map,inside,out);
        else if(stage==7)verifyLegion(e,map,inside,out);
        else if(stage==8)verifySwarm(e,map,inside,out);
        else if(stage==9)verifyOrigins(e,map,inside,out);
        else{
            for(int iteration=0;iteration<2;++iteration){
                int mode=selectedMode(e,inside.x);
                verifyBurst(e,map,inside,out,mode);
            }
        }
        auto r=e.target();
        VERIFY(e.damage(r,1,0,2*form+1));
        VERIFY(!e.damage(r,1,0,2*form+1));
        VERIFY(e.damage(r,e.maxHp,0,2*form+2));
        VERIFY(!e.vulnerable() && e.hp==expected && !count(e));
        VERIFY(!e.damage(r,e.maxHp,0,2*form+3));
        float source=0;
        VERIFY(!e.contact(e.target(),source));
        if(expected){
            VERIFY(e.state==State::Transform);
            outside(e,map,out);
            for(int t=0;t<36;++t){
                VERIFY(e.state==State::Transform);
                e.tick(map,inside.x,inside.y);
            }
            VERIFY(e.state==State::Waiting && e.form==form+1);
            VERIFY(!e.damage(e.target(),1,0,2*form+2));
        }
        ++forms;
    }
    for(int k=0;k<46;++k){
        VERIFY(e.state==State::Dying && !e.dead());
        e.tick(map,out.x,out.y);
    }
    VERIFY(e.dead() && !e.engaged() && !e.vulnerable() && e.hp==0);
    auto ended=snapshot(e);
    for(int i=0;i<200;++i)e.tick(map,inside.x,inside.y);
    VERIFY(ended==snapshot(e));
    std::cout<<" fired="<<e.fired<<" passed\n";
}
}
int main(int argc,char**argv){
    if(argc!=2)return 2;
    int errors=0;
    std::cout<<"gap=lowest hurt point above ground, floor=standing/crouching heroes, idle=single+second jump heroes, aN=stationary hits/live bolts\n";
    for(stage=1;stage<=10;++stage){
        try{checkStage(argv[1]);}
        catch(const std::exception& err){
            std::cerr<<" stage "<<stage<<": "<<err.what()<<'\n';
            ++errors;
        }
    }
    std::cout<<"forms="<<forms<<" cycles="<<cycles<<" casts="<<casts
             <<" shots="<<bolts<<" blocked="<<blockedWaves<<" errors="<<errors<<'\n';
    return errors || blockedWaves || forms!=13 || cycles!=26 || casts!=26;
}
