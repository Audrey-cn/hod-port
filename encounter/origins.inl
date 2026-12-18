#pragma once
namespace raid23 {
// The native seed is local to the encounter. Every decision consumes only
// the draws used by that branch. No player advances this stream separately.
struct RaidDraws {
    std::uint64_t key;
    std::uint32_t& ordinal;
    std::uint32_t next(){return std::uint32_t(reward23::splitmix64(key+ordinal++));}
    int range(int a,int b){return a+int((std::uint64_t(next())*std::uint32_t(b-a))>>32);}
};

inline void Encounter::originSubmit(const fc24::Shot& s,bool maku){
    for(auto& b:shots)if(!b.life){
        auto v=fc24::Velocity::launch(s,maku);
        float k=maku?v.scale:1.f;
        b={s.x,s.y,(v.u*k)*fc24::step,(v.v*k)*fc24::step,0,maku?181:91,
           maku?Shot::Maku:Shot::Fire,v,s.left,s.flags};
        ++fired;
        return;
    }
}

inline void Encounter::originChoose(float px){
    auto& a=fc.ai;
    RaidDraws rng{(std::uint64_t(hard)<<63)|std::uint64_t(stage),fc.draws};
    if(form)a.second(rng,false,fc.left,fc.right,x,px);
    else a.first(rng,fc.enhanced,false,fc.left,fc.right,x,px,dir);
    fc.phase=0;fc.clock=0;fc.vx=0;fc.vy=0;
    focusX=px;
    if(form)dir=a.facing;
    ++turn;
    switch(a.state){
    case 2:case 3:{
        int pos=fc24::position(fc.left,fc.right,a.slot);
        float duration=fc.enhanced?1.f:1.5f;
        fc.vx=a.state==2?(pos-x)/duration:(pos<x?-400.f:400.f);
        enter(State::Casting,fc24::delay(duration));
        break;
    }
    case 4:{
        // OPD sequence 3 first displays pose 4 after 31 ticks.
        int pose4=detail::steps[detail::clip(stage,1).offset].end;
        int trigger=pose4+fc24::delay(.3f);
        int last=trigger+((a.flags&16)?fc24::delay(.2f):0);
        enter(State::Casting,last+fc24::delay(1.5f)+fc24::delay(.5f)+1,1);
        signal.emit(time,trigger);
        break;
    }
    case 8:{
        int trigger=duration(stage,4)+fc24::delay(fc.enhanced?1.f:1.5f);
        enter(State::Casting,trigger,1);
        signal.emit(time,trigger);
        break;
    }
    case 6:case 7:case 9:{
        // The five two-bit hop sequences are at DLL offset 7468.
        fc.chain=a.state==6?fc24::hops(a.variant):1;
        enter(State::Casting,0,a.state==9?2:3);
        break;
    }
    }
}

// Action-local velocities come from 8BF13888, 8BF13B78 and 8BF14100.
// Flight uses the native terrain adapter. The Xbox common collision and
// acceleration callbacks and their exact order are still under review.
inline void Encounter::originMove(){
    const int move=fc.ai.state;
    const bool charge=move==9;
    const float dt=fc24::step;
    if(action==5)age%=duration(stage,action);
    else age=std::min(age,duration(stage,action)-1);
    if(fc.phase==0){
        if(!charge&&++fc.clock<duration(stage,6))return; // OPD 6 (17 + 27)
        fc.vx=charge?-dir*120.f:move==7?dir*120.f:fc24::hopSpeed(fc.chain,dir);
        fc.vy=charge?-150.f:move==7?-300.f:-200.f;
        fc.phase=1;
    }
    if(fc.phase==2){
        if(--fc.clock>0)return;
        fc.rush={dir>0?fc.right-x:x-fc.left,0};
        fc.phase=3;
    }
    if(fc.phase==3){
        float remaining=dir>0?fc.right-x:x-fc.left;
        fc.rush.velocity(remaining,dir,dt,fc.vx,fc.vy);
        if(remaining<80)fc.phase=4;
    }
    if(fc.phase==5){
        if(--fc.clock>0)return;
        if(move==6&&(fc.chain>>=2)){
            fc.clock=0;fc.phase=0;action=6;age=0;return;
        }
        enter(State::Recover,fc24::delay(.5f)+1);
        return;
    }
    float nx=std::fma(fc.vx,dt,x);
    x=std::clamp(nx,float(fc.left+16),float(fc.right-16));
    if(nx!=x)fc.vx=charge?0.f:-fc.vx;
    y=std::fma(fc.vy,dt,y);
    if(fc.phase!=3)fc.vy+=.235f*60.f;
    if(move==7 && fc.vy>=0 && action!=9){
        // sub_8BF13B78 waits for the half-second apex pose before the
        // landing callback is polled, even if native gravity lands sooner.
        if(action==6){action=7;age=0;}
        if(age>=fc24::delay(.5f)){action=9;age=0;}
        if(y>=baseY){y=baseY;fc.vy=0;fc.vx=0;}
        return;
    }
    if(y<baseY||fc.vy<0)return;
    x=float(int(x));y=baseY;fc.vx=fc.vy=0;
    if(charge&&fc.phase==1){
        fc.clock=fc24::delay(fc.enhanced?.2f:.4f);
        fc.phase=2;
    }else{
        if(!charge){action=8;age=0;}
        fc.clock=move==6?12:move==7?24:30;
        fc.phase=5;
    }
}

inline void Encounter::originTick(float px){
    auto& a=fc.ai;
    if(state==State::Waiting||state==State::Recover){
        if(a.state==1)dir=px>x?1:px<x?-1:dir;
        if(time>=deadline)originChoose(px);
        return;
    }
    if(state!=State::Casting)return;
    switch(a.state){
    case 2:case 3:{
        float pos=float(fc24::position(fc.left,fc.right,a.slot));
        if(a.state==2){
            x=std::clamp(std::fma(fc.vx,fc24::step,x),float(fc.left+16),float(fc.right-16));
            if(time<deadline)return;
            x=pos;dir=a.facing;
            enter(State::Recover,fc24::delay(.5f)+1);
        }else{
            float next=std::fma(fc.vx,fc24::step,x);
            if((pos-x)*(pos-next)>0){x=next;return;}
            x=pos;enter(State::Recover,fc24::delay(1.f)+fc24::delay(.5f)+1);
        }
        break;
    }
    case 4:
        // The cast is non-looping. Hold the last key during the fade.
        age=std::min(age,duration(stage,action)-1);
        if(signal.consume(time)){
            fc24::volley(x,y,dir,fc.enhanced,a.flags,fc.phase!=0,
                         [&](const fc24::Shot& s){originSubmit(s,false);});
            if(!fc.phase&&(a.flags&16))signal.emit(time,fc24::delay(.2f));
            ++fc.phase;
        }
        if(time>=deadline)enter(State::Recover,fc24::delay(.5f)+1);
        break;
    case 8:
        age=std::min(age,duration(stage,action)-1);
        if(signal.consume(time))fc.curtain.begin(x+dir*8,y-44,dir,int(fc.enhanced));
        if(time>=deadline&&!fc.curtain.active()){
            enter(State::Recover,fc24::delay(.5f)+1);
            return;
        }
        fc.curtain.tick(fc24::step,[&](const fc24::Shot& s){originSubmit(s,true);});
        break;
    case 6:case 7:case 9:originMove();break;
    }
}
}
