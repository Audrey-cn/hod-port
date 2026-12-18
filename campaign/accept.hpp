#pragma once
#include "scene.hpp"
#include "../sync/state.hpp"
#include <set>
namespace check24 {
using namespace native19;
inline void insist(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
// No search, save edits, boss fixtures, repositioning or special input bits.
// The hand build does not compile this header, and contains no tape reader.
inline std::string run(Play& p,const ch1::Tape& t) {
    int stage=p.stageIndex;
    insist(!t.empty()&&p.ticks==0&&!p.frozen()&&!p.defeated()&&!p.completion.frame,"not new game");
    auto loc=ch1::room(p);auto x=p.foot.x,y=p.foot.y;
    int fight=0,kill=0,slides=0,hooks=0,skill=0,attacks=0;
    unsigned prev=0;std::set<unsigned> rooms{loc};sync20::Digest digest;
    digest.capture(p);
    for(auto down:t){
        insist(!p.frozen(),"early freeze");
        int n=p.ticks,oldSlide=p.slide,oldHook=p.props.hook,oldSwing=p.swing;
        ch1::advance(p,down,prev);prev=down;
        insist(p.ticks==n+1&&p.hp>0,"unexpected pause or death");
        if(n%120==0)digest.capture(p);
        rooms.insert(ch1::room(p));
        slides+=!oldSlide&&p.slide;hooks+=oldHook<0&&p.props.hook>=0;
        attacks+=p.swing!=oldSwing;skill=p.spells.serial;
        if(!fight&&p.fighting())fight=p.ticks;
        if(!kill&&p.defeated())kill=p.ticks;
        insist(!p.cleared||p.ticks==int(t.size()),"extra inputs");
    }
    auto& c=p.completion;
    insist(fight&&kill>fight&&p.ticks>kill&&p.cleared&&p.frozen()&&p.ticks==c.frame
        &&(prev&(Interact|512))&&rooms.size()>1,"no boss or clear");
    insist(c.members==1&&c.claimed==1&&c.index>=0&&c.owner==0,"bad receipt");
    auto& chest=p.bag.chests().at(c.index);
    insist(chest.type==4&&chest.taken&&c.awards[0]>0&&p.pouch.count(c.awards[0]),"uncollected gold");
    digest.capture(p);
    auto pouch=p.pouch.encode();int frame=p.ticks;
    p21::Pouch stored;
    insist(stored.decode(pouch)&&stored.encode()==pouch,"bad pouch codec");
    ch1::advance(p,0,prev);ch1::advance(p,Interact,0);
    insist(p.ticks==frame&&p.cleared&&p.pouch.encode()==pouch&&p.completion.claimed==1,"duplicate clear");
    std::ostringstream row;
    row<<"stage="<<stage+1<<" hero="<<p.gear.hero<<" skill="<<p.gear.skillId()
       <<" spawn="<<int(x)<<","<<int(y)<<" room="<<loc<<" visited="<<rooms.size()
       <<" fight="<<fight<<" killed="<<kill<<" gold="<<frame<<" hp="<<p.hp<<" attacks="<<attacks
       <<" casts="<<skill<<" slides="<<slides<<" hooks="<<hooks<<" chests="<<p.props.opened
       <<" reward="<<c.awards[0]<<" digest="<<std::hex<<digest.value;
    return row.str();
}
inline ch1::Tape parse(const std::string& text){
    std::istringstream s(text);return ch1::read(s);
}
}
