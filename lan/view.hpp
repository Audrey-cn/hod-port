#pragma once
#include "../core/cooperative.hpp"

namespace lan24 {
// Render the local slot using the same map, actors and geometry as the host.
// The simulation thread exclusively owns the scene. No pointer escapes this
// scope and the worker owns only wire messages. In particular, never consume
// events, change camera bounds, or write a local best in the shared digest.
class LocalView {
    native19::Coop& party;
    native19::Play& p;
    const int local,zoom,nearby,best;
    const bool clear;
    const float x,y,w,h;
    void exchange(){
        if(!local)return;
        std::swap(static_cast<native19::Avatar&>(p),party.player(local));
        std::swap(p.completion.awards[0],p.completion.awards[local]);
    }
public:
    LocalView(native19::Coop& c,int slot,int viewZoom,bool confirmed,int saved)
    :party(c),p(c.world),local(slot),zoom(p.zoom),nearby(p.props.nearby),best(p.best),
     clear(p.cleared),x(p.cameraX),y(p.cameraY),w(p.viewW),h(p.viewH){
        int target=c.nearby(slot);partySnapshot=c.candidate(slot);
        exchange();
        p.props.nearby=target;
        p.zoom=viewZoom;p.camera();
        p.cleared=clear&&confirmed;
        p.best=saved;
    }
    LocalView(const LocalView&)=delete;
    LocalView& operator=(const LocalView&)=delete;
    ~LocalView(){
        exchange();
        p.props.nearby=nearby;p.zoom=zoom;p.best=best;p.cleared=clear;
        p.cameraX=x;p.cameraY=y;p.viewW=w;p.viewH=h;
    }
    const native19::Play& scene()const{return p;}
    int size()const{return int(party.size());}
    int slot()const{return local;}
    const native19::Avatar& member(int i)const{return party.player(i==local?0:i==0?local:i);}
    const auto& state(int i)const{return party.links.at(i);}
    int candidate()const{return partySnapshot;}
    bool living()const{for(int i=0;i<size();++i)if(member(i).hp)return true;return false;}
private:
    int partySnapshot=-1;
public:
    const native19::Avatar& partner()const{return party.player(1);}
};
inline p21::Pouch merged(p21::Pouch stored,const p21::Pouch& earned){
    for(const auto& row:p21::catalog)
        for(int n=earned.count(row.id);n-->0;)if(!stored.collect(row.id))break;
    return stored;
}
}
