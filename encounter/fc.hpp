#pragma once
// Native equivalents of the local FcDracula, FcDraFire and FcDraMaku routines.
// campaign/combat/fc_verify.py compares these directly against their PPC bodies.
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace fc24 {
struct Shot {float x,y,u,v;std::uint32_t left,flags;};
inline Shot fire(float x,float y,float facing,bool vertical,bool reverse,int i,int n){
    auto interpolate=[&](float a,float b){return std::fma(float(i),(b-a)/(n-1),a);};
    float speed=vertical?interpolate(700,500):interpolate(500,550);
    float angle=vertical?interpolate(-.87266f,-.26180f):interpolate(2.98451f,2.75762f);
    float accel=vertical?interpolate(100,10):interpolate(200,100);
    float u=float(std::cos(double(angle)))*speed*(reverse?-facing:facing);
    float v=-float(std::sin(double(angle)))*speed;
    auto bits=std::uint32_t(accel*256)|(vertical?0x80000000u:0u);
    return {x-8*facing,y-32,u,v,std::uint32_t(facing<0),bits};
}
struct Velocity {
    float u,v,cap,scale,elapsed;
    static Velocity launch(const Shot& b,bool maku){
        float len=std::sqrt(std::fma(b.v,b.v,b.u*b.u));
        if(!maku)return {b.u,b.v,len,(b.flags&65535)*(25.f/256),0};
        float inverse=len*len<1e-5f?0:1.f/len;
        return {b.u*inverse,b.v*inverse,len,50,0};
    }
    bool fireTick(const Shot& b,float dt){
        elapsed+=dt;
        if(elapsed>1.5f)return false;
        if(b.flags>>31)v=std::fma(-scale,dt,v);
        else u=std::fma(b.left?-scale:scale,dt,u);
        if(std::sqrt(std::fma(v,v,u*u))>=cap){
            float sq=std::fma(u,u,v*v);
            float inverse=sq<1e-5f?0:1.f/std::sqrt(sq);
            u=u*inverse*cap;v=v*inverse*cap;
        }
        return true;
    }
    bool makuTick(float dt){
        elapsed+=dt;
        if(elapsed>3.f)return false;
        scale=std::fmin(cap,std::fma(400.f,dt,scale));
        return true;
    }
};
}

namespace fc24 {
constexpr float step=1.f/60.f;
constexpr float pi2=6.283185482025146484375f;
constexpr float changeAt(int maximum){return float(maximum)*.6f;}
constexpr int cells(int left,int right){return (right-left+15)/16+1;}
constexpr int position(int left,int right,int cell){
    return std::clamp(left+cell*16,left+16,right-16);
}
struct Decision {
    int state=1,slot=0,facing=1,flags=0,variant=0;
    // sub_8BF149B8. The callback is deliberately injected. The game's random
    // stream is shared with unported game systems and has no native twin yet.
    template<class R> void first(R& rng,bool enhanced,bool transform,
            int left,int right,float x,float player,int dir){
        int n=cells(left,right);
        if(transform){state=5;return;}
        if(state==4){
            state=2;
            slot=std::clamp(rng.range(-2,n+2),0,n-1);
            facing=slot<4?1:slot>=n-4?-1:position(left,right,slot)<=player?1:-1;
            return;
        }
        if(state==2 && (dir>0?player<x:player>x) && (dir>0?slot>=4:slot<n-4)
                    && rng.range(0,10000)<(enhanced?8000:4000)){
            state=3;slot=dir>0?0:n-1;return;
        }
        state=4;flags=enhanced?17:1;
    }
    // sub_8BF14C58, including the two different distance tests, no repeats
    // of moves 6 and 7, and the independent variant draw for move 6.
    template<class R> void second(R& rng,bool remote,int left,int right,float x,float player){
        float dx=player-x;
        facing=dx>0?1:-1;
        bool room=(dx>0?x-left:right-x)>=64 && (dx>0?right-x:x-left)>=256;
        if(remote){state=10;return;}
        int chance=rng.range(0,10000);
        if(state==5){state=8;return;}
        if(state==9){state=7;return;}
        if((state==6||state==7||state==8)&&room&&chance<4000){state=9;return;}
        if((state==6||state==7)&&chance<(room?6400:4000)){state=8;return;}
        int threshold=std::min(9500,2000-int((std::abs(dx)/512)*-8000.f));
        int next=rng.range(0,10000)<threshold?7:6;
        state=next==state?8:next;
        if(state==6)variant=int((rng.next()>>12)%5);
    }
};
template<class Submit> inline void volley(float x,float y,int dir,bool enhanced,
                                         int flags,bool follow,Submit submit){
    const bool both=bool(flags&1)==follow;
    const int count=enhanced?7:5;
    if(both)for(int i=0;i<count;++i)submit(fire(x,y,float(dir),false,false,i,count));
    for(int i=0;i<count;++i)submit(fire(x,y,float(dir),true,both,i,count));
}
// sub_8BF15558 and sub_8BF125B8. Count down before firing, carry any
// fractional remainder into the next emission and rotate only after a volley.
struct Curtain {
    float x=0,y=0,angle=0,wait=0,remaining=0;
    int kind=0;
    int direction=1;
    bool active()const{return remaining>0;}
    void begin(float ox,float oy,int facing,int type,bool upright=true){
        if(active())return;
        x=ox;y=oy;direction=facing;kind=type;
        remaining=kind==2?2.f:3.f;wait=0;
        angle=upright?0.f:pi2*.25f;
    }
    static float wrap(float a){
        float f=a/pi2+.5f;
        return (f-std::floor(f)-.5f)*pi2;
    }
    template<class Submit>void tick(float dt,Submit submit){
        if(!active())return;
        wait-=dt;remaining-=dt;
        if(wait>0)return;
        {
            wait+=kind==2?.1f:kind==1?.15f:.2f;
            int count=kind==2?5:3;
            float speed=kind==2?700.f:kind==1?600.f:500.f;
            float theta=angle;
            for(int i=0;i<count;++i){
                float c=float(std::sin(double(theta))),s=float(std::cos(double(theta)));
                submit(Shot{std::fma(2.f,c,x),std::fma(-2.f,s,y),speed*c,-speed*s,
                            std::uint32_t(direction<0),kind==2?0x80000000u:0u});
                theta=wrap(theta+pi2/count);
            }
        }
        float spin=pi2*(kind==2?1.4f:1.6f);
        angle=wrap(std::fma(direction<0?spin:-spin,dt,angle));
    }
};
}

namespace fc24 {
// 8BF14100 charge step has no terrain dependencies until the landing check.
constexpr int hops(int variant){
    constexpr int chain[]={1,2,5,10,25};
    return chain[variant];
}
constexpr float hopSpeed(int chain,int dir){return (chain&3)==2?-dir*50.f:dir*80.f;}
struct Rush {
    float distance=0,climb=0;
    void velocity(float remaining,int facing,float dt,float& vx,float& vy) {
        vx=facing*(remaining>=160.f?800.f:std::fma((remaining-80.f)*.0125f,550.f,250.f));
        if(remaining<distance*.6f)climb=std::min(200.f,std::fma(300.f,dt,climb));
        vy=-climb;
        if(remaining<80.f){vx*=.4f;vy*=.9f;}
    }
};
// Values are PPC countdowns at a fixed 60 Hz. Computing them this way
// preserves e.g. .2f taking 13 decrements and 1.5f taking 91 increments.
constexpr int delay(float t){
    int n=0;
    while(t>0){t-=step;++n;}
    return n;
}
static_assert(delay(.3f)==18 && delay(.2f)==13 && delay(1.5f)==91);
struct Driver {
    Decision ai;
    Curtain curtain;
    Rush rush;
    int left=0,right=0,clock=0,phase=0,chain=0;
    float vx=0,vy=0;
    std::uint32_t draws=0;
    // Traced in local DLL_FcDracula: vtable 0x8BF01F30 slot 16 (offset 64)
    // is sub_8BF10068 (lbz r3,560(r3)); slot 15 (offset 60) is sub_8BF10060
    // (stb r4,560(r3)); constructor sub_8BF11550 clears +560.
    // The engine-side caller of the setter is still untraced.
    bool enhanced=false;
    template<class D> void capture(D& d)const{
        for(int i:{left,right,clock,phase,chain,int(draws),int(enhanced),ai.state,ai.slot,
                   ai.facing,ai.flags,ai.variant,curtain.kind,curtain.direction})d.add(i);
        for(float v:{vx,vy,rush.distance,rush.climb,curtain.x,curtain.y,curtain.angle,
                     curtain.wait,curtain.remaining})d.real(v);
    }
};
}
