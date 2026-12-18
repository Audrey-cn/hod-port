#pragma once
#include <cstdint>
#include <initializer_list>
namespace raid23 {
// Ryukotsu shot descriptor/lifecycle rules from dllshotFumaRyukotsuShot
// vtable 0x85401DC0 slots 14/17/18 (and slot 16 tail-calling slot 18).
// type is the original descriptor type id (2/4/5); aux is +804.
struct RyuShotDesc {
    int type=0,anim=0;
    std::uint32_t flags=0;
    float param=0;
};
struct RyuShotRules {
    static bool aliveSlot14(int type){return type>=3&&type<=5;}
    static bool aliveSlot17(int type){return type>=2&&type<=4;}
    static bool aliveSlot18(int type,int aux){
        return type==2||((type==3||type==4)&&aux<=0);
    }
};
// DLL_Ryukotsu 1B38, 1FF8, 3138, 3A38, 4140. The next choice depends
// on the preceding action, streak, facing and teleport/pattern byte.
struct Ryu {
    std::uint32_t draws=0;
    int phase=0,last=0,streak=0,variant=0,facing=-1,pose=0,frame=0;
    int angles[3]{};
    float velocity=0,lift=0;
    bool enhanced=false;
    static int form(float hp,float maximum){
        return hp<=maximum*.6f?2:hp<=maximum*.8f?1:0;
    }
    template<class R>int choose(R& random,float px,float x,float hp,float maximum){
        facing=px>x?1:-1;
        int action=0;
        if(phase<2){
            if(!phase&&last==2&&streak<=1)action=2;
            else if(phase&&(last==2||last==3))action=streak>1?1:5-last;
            else{
                unsigned n=phase?3:4;
                action=int((random.next()>>3)%n)+1;
                if(action==last)action=action%int(n)+1;
                if(!phase&&action==3)variant=int(random.next()&7);
            }
            if(phase?action>=2:action==2)++streak;
            else streak=0;
        }else{
            if(px>x)action=3;
            else{
                facing=(random.next()%1000<700)?-1:1;
                if(x<4055)facing=-facing;
                if(last==4)action=variant==1?3:2;
                else if(last==3)action=enhanced&&hp<maximum*.4f&&!streak?3:1;
                else if(last==2){
                    action=x<4055?1:random.next()%1000<500?3:4;
                    if(streak==0){
                        if(random.next()%1000<(enhanced?300u:800u))action=2;
                    }else if(streak==1&&!enhanced&&random.next()%1000<100)action=2;
                }else{
                    auto r=random.next()%1000;
                    action=r<100?1:r<500?2:r<750?3:4;
                }
            }
            streak=action==last?streak+1:0;
        }
        last=action;
        return action;
    }
    template<class D>void capture(D& d)const{
        for(int v:{int(draws),phase,last,streak,variant,facing,pose,frame,int(enhanced)})d.add(v);
        for(int v:angles)d.add(v);
        d.real(velocity);d.real(lift);
    }
};
}
