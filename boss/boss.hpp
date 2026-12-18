#pragma once
#include "../core/dual_shape.hpp"
#include "../base/stage.hpp"
#include "../topology/topology.hpp"
#include <array>
#include <span>

namespace boss20 {
struct Rect { float x=0,y=0,w=0,h=0; };
struct Sprite {
    int action, age;
    float x, y;
    int dir;
    float angle; // Clockwise radians after applying dir about this sprite's origin.
};
struct Result {
    bool hit=false, died=false, hurt=false;
    float x=0,y=0,from=0;
};
class Boss {
public:
    Boss(const stage18::Stage& setup,const topology19::Terrain& map);
    Result tick(const topology19::Terrain& map,Rect player,Rect blade,int swing,int damage,const float* focus=nullptr);
    bool canSee(const topology19::Terrain& map,float cx,float cy)const {
        return maxHp&&cx>=left&&cx<right&&cy>=y-285&&cy<=y&&map.room(int(cx),int(cy))==map.room(int(x),int(y)-1);
    }
    template<class D>void capture(D& d)const{
        for(int v:{level,dir,age,lastSwing,turn})d.add(v);
        d.real(vy);
        for(auto& s:shots){
            d.add(s.life);if(s.life){d.real(s.x);d.real(s.y);d.real(s.dx);d.real(s.dy);}
        }
    }
    Result strike(Rect blade,int swing,int damage,dual25::Filter gate={});
    Result contact(Rect player,Rect weapon,int swing,int damage);
    int& hitLatch(){return lastSwing;}
    bool floorIntact(float y) const;
    std::span<const Sprite> sprites() const {return {parts.data(),partCount};}
    enum class Phase { Sleeping, Watch, Turn, Walk, Bite, Charge, Fire, Stomp, Falling, Land, Dying, Dead };
    Phase phase() const {return state;}
    bool defeated() const {return state==Phase::Dead;}
    int hp=0, maxHp=0;
    bool active=false;
    float x=0,y=0; // Foot centre
private:
    struct Shot {float x=0,y=0,dx=0,dy=0;int life=0;};
    std::array<Shot,5> shots{};
    std::array<Sprite,24> parts{};
    std::array<Rect,7> boxes{};
    size_t partCount=0;
    std::array<int,5> floors{};
    int left=0,right=0,level=0,dir=1,age=0,lastSwing=-1,turn=0;
    float vy=0;
    Phase state=Phase::Sleeping;
    void enter(Phase s);
    void pose();
};
}
