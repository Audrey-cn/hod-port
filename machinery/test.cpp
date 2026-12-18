#include "machinery.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <set>
#include <iostream>

using namespace machinery20;
auto read(const char* path) {
    std::ifstream in(path,std::ios::binary);
    assert(in);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in),{});
}
void verifySecondLift(bool hard){
    auto s=stage18::Stage::decode(read(hard?"../private/assets/stage00_07_set_hard.dat":"../private/assets/stage00_07_set.dat"));
    Terrain map(read("../private/assets/stage00_07_hit.hit2"));
    Machines m(s);
    Mechanisms props(s,map.width(),map.height());
    assert(m.route==1&&m.links[Machines::Lift].x==3072&&m.links[Machines::Lift].y==1774);
    assert(m.links[Machines::Bridge].x<0&&m.links[Machines::Sluice].x<0);
    assert(m.visible(3000,1440,640,360)&&!m.visible(1200,1000,640,360));
    auto& route=m.lift();
    assert(route.center==3256&&route.top==1200&&route.bottom==1728);
    assert(route.level(-1)==route.top&&route.level(132)==route.bottom&&route.level(444)==route.top);
    for(int y=route.top-36;y<route.bottom;++y){
        assert(!map.wall(route.center-40,y)&&!map.wall(route.center+39,y));
        assert(!map.wall(route.center,y));
    }
    assert(map.wall(3296,1200)&&!map.wall(3296,1199));
    assert(map.wall(3215,1728)&&!map.wall(3215,1727));
    Body lever{3072,1776,0,0,true};
    auto target=props.findTarget(lever,false);
    assert(target>=0&&props.list[target].kind==stage20::Kind::Lever);
    props.trigger(target,60);
    Body rider{3256,1200,0,0,true};
    auto step=[&](Body& body,int age,float dx,bool drop=false){
        float x=body.x,y=body.y;
        map.move(body,dx,drop?1.f:body.vy,6,36,drop);
        m.resolve(map,props,body,x,y,age+60,drop);
    };
    for(int t=0;t<=route.period();++t){
        float prev=rider.y;
        step(rider,t,0);
        assert(rider.grounded&&rider.y==route.level(t)&&std::abs(prev-rider.y)<=4);
        int frame=0;
        m.draw(props,t+60,[&](int k,int,float x,float y,int,float){
            assert(x==3256);
            if(k==15){++frame;assert(y==rider.y);}
        });
        assert(frame==1);
        if(t==132||t==444){
            Body leaving=rider;
            int sign=t==132?-1:1;
            for(int j=1;j<=31;++j)step(leaving,t+j,sign*1.65f);
            assert(leaving.grounded&&leaving.y==rider.y&&std::abs(leaving.x-3256)>48);
            for(int j=32;j<=62;++j)step(leaving,t+j,-sign*1.65f);
            assert(leaving.grounded&&leaving.y==rider.y&&std::abs(leaving.x-3256)<1);
        }
    }
    step(rider,route.period()+1,0,true);
    assert(!rider.grounded);
    std::cout<<"lift=1 hard="<<hard<<" travel="<<route.travel()<<" period="<<route.period()
             <<" shaft=3256 stops=1200,1728 boarding=both PASS\n";
}
int main(){
    verifySecondLift(false);
    verifySecondLift(true);
    auto stage=stage18::Stage::decode(read("../private/assets/stage00_00_set.dat"));
    Terrain map(read("../private/assets/stage00_00_hit.hit2"));
    Machines m(stage);
    Mechanisms props(stage);
    assert(m.links[0].x==1488 && m.links[1].x==2448 && m.links[2].x==1120);
    auto fall=[&](int t,float x,float y,bool drop=false){
        Body b{x,y+3,0,4};
        m.resolve(map,props,b,x,y-1,t,drop);
        return b;
    };
    assert(!fall(0,1320,1184).grounded);
    assert(fall(0,1360,1568).grounded && fall(0,2616,1744).grounded);
    for(int x=1264;x<1376;++x)assert(!map.wall(x,1184));
    assert(map.wall(1263,1184) && map.wall(1376,1184));
    for(int y=224;y<1648;++y){
        assert(map.wall(2575,y) && map.wall(2656,y));
        assert(!map.wall(2576,y) && !map.wall(2655,y));
    }
    for(int i=0;i<int(props.list.size());++i)
        if(props.list[i].kind==stage20::Kind::Lever)props.trigger(i,10);
    assert(fall(100,1320,1184).grounded && !fall(100,1320,1184,true).grounded);
    assert(!fall(40,1360,1568).grounded && fall(39,1360,1568).grounded);
    Body b{2616,1744,0,0,true};
    std::set<int> actions;
    for(int i=0;i<=1120;++i){
        float prev=b.y;
        m.resolve(map,props,b,b.x,prev,i+10);
        assert(b.grounded && std::abs(prev-b.y)<=4 && b.y==Machines::cabin(i));
        if(i==380)assert(b.y==224);
        m.draw(props,i+10,[&](int k,int t,float x,float y,int dir,float angle){
            assert(k>=0 && k<=34 && t>=0 && dir==1 && std::isfinite(angle));
            assert(x>=1104 && x<=2616 && y>=80 && y<=1904);
            actions.insert(k);
        });
    }
    assert(b.y==1744 && actions.count(23) && actions.count(24) && actions.count(28) && actions.count(33) && actions.count(34));
    std::printf("bridge, lift, sluice passed. %zu actions sampled\n",actions.size());
}
