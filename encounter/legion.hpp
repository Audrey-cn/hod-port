#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace raid23 {
// DLL_Region. Coordinates point down with 0 on arm 0, +Y.
// Rotations, lengths and advances use float32 just like the PPC entries.
struct Legion {
    static constexpr float pi=3.14159274101257324f;
    static constexpr float dt=1.f/60;
    static constexpr int all=511;
    struct Weights {
        int left=5000,right=5000;
        template<class R>int pick(R& r,bool enhanced,float hp,float maximum){
            bool sweep=false;
            if(enhanced||hp<maximum*.5f){
                sweep=r.range(0,left+right)<left;
                int shift=sweep?-1000:1000;
                left=std::clamp(left+shift,0,10000);
                right=std::clamp(right-shift,0,10000);
            }
            if(sweep)return 0;
            return r.range(0,30000)<20000?1:2;
        }
    } weights;
    // One mouth per tentacle. The laser reports completion through the
    // corresponding byte in the owner's acknowledgement array.
    struct Ray {
        int pose=0,phase=0;
        float length=0,opacity=0,wait=0;
        void start(){*this={92,0,0,0,.03f};}
        bool tick(float delta){
            if(!pose)return false;
            if(phase==0){
                wait-=delta;
                if(wait<0){
                    wait=.03f;
                    if(pose==95)phase=1;
                    else ++pose;
                }
            }else if(phase==1){
                length=std::fma(delta,1560.f,length);
                opacity=std::fma(delta,3.2f,opacity);
                if(opacity>=1){opacity=1;phase=2;}
            }else if(phase==2){
                length=std::fma(delta,260.f,length);
                opacity=std::fma(-delta,7.f,opacity);
                if(opacity<=0){*this={};return true;}
            }
            return false;
        }
    };
    struct Arm {
        float phase=0,clock=0,mouthTime=0;
        float ax=0,ay=0,angle=0,dx=0,dy=0,radius=0;
        int pose=8,direction=1,mouth=57;
        Ray ray;
        // 42F8 computes the root, rotating muzzle and launch point from
        // the same phase. Odd and even arms are in quadrature.
        void orient(int index,float spin){
            float theta=std::fma(float(index),pi*.25f,-spin)+pi*.5f;
            int root=(index==2||index==6)?23:28;
            ax=root*float(std::cos(double(theta)));
            ay=root*float(std::sin(double(theta)));
            float swing=float((index&1)?std::sin(double(phase)):std::cos(double(phase)))*.34906587f;
            angle=std::fma(-swing,.58823526f,theta);
            dx=float(std::cos(double(angle)));dy=float(std::sin(double(angle)));
            radius=root+60.f;
        }
        void advance(int i,float spin,float delta,int& opening,int& closing){
            phase=std::fma(delta,pi,phase);
            if(phase>=2*pi)phase-=2*pi;
            orient(i,spin);
            if((clock+=delta)>.1f){
                clock=0;pose+=direction;
                if(pose>=14||pose<=8)direction=-direction;
            }
            int bit=1<<i;
            if((opening&bit) && (mouthTime+=delta)>.2f){
                mouthTime=0;
                if(++mouth>=59)opening&=~bit;
            }
            if((closing&bit)&&!(opening&bit)&&(mouthTime+=delta)>.2f){
                mouthTime=0;
                if(--mouth<=57)closing&=~bit;
            }
        }
    } arms[8];
    std::uint32_t draws=0;
    int mask=0,opening=0,closing=0,finished=0,slot=0,mode=-1,state=0,serial=0,done=0;
    float idle=.6f,spin=0,wait=0,emitClock=0,bob=0,plate[9]{};
    bool odd=false,alternate=false,enhanced=false,active=false;
    void reset(int maxHp){
        constexpr int poses[]={13,12,11,10,9,10,11,12};
        for(int i=0;i<8;++i){
            arms[i].pose=poses[i];arms[i].direction=i%2?-1:1;arms[i].orient(i,0);
        }
        for(auto& part:plate)part=maxHp*.2f;
    }
    void hit(int part,int amount,int hp,int maximum){
        if(part>=0&&part<9){
            plate[part]=std::max(0.f,plate[part]-amount);
            if(plate[part]<=0)mask|=1<<part;
        }
        // 22C0 forces a full break strictly below half, including plate 8.
        if(hp<maximum*.5f){
            mask=all;
            for(auto& part:plate)part=0;
        }
    }
    static int sector(float dx,float dy){
        float angle=float(std::atan2(double(dx),double(dy)));
        if(angle<0)angle+=pi*2;
        float n=std::fma(pi*.25f,.5f,pi*2-angle);
        float lo=0,hi=pi*.25f;
        for(int i=0;i<8;++i){
            if(lo<=n&&n<hi)return i;
            lo+=pi*.25f;hi+=pi*.25f;
            if(lo>=pi*2)lo-=pi*2;
            if(hi>=pi*2)hi-=pi*2;
        }
        return -1;
    }
    template<class R>int choose(R& rng,int target,float hp,float maximum){
        slot=std::max(0,target);
        if(mask==all)return weights.pick(rng,enhanced,hp,maximum);
        if(target<0||!(mask&(1<<slot)))return 5;
        int next=alternate?3:4;alternate=!alternate;return next;
    }
    void begin(int id){
        active=true;mode=id;state=0;wait=0;
    }
    // 39D0. The heading crosses the bound before reversing. Do not
    // truncate it to the bound or the return volley will be one tick early.
    template<class Submit>void sweep(float delta,Submit submit){
        int group=odd?170:85;
        if(state==0){closing=0;wait=1;spin=0;state=14;emitClock=0;opening=group;}
        if(state==14){
            wait-=delta;
            if(wait>0||opening)return;
            wait=0;state=15;
        }else if(state==15){
            spin=std::fma(delta,.52359879f,spin);
            if(spin>2.3561945f)state=16;
        }else if(state==16){
            spin=std::fma(-delta,.52359879f,spin);
            if(spin<=0){spin=0;wait=1;state=17;closing=group;}
        }else if(state==17){
            wait-=delta;
            if(wait<=0&&!closing){active=false;odd=!odd;}
        }
        if(state==15||state==16){
            emitClock+=delta;
            if(emitClock>.05f){
                emitClock-=.05f;
                for(int i=odd?1:0;i<8;i+=2)submit(100,i);
            }
        }
    }
    void collect(){
        for(int i=0;i<8;++i)if(finished&(1<<i)){
            closing|=1<<i;++done;
        }
        finished=0;
    }
    template<class Submit>void sequence(float delta,Submit submit){
        if(!state){serial=done=opening=closing=0;state=10;}
        switch(state){
        case 10:opening|=1<<serial;wait=.5f;state=11;break;
        case 11:
            wait-=delta;
            if(!(opening&(1<<serial))){submit(6,serial);state=12;}
            break;
        case 12:
            wait-=delta;
            if(wait<=0){collect();wait=.5f;state=++serial>=8?13:10;}
            break;
        case 13:collect();if(done>=8&&!opening)active=false;break;
        }
    }
    template<class Submit>void single(float delta,Submit submit){
        int bit=1<<slot;
        if(!state){opening|=bit;closing=0;wait=0;state=2;}
        switch(state){
        case 2:if(!(opening&bit)){wait=1;state=3;}break;
        case 3:wait-=delta;if(wait<=0){submit(6,slot);state=4;}break;
        case 4:if(finished&bit){finished&=~bit;closing|=bit;opening=0;state=5;}break;
        case 5:if(!(closing&bit))active=false;break;
        }
    }
    template<class Submit>void flame(float delta,Submit submit){
        int bit=1<<slot;
        if(!state){opening|=bit;closing=0;wait=0;state=6;}
        switch(state){
        case 6:if(!(opening&bit)){wait=1;state=7;}break;
        case 7:wait-=delta;if(wait<=0){wait=2;emitClock=0;state=8;}break;
        case 8:
            emitClock+=delta;wait-=delta;
            if(emitClock>.05f){emitClock-=.05f;submit(100,slot);}
            if(wait<=0){closing|=bit;opening=0;state=9;}
            break;
        case 9:if(!(closing&bit))active=false;break;
        }
    }
    template<class Submit>void step(float delta,Submit submit){
        if(active)switch(mode){
        case 0:sweep(delta,submit);break;
        case 1:sequence(delta,submit);break;
        case 2:case 3:single(delta,submit);break;
        case 4:flame(delta,submit);break;
        case 5:
            if(!state){wait=2;emitClock=enhanced?.4f:.6f;state=1;}
            if((emitClock-=delta)<0){
                emitClock=enhanced?.4f:.6f;
                // 4968 drops the submission while the attack flag is set.
            }
            if((wait-=delta)<0)active=false;
            break;
        }
        for(int i=0;i<8;++i){
            arms[i].advance(i,spin,delta,opening,closing);
            if(arms[i].ray.tick(delta))finished|=1<<i;
        }
    }
    template<class D>void capture(D& d)const{
        for(int i:{int(draws),weights.left,weights.right,mask,opening,closing,finished,slot,
            mode,state,serial,done,int(odd),int(alternate),int(enhanced),int(active)})d.add(i);
        for(float f:{idle,spin,wait,emitClock,bob})d.real(f);
        for(auto f:plate)d.real(f);
        for(const auto& a:arms){
            for(int i:{a.pose,a.direction,a.mouth,a.ray.pose,a.ray.phase})d.add(i);
            for(float f:{a.phase,a.clock,a.mouthTime,a.angle,a.ax,a.ay,a.dx,a.dy,a.radius,
                        a.ray.opacity,a.ray.wait,a.ray.length})d.real(f);
        }
    }
};
}
