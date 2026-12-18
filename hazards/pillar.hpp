#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace stage20 {
// P14/TU2 firePillar. One emitter owns all segments, the switch latch
// and the contact rectangle. No seat advances the emitter independently.
struct Pillar {
    static constexpr int dx[]={0,0,-1,1},dy[]={-1,1,0,0};
    int dir=0,x=0,y=0,length=0,rule=0,mode=0,signal=-1,through=0;
    bool initial=false,lit=false,requested=false,next=false;
    float hot=0,cold=0,elapsed=0,head=-1,tail=0;
    uint32_t seed=0;
    struct Segment {
        float travel=0,opacity=0,scale=0;
        int8_t jitter=0;
        uint8_t action=0;
        bool live=false,flip=false;
    };
    std::vector<Segment> plume;
    void configure(int px,int py,int type,int extent,int kind,bool on,float heat,float rest){
        dir=unsigned(type)<4?type:0;
        x=px+8*dx[dir];y=py+8*dy[dir];
        length=std::clamp(extent,0,4096);
        rule=unsigned(kind)<4?kind:0;
        initial=lit=requested=on;
        hot=heat>0?heat:rule==0||rule==2?1.f:0.f;
        cold=rest>0?rest:rule==0||rule==1?1.f:0.f;
        seed=0x6a09e667u^uint32_t(x)*0x9e3779b9u^uint32_t(y);
    }
    // 823901E8 and 823C31D8. Any nonzero HIT2 tile stops the scan.
    template<class Tile> void initialize(Tile tile){
        if(!length){
            int offset=(dx[dir]?x:y)&15;
            length=dx[dir]+dy[dir]>0?16-offset:offset;
            for(int i=1;length<512;++i){
                if(tile(x+i*16*dx[dir],y+i*16*dy[dir]))break;
                length+=16;
            }
            if(!length)length=16;
        }
        mode=lit?3:4;
        plume.resize((length+19)/20);
        for(int i=0;i<int(plume.size());++i)spawn(plume[i],float(i*20));
    }
    // Offset, flip and frame are visual only. Keep them local to this
    // emitter so the draw order and seat count can never perturb combat.
    uint32_t random(){seed=1664525u*seed+1013904223u;return seed>>8;}
    void spawn(Segment& s,float pos){
        s.action=uint8_t(random()%4);
        s.flip=bool(random()&16);
        s.jitter=int8_t(int(random()%5)-2);
        s.travel=pos;s.live=lit;
    }
    void send(bool level,int tick){signal=tick;next=level;}
    // 82390A28. Message 521 toggles. 522 carries an absolute level.
    void receive(int code,bool value){
        if(!rule)return;
        bool wanted=code==521?!requested:initial!=value;
        if(rule==3||(rule==1&&!wanted)||(rule==2&&wanted))requested=wanted;
    }
    // 82390590. Periodic mode keeps the fractional overrun. Switched
    // modes consume whole transitions, including separate on/off delays.
    void control(){
        elapsed+=1.f/60;
        bool changed=lit!=requested;
        switch(mode){
        case 3:
            if(rule==3){if(changed){elapsed=0;mode=6;}return;}
            if(rule==1?!changed:elapsed<hot)return;
            lit=false;mode=4;
            elapsed=rule?0:std::fma(-float(int(elapsed/hot)),hot,elapsed);
            break;
        case 4:
            if(rule==3){if(changed){elapsed=0;mode=5;}return;}
            if(rule==2?!changed:elapsed<cold)return;
            lit=true;mode=3;
            elapsed=rule?0:std::fma(-float(int(elapsed/cold)),cold,elapsed);
            break;
        case 5: if(elapsed>=cold){elapsed=0;lit=true;mode=3;}break;
        case 6: if(elapsed>=hot){elapsed=0;lit=false;mode=4;}break;
        }
    }
    // 82391448. 300 px/s, sampled in 20 px steps; each tip fades over
    // the final 64 px. Stragglers remain hazardous after the jet stops.
    void step(){
        control();
        float hi=-1,lo=99999;
        for(auto& s:plume){
            s.travel+=(1.f/60)*300.f;
            float excess=s.travel-(length-64);
            if(excess>=64){spawn(s,excess-64);excess=s.travel-(length-64);}
            if(excess>=0){
                float ratio=excess/64;
                s.opacity=1-ratio;s.scale=std::fma(-ratio,.9f,1.f);
            }else{
                s.opacity=s.travel<25.6f?std::fma(s.travel/25.6f,.8f,.2f):1;
                s.scale=1;
            }
            if(!s.live)continue;
            hi=std::max(hi,std::fma(s.scale,64.f,s.travel));lo=std::min(lo,s.travel);
        }
        head=std::min(float(length),hi);tail=lit?10.f:std::max(10.f,lo);
    }
    void advance(int tick){
        while(through<tick){
            ++through;
            if(signal>=0&&signal<=through){receive(522,next);signal=-1;}
            step();
        }
    }
    struct Box {float x1,y1,x2,y2;};
    Box box()const{
        if(head<=tail)return {};
        return {x+dx[dir]*head+dy[dir]*14, y+dy[dir]*head-dx[dir]*14,
                x+dx[dir]*tail-dy[dir]*14, y+dy[dir]*tail+dx[dir]*14};
    }
    bool hits(float px,float py,int top,int height)const{
        if(head<=tail)return false;
        auto b=box();
        return px+6>std::min(b.x1,b.x2)&&px-6<std::max(b.x1,b.x2)
            &&py-top+height>std::min(b.y1,b.y2)&&py-top<std::max(b.y1,b.y2);
    }
};
}
