#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace raid23 {
// DLL_PsBeel. Keep the formation number and the individual flight program
// distinct. A single formation can issue three different program IDs.
struct Swarm {
    int action=0,formation=0,count=0,sent=0;
    float wait=0;
    std::uint32_t draws=0;
    bool enhanced=false;
    // 3BE0 forces detachments in addition to direct limb hits. The original
    // child table at 34D8 is topologically sorted, so 4218 needs one pass.
    int detached=0;
    int detach(float hp,float maximum){
        constexpr int sequence[]={4,6,3,5,8,7,10,9,2};
        constexpr float threshold[]={.5f,.55f,.60f,.65f,.7f,.75f,.8f,.85f,.9f};
        constexpr int parent[]={-1,0,0,0,3,0,5,2,7,2,9};
        float removed=(maximum-hp)/maximum;
        for(int i=0;i<9&&removed>=threshold[i];++i)detached|=1<<sequence[i];
        int count=0;
        for(int i=1;i<11;++i){
            if(detached&(1<<parent[i]))detached|=1<<i;
            if(detached&(1<<i))++count;
        }
        return count;
    }
    struct Capacity {int first,second;};
    static Capacity capacity(float hp,float maximum,int lost,bool energized){
        int a=std::max(0,(energized?12:8)-lost*3/2);
        int base=energized?8:4;
        int b=base+lost+int(((maximum-hp)/maximum)/(energized?.05f:.12f));
        return {a,std::clamp(b,base,32)};
    }
    // 8BF13200 chooses from the capacities before subtracting active flies.
    template<class R>void choose(R& rng,Capacity c,int active){
        int chance=c.second<8?0:3200+350*std::min(c.second,18);
        int roll=rng.range(0,10000);
        if(c.first!=0&&(action==0||roll>=chance)){
            action=1;formation=0;
        }else{
            action=2;formation=1+int((rng.next()>>12)%(c.second>=12?6:4));
        }
        count=std::max(0,(action==1?c.first:c.second)-active);
        wait=0;sent=0;
    }
    // 8BF12B70 / 8BF12DE0. -1 means no submission this step, zero is
    // the valid first attack. Threshold pairs live at module offset 7760.
    int emit(float dt){
        if(sent>=count)return -1;
        wait-=dt;
        if(wait>0)return -1;
        if(!formation){
            ++sent;
            if(sent<count)wait+=3.f/count;
            return 0;
        }
        constexpr int routes[]={0,5,6,9,8};
        constexpr int split[][2]={{0,0},{1,1},{1,1},{1,2},{2,3},{2,3},{2,4},{3,5},{3,5},
            {3,6},{4,6},{4,6},{5,9},{5,9},{5,9},{5,10},{6,11},{6,11},{6,12},{7,13},
            {7,13},{7,14},{8,15},{8,15},{8,16},{9,17},{9,17},{9,18},{10,19},{10,19},
            {10,19},{11,20},{11,20}};
        auto [a,b]=split[count];
        int group=sent<a?0:sent<b?1:2;
        int route=formation==5?10+group:formation==6?12-group:routes[formation];
        if(++sent<count){
            float extra=0;
            if(formation>=5&&(sent==a||sent==b))
                extra=std::fma(float(group==0?11-a:9+a-b),.05f,enhanced?.18f:.28f);
            wait+=.05f+extra;
        }
        return route;
    }
    template<class D>void capture(D& d)const{
        for(int v:{action,formation,count,sent,detached,int(draws),int(enhanced)})d.add(v);
        d.real(wait);
    }
};
}

namespace raid23 {
struct FlyPaths {
    struct Point {float x=0,y=0;};
    Point anchor[9]{};
    float angle=0;
    void init(float x,float y,float left,float top,float right,float bottom){
        float mx=(left+right)*.5f,my=(top+bottom)*.5f;
        anchor[0]={x,y};anchor[1]={left,top};anchor[2]={mx,top};anchor[3]={right,top};
        anchor[4]={left,my};anchor[5]={right,my};
        anchor[6]={left,bottom};anchor[7]={mx,bottom};anchor[8]={right,bottom};
    }
    static float speed(int slot,int id){return id<10?400.f+15.f*(slot%5-2):400.f;}
    bool target(Point& p,int slot,int route,int index)const{
        constexpr int routes[][8]={
            {3,1,6,8,5,4,-1},{6,8,5,4,1,3,-1},{-1},{8,3,2,7,6,4,5,-1},
            {1,6,8,3,2,0,5,-1},{1,3,-1},{4,5,-1},{6,8,-1}};
        constexpr int order[]={3,0,1,4,2};
        if(route<5||route>12||index<0||index>=8)return false;
        int key=routes[route-5][index];
        if(key<0)return false;
        p=key?anchor[key]:Point{anchor[2].x,anchor[4].y};
        int rank=order[slot%5];
        float d=rank*14.f,off=(rank-2)*14.f;
        if(key==0){p.x+=off;p.y+=off;return true;}
        p.x+=key==3||key==8?-14.f*(slot%5):key==2||key==7?off:key==5?-d:d;
        if(key<=3)p.y+=d*.8f+12.f;
        else if(key<=5)p.y+=off*(route>=11?2.2f:1.5f);
        else p.y+=(route>=11?16.f:8.f)-d*(route>=11?1.3f:.8f);
        return true;
    }
    Point orbit(int slot)const{
        constexpr int lane[]={0,4,2,6,3,7,1,5};
        constexpr float radii[]={0,-32,16,54,48,0,-24,32,-16,24,-48,72};
        constexpr float halfPi=1.5707963267948966f;
        constexpr float phase[]={0,-2*halfPi,halfPi,-halfPi};
        int band=slot/4,k=slot%4;
        float theta=angle+phase[k]+lane[band]*(halfPi*.125f);
        float radius=std::fma(anchor[0].y-anchor[2].y,1.2f,radii[(band+k)%12]);
        return {std::fma(float(std::cos(double(theta))),radius,anchor[0].x),
                std::fma(-float(std::sin(double(theta))),radius,anchor[0].y)};
    }
};
}
