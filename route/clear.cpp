// Headless regression. All gameplay input comes from the two supplied tapes.
// Replay from launch, exercise retry, then compare both presentation clocks.
#include "route.hpp"
#include <bit>
#include <memory>

namespace {
using namespace ch1;
using namespace native19;
using Phase=boss20::Boss::Phase;
constexpr int floors[]={364,816,1200,1584,1776};
int tick=0;
void check(bool ok,const char* what){
    if(!ok)throw std::runtime_error(what);
}
std::vector<uint8_t> chunk(){
    uint32_t n=0;
    for(int i=0;i<4;++i){
        int c=std::cin.get();
        check(c!=EOF,"missing length");
        n=n*256+unsigned(c);
    }
    check(n>0&&n<=4*1024*1024,"invalid length");
    std::vector<uint8_t> v(n);
    check(bool(std::cin.read(reinterpret_cast<char*>(v.data()),n)),"truncated data");
    return v;
}
struct Hash {
    uint64_t value=0xcbf29ce484222325ULL;
    void add(uint32_t n){value=(value^n)*0x100000001b3ULL;}
    void scalar(float n){add(std::bit_cast<uint32_t>(n));}
    void capture(const Play& p,unsigned mask){
        add(mask);add(p.ticks);add(room(p));add(p.events);
        scalar(p.foot.x);scalar(p.foot.y);scalar(p.foot.vx);scalar(p.foot.vy);
        add(p.foot.grounded);add(p.hp);add(p.mp);add(p.score);add(p.jumps);
        add(p.anim);add(p.age);add(p.swing);add(p.attack);add(p.stagger);add(p.immune);
        add(p.props.hook);add(p.props.launch);add(p.props.opened);add(p.bag.mask());
        add(p.boss.hp);scalar(p.boss.x);scalar(p.boss.y);add(p.boss.active);
        add(unsigned(p.boss.phase()));add(p.cleared);add(p.frozen());
        for(int y:floors)add(p.boss.floorIntact(y));
    }
};
size_t reward(const Play& p){
    auto& chests=p.bag.chests();
    auto found=std::find_if(chests.begin(),chests.end(),[](auto& c){return c.type==4;});
    check(found!=chests.end()&&std::count_if(chests.begin(),chests.end(),[](auto& c){return c.type==4;})==1,
          "expected one completion chest");
    return size_t(found-chests.begin());
}
void report(const Play& p,const char* event,int hits){
    std::cout<<event<<" tick="<<p.ticks<<" room="<<room(p)<<" x="<<std::fixed<<std::setprecision(3)
             <<p.foot.x<<" y="<<p.foot.y<<" hp="<<p.hp<<" hits="<<hits<<" boss="<<p.boss.hp
             <<" floor="<<p.boss.y<<" kills="<<p.score<<'\n';
}
void fresh(const Play& p){
    check(!p.frozen()&&!p.cleared&&!p.ticks&&p.hp>0&&!p.score&&room(p)==47&&p.foot.grounded
          &&p.foot.x==400&&p.foot.y==2352,"initial player state");
    check(!p.boss.active&&p.boss.hp==p.boss.maxHp&&p.boss.maxHp==120*10&&p.boss.phase()==Phase::Sleeping
          &&p.boss.y==floors[0],"initial boss state");
    for(int y:floors)check(p.boss.floorIntact(y),"initial floor missing");
    check(!p.props.opened&&!p.bag.mask()&&!p.bag.chests()[reward(p)].taken,"initial chest state");
}
struct Audit {
    int hits=0,lastSwing=0,falls=0,landings=0,stomps=0,dying=0,dead=0,hurt=0;
    bool touched[5]{};
    void step(Play& p,unsigned input,unsigned prev,bool atEntry,bool final){
        const auto phase=p.boss.phase();
        const int hp=p.boss.hp,player=p.hp,score=p.score,opened=p.props.opened;
        const auto loot=p.bag.mask();
        const float x=p.foot.x,y=p.foot.y;
        const size_t chest=reward(p);
        check(!p.frozen()&&!p.bag.chests()[chest].taken,"premature clear");
        advance(p,input,prev);
        check(p.ticks==tick&&p.hp>0&&p.cleared==final&&p.ended()==final&&p.frozen()==final,"tick or clear state");
        check(std::abs(p.foot.x-x)<=8&&std::abs(p.foot.y-y)<=12,"unexpected position discontinuity");
        check(p.hp<=player&&(p.hp<player)==bool(p.events&Damage),"unaccounted HP change");
        hurt+=!!(p.events&Damage);
        auto& b=p.boss;
        const auto now=b.phase();
        if(atEntry){
            check(room(p)==4&&p.foot.grounded&&p.foot.y==364&&!hurt&&!hits&&b.active,"approach changed");
            report(p,"entry",hits);
        }
        if(hp!=b.hp){
            check(b.active&&hp-b.hp==10&&(p.events&Hit)&&p.swing>lastSwing,"non-unique boss strike");
            check(b.y==floors[falls]&&falls==landings,"strike during collapse");
            lastSwing=p.swing;
            ++hits;
        }
        check(b.hp==b.maxHp-10*hits,"boss health");
        if(now!=phase){
            if(now==Phase::Stomp){
                ++stomps;
                check(stomps<=4&&hits==24*stomps&&falls==stomps-1,"stomp threshold");
            }else if(now==Phase::Falling){
                check(phase==Phase::Stomp&&falls<4&&falls==landings&&stomps==falls+1,"collapse order");
                check(touched[falls],"player never stood on destroyed floor");
                ++falls;
                report(p,"collapse",hits);
            }else if(now==Phase::Land){
                check(phase==Phase::Falling&&falls==landings+1&&b.y==floors[falls],"boss landing");
                ++landings;
                report(p,"land",hits);
            }else if(now==Phase::Dying){
                check(!dying&&hits==120&&landings==4&&p.score==score+1&&(p.events&Break),"death trigger");
                dying=p.ticks;
                report(p,"dying",hits);
            }else if(now==Phase::Dead){
                check(!dead&&phase==Phase::Dying&&p.ticks>dying&&b.defeated()&&!b.active&&b.sprites().empty(),
                      "death animation");
                dead=p.ticks;
                report(p,"dead",hits);
            }
        }
        for(int f=0;f<5;++f){
            check(b.floorIntact(floors[f])==(f>=falls),"wrong floor mask");
            if(f==falls&&p.foot.grounded&&p.foot.y==floors[f]&&p.foot.x>=3088&&p.foot.x<3536)touched[f]=true;
        }
        check(p.bag.chests()[chest].taken==final,"completion chest prematurely opened");
        if(final){
            check(dead&&p.ticks>dead&&now==Phase::Dead&&touched[4]&&hits==120&&stomps==4&&falls==4&&landings==4,
                  "incomplete boss sequence");
            check(input==Interact&&!(prev&Interact)&&(p.events&1024)&&p.props.opened==opened+1,
                  "missing B edge or duplicate interaction");
            check((loot^p.bag.mask())==(1u<<chest),"invalid loot mask delta");
            auto& c=p.bag.chests()[chest];
            check(std::abs(c.x-p.foot.x)<=28&&std::abs(c.y-p.foot.y)<=40,"opening too far away");
            check(std::any_of(p.props.list.begin(),p.props.list.end(),[&](auto& o){
                return o.kind==stage20::Kind::Chest&&o.type==4&&o.x==c.x&&o.y==c.y&&o.start==p.ticks;
            }),"completion chest start tick");
            check(p.hp>0&&p.score>0,"missing final HP or kills");
            report(p,"cleared",hits);
        }
    }
};

// Use the same timestamp queue and deadlines as the activity. Integer
// nanosecond stamps put the change on tick N even at 90 presentation Hz.
int64_t stamp(size_t n,int hz){return 1+(int64_t(n)*1000000000+hz-1)/hz;}
void scheduled(Play p,const Tape& t,int hz,uint64_t expected){
    Clock clock;
    Commands queue;
    size_t i=0,queued=0;
    unsigned held=0;
    Hash digest;
    for(size_t frame=0;i<t.size();++frame){
        check(frame<=t.size()*2,"clock stalled");
        int64_t now=stamp(frame,hz);
        while(queued<t.size()&&stamp(queued+1,60)<=now){
            unsigned mask=t[queued];
            if(mask!=held)queue.push(stamp(queued+1,60),mask,mask&~held);
            held=mask;
            ++queued;
        }
        clock.update(now,queue,[&](Input in){
            tick=int(i+1);
            check(i<t.size()&&in.down==t[i]&&in.pressed==(t[i]&~(i?t[i-1]:0)),"scheduled input mismatch");
            p.events=0;p.tick(in);
            digest.capture(p,t[i++]);
        });
    }
    check(p.cleared&&digest.value==expected&&!queue.queued(),"scheduled replay diverged");
    std::cout<<"schedule_hz="<<hz<<" ticks="<<i<<" digest="<<std::hex<<digest.value<<std::dec<<'\n';
}
void frozen(std::unique_ptr<Play>& game,stage18::Bytes set,stage18::Bytes hit,const Tape& prefix){
    Play& p=*game;
    p.events=0;
    Hash before;before.capture(p,0);
    Commands q;
    q.push(1,Interact,0);
    q.push(2,0,0);
    q.push(3,Interact,Interact);
    q.push(4,0,0);
    for(int i=1;i<=4;++i){
        auto in=q.through(i);
        check(!p.retry(in),"B must not restart");
        p.wake(in);
        p.tick(in); // a possible queued simulation step after a clear
        Hash after;after.capture(p,0);
        check(after.value==before.value&&p.cleared&&p.frozen()&&!p.events,"frozen B duplicated loot or advanced time");
    }
    check(!p.retry(unpack(Jump,0))&&p.retry(unpack(Reset,Reset))&&p.retry(unpack(Pause,Pause)),
          "retry controls");
    q.push(5,Jump,Jump);
    auto in=q.through(5);
    check(game->retry(in),"jump restart edge");
    game=std::make_unique<Play>(set,hit); // same reconstruction as app/native.cpp
    fresh(*game);
    unsigned prev=0;
    for(unsigned mask:prefix){advance(*game,mask,prev);prev=mask;}
    check(game->ticks==int(prefix.size())&&game->hp>0&&game->boss.hp==game->boss.maxHp&&game->boss.active&&room(*game)==4
          &&game->foot.y==364&&game->foot.grounded&&!game->frozen(),"retry route failed");
    std::cout<<"frozen_B=ok restart=ok retry_entry_tick="<<game->ticks<<'\n';
}
}
int main() try {
    auto set=chunk(),hit=chunk(),prefixBytes=chunk();
    std::istringstream input(std::string(prefixBytes.begin(),prefixBytes.end()));
    auto prefix=read(input),t=read(std::cin);
    check(!prefix.empty()&&t.size()>prefix.size()&&std::equal(prefix.begin(),prefix.end(),t.begin()),"route prefix or length");
    auto game=std::make_unique<Play>(set,hit);
    fresh(*game);
    Hash digest;
    Audit audit;
    for(size_t i=0;i<t.size();++i){
        tick=int(i+1);
        audit.step(*game,t[i],i?t[i-1]:0,i+1==prefix.size(),i+1==t.size());
        digest.capture(*game,t[i]);
    }
    std::cout<<"hits="<<audit.hits<<" collapses="<<audit.falls<<" damage_events="<<audit.hurt
             <<" open="<<game->props.opened<<" loot_mask="<<game->bag.mask()
             <<" digest="<<std::hex<<digest.value<<std::dec<<'\n';
    frozen(game,set,hit,prefix);
    for(int hz:{60,90})scheduled(Play(set,hit),t,hz,digest.value);
    return 0;
} catch(const std::exception& e){
    std::cerr<<"clear failed at tick "<<tick<<": "<<e.what()<<'\n';
    return 1;
}
