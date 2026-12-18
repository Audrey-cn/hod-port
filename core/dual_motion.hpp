#pragma once

namespace dual25 {
struct Part {
    float x=0,y=0,rx=0,ry=0,vx=0,vy=0,ox=0,oy=0;
    int age=0,ttl=0,variant=0,index=0,kind=0;
    int nextHit=0,hits=0;
    // P27 R3: damage window, child destruction and visual survival are kept
    // separate. hitEnd closes damage for an age range while the part remains
    // live/drawable; destroyed removes a child immediately; ttl bounds only
    // the visual/child lifetime.
    int hitEnd=0x3fffffff;
    bool damageOpen=true;
    bool destroyed=false;
    bool live()const{return !destroyed&&age>=0&&age<ttl;}
    bool gone()const{return destroyed||age>=ttl;}
    bool ready()const{
        return live()&&damageOpen&&age>=nextHit&&age<hitEnd&&rx>0&&ry>0&&hits>0;
    }
    void destroy(){destroyed=true;damageOpen=false;hits=0;}
    void closeDamage(){damageOpen=false;}
};

// dllSoma 830AA078 uses two successive comparisons against 0.3 and 0.5 s.
// The following update (phase 3) issues the pair of class-11 shot requests.
inline constexpr int alignTicks=18,chargeTicks=30,releaseTick=alignTicks+chargeTicks+1;
struct Request {
    int skill,category,variant,mode,cue;
};
inline constexpr Request dispatch(int skill,bool lead,int gameId){
    // In Thousand Blades Jonathan is always variant zero.
    return {skill,11,int(skill==3?gameId!=3:!lead),int(skill==3),skill==8?27:18+skill};
}
inline constexpr bool canceled(unsigned prior,unsigned input){
    return ((prior^input)&input)!=0;
}
inline constexpr float alignX(float from,float to,int tick){
    if(tick<=0)return from;
    if(tick>=alignTicks)return to;
    const float a=tick/float(alignTicks);
    return from+(to-from)*(a*a);
}
} // namespace dual25
