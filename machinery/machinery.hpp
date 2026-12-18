#pragma once
#include "../hazards/mechanisms.hpp"
#include <array>
#include <numbers>

namespace machinery20 {
using stage20::Mechanisms;
using topology19::Body;
using topology19::Terrain;

// SET children are at (0,0). Bind them to their actual preceding
// switch. Do not infer switch identity from the index of the filtered list.
struct Machines {
    enum Index {Bridge, Lift, Sluice};
    struct Link { int x=-1,y=-1; };
    std::array<Link,3> links{};
    // Each SET +elevator selects a 36-byte descriptor by index in the
    // original engine. Coordinates here come from the HIT2 shaft openings.
    struct Route {
        int center,top,bottom,pulley;
        bool parkedAtTop;
        static constexpr int wait=180;
        constexpr int travel()const{return (bottom-top)/4;}
        constexpr int period()const{return 2*(travel()+wait);}
        float level(int age)const{
            int t=std::max(age,0)%period();
            int frames=std::min(travel(),std::min(t,period()-wait-t));
            int offset=std::max(0,frames)*4;
            return float(parkedAtTop?top+offset:bottom-offset);
        }
    };
    inline static constexpr Route routes[]={{2616,224,1744,112,false},{3256,1200,1728,1168,true}};
    int route=0;
    const Route& lift()const{return routes[route];}
    bool visible(float x,float y,float w,float h)const{
        auto intersects=[&](int l,int t,int r,int b){return x<r&&x+w>l&&y<b&&y+h>t;};
        return (links[Lift].x>=0&&intersects(lift().center-72,lift().pulley-80,lift().center+72,lift().bottom+20))||
               (links[Bridge].x>=0&&intersects(1240,1016,1488,1220))||
               (links[Sluice].x>=0&&intersects(1096,1300,1730,1960));
    }
    explicit Machines(const stage18::Stage& stage) {
        Link parent;
        for(auto& request:stage.requests()){
            auto* p=std::get_if<stage18::Placed>(&request.body);
            if(!p)continue;
            const auto& n=request.raw_name;
            if(!p->depth)parent=request.enabled(false)&&n=="switch"?Link{p->origin.x,p->origin.y}:Link{};
            if(!request.enabled(false)||p->depth!=1||parent.x<0||p->origin.x||p->origin.y)continue;
            if(n=="+drawBridge")links[Bridge]=parent;
            if(n=="+elevator"){
                const auto& bytes=p->params;
                if(bytes.size()!=4||bytes[0]||bytes[1]||bytes[2]||bytes[3]>=std::size(routes)||links[Lift].x>=0)
                    throw std::invalid_argument("unknown elevator route");
                links[Lift]=parent;route=bytes[3];
            }
            if(n=="+sluice")links[Sluice]=parent;
        }
    }
    // Negative age means a visible inactive device.
    std::array<int,3> ages(const Mechanisms& props,int ticks) const {
        std::array<int,3> result{-1,-1,-1};
        for(auto& a:props.list)if(a.kind==stage20::Kind::Lever && a.start>=0){
            for(int i=0;i<3;++i)
                if(a.x==links[i].x && a.y==links[i].y)result[i]=ticks-a.start;
        }
        return result;
    }
    // The original bridge origin and fixed pulley are immediate operands in
    // sub_823B0530. A lowered platform spans the 112 px gap in HIT2.
    static constexpr float pivotX=1383,pivotY=1192;
    static float angle(int age) {
        float u=std::clamp(float(age)/90.f,0.f,1.f);
        return (1-u*u*(3-2*u))*(std::numbers::pi_v<float>*.5f);
    }
    static float cabin(int age){return routes[0].level(age);}
    static bool sealed(int age){return age<30;}
    void resolve(const Terrain& map,const Mechanisms& props,Body& b,float oldX,float oldY,
                 int ticks,bool drop=false) const {
        if(drop || b.vy<0)return;
        const float shaftX=float(lift().center);
        if((links[Lift].x<0||std::abs(b.x-shaftX)>45)&&
           (b.x<1257||b.x>1398||(links[Bridge].x<0&&links[Sluice].x<0)))return;
        auto t=ages(props,ticks);
        auto land=[&](float y){
            if(oldY<=y && b.y>=y){b.y=y;b.vy=0;b.grounded=true;}
        };
        if(links[Bridge].x>=0 && b.x>=1258 && b.x<1384 && b.y>1040 && b.y<1216){
            float theta=angle(t[Bridge]),c=std::cos(theta),s=std::sin(theta);
            float edge=pivotX+8*s;
            if(c>.25f && b.x>=edge-120*c-5 && b.x<=edge+5){
                float dx=std::clamp(edge-b.x,0.f,120*c);
                land(pivotY-8*c-dx*s/c);
            }
        }
        if(links[Sluice].x>=0 && sealed(t[Sluice]) && b.x>=1322 && b.x<=1398)land(1568);
        if(links[Lift].x<0 || std::abs(b.x-shaftX)>45)return;
        float previous=lift().level(t[Lift]-1),now=lift().level(t[Lift]);
        bool riding=std::abs(oldY-previous)<.1f && std::abs(oldX-shaftX)<=45;
        if(riding || (oldY<=previous && b.y>=now)){
            // Check the side ledges at the two shaft exits before carrying a rider.
            for(int side:{int(b.x)-6,int(b.x)+5})
                if(map.wall(side,int(now)-1)||map.wall(side,int(now)-36))return;
            b.y=now;b.vy=0;b.grounded=true;
        }
    }
    template<class Emit>
    void draw(const Mechanisms& props,int ticks,Emit emit) const {
        auto age=ages(props,ticks);
        auto sprite=[&](int action,float x,float y,int t=0,float radians=0){
            emit(action,t,x,y,1,radians);
        };
        if(links[Bridge].x>=0){
            float a=angle(age[Bridge]);
            sprite(1,1423,1054);
            float px=pivotX-96*std::cos(a),py=pivotY-96*std::sin(a);
            float dx=1423-px,dy=1054-py;
            int n=std::max(1,int(std::hypot(dx,dy)/11));
            float rotation=std::atan2(dy,dx)+std::numbers::pi_v<float>*.25f;
            for(int i=0;i<n;++i)sprite(2+(i&1),px+dx*i/n,py+dy*i/n,0,rotation);
            sprite(0,pivotX,pivotY,0,a);
            sprite(4,pivotX,pivotY);
        }
        if(links[Lift].x>=0){
            float y=lift().level(age[Lift]);
            float shaftX=float(lift().center);
            for(float top=lift().pulley-32;top<y-130;top+=16)sprite(19,shaftX,top);
            sprite(13,shaftX,lift().pulley);
            sprite(14,shaftX,y);
            sprite(15,shaftX,y);
            if(age[Lift]<0)sprite(16,shaftX,y);
            else if(age[Lift]<34)sprite(18,shaftX,y,age[Lift]);
            else if(lift().level(age[Lift]+1)!=y)sprite(16,shaftX,y);
        }
        if(links[Sluice].x>=0){
            int t=age[Sluice];
            // Original frame 50 is the decorative panel, 51 the outlet.
            int lift=std::clamp(t,0,30);
            if(lift<30){
                sprite(31,1328,1568+16*lift/30);
                sprite(32,1328,1568+80*lift/30);
            }
            int flow=t-30;
            float u=std::clamp(flow/240.f,0.f,1.f);
            for(int i=1;i<28;++i){
                if(i*8<=224*(1-u)-4)sprite(33,1104,1568-8*i);
                if(i*8<=224*u-4)sprite(34,1296,1904-8*i);
            }
            if(u<1)sprite(21,1104,1344+224*u,ticks);
            if(u>0)sprite(22,1296,1904-224*u,ticks);
            if(flow>=0 && flow<336){
                if(flow<30)sprite(23,1328,1568,flow);
                else if(flow<240)sprite(24,1328,1568,flow-30);
                else sprite(28,1328,1568,flow-240);
                if(flow>=30)sprite(20,1360,1904-224*u,flow-30);
            }
        }
    }
};
}
