#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <bit>
#include <array>
#include "rng.hpp"

namespace raid23 {
// Original move-selection models recovered from the local TU2 default.xex.
// The PPC bodies are compared directly by campaign/combat/select_verify.py.
// - asyu:  sub_82261F98 (chosen action id stored at object+62512, queued
//          handler at +62508, close/behind overrides, transition handler
//          +62496 = 0x82262798 only emits the transition, not the decision).
// - puppet: sub_822AF728 (action-state priority and the auto-attack timer that
//          chooses event 6 or 7 from a 0..100 random draw; 40.0 threshold
//          when +63100 is clear, 0.0 when set).
// The small helper predicates are injected so the same inputs can be driven
// from the host probe and from the Android port.
struct SelectStream {
    // Deterministic stream kept for the lifetime of an encounter. The original
    // RNG object returned by sub_825C09A8 is persistent: decisions never
    // re-seed from the clock. next() matches the raw 32-bit draw; range()
    // follows sub_825C0958 -> sub_825C0858: draw>>7 (25 bits), reject values
    // above 1<<24, scale by 2^-24, fma into [a,b] and clamp at b.
    std::uint64_t key=0;
    std::uint32_t ordinal=0;
    std::uint32_t next(){ return std::uint32_t(reward23::splitmix64(key+ordinal++)); }
    float unit(){
        for(;;){
            std::uint32_t bits=next()>>7;
            if(bits>0x1000000u)continue;
            return float(bits)*5.960464477539063e-08f;
        }
    }
    float range(float a,float b){
        float r=std::fma(unit(),b-a,a);
        return r>b?b:r;
    }
    // sub_825C08C8(lo,hi,id): one persistent raw draw, rotl16 & 0x7fffffff,
    // remainder of (hi-lo), plus lo. hi<=lo returns lo without consuming a
    // draw? The original still queries the RNG only inside the hi>lo branch
    // after loading, so keep the draw unconditional to match its call order.
    int intRange(int lo,int hi){
        std::uint32_t draw=next();
        std::uint32_t v=((draw<<16)|(draw>>16))&0x7fffffffu;
        if(hi<=lo)return lo;
        return lo+int(v%std::uint32_t(hi-lo));
    }
};

struct SelectRng {
    // Abstract RNG adapter: next() returns one 32-bit draw, range() returns a
    // uniform float in [a,b).
    template<class R> static std::uint32_t next(R& r){ return r.next(); }
};

struct AsyuSelection {
    // Constants from the TU2 image: 0x821C4524=50, 0x821D8F34=40, 0x821DB888=180.
    static constexpr float nearThreshold=40.f;
    static constexpr float midThreshold=50.f;
    static constexpr float farThreshold=180.f;
    static constexpr std::uint32_t handler0=0x822624B8u;
    static constexpr std::uint32_t handler2=0x822626C8u;
    static constexpr std::uint32_t handler3=0x82262798u;
    static constexpr std::uint32_t handler4=0x82262878u;
    static constexpr std::uint32_t handler5=0x82262A30u;
    static constexpr std::uint32_t handler6=0x82262B50u;
    static constexpr std::uint32_t handler7=0x82263F08u;
    static constexpr std::uint32_t handler8=0x82264850u;
    static constexpr std::uint32_t handler9=0x82264BE0u;
    static std::uint32_t handler(int action){
        switch(action){
        case 0:return handler0;case 2:return handler2;case 3:return handler3;
        case 4:return handler4;case 5:return handler5;case 6:return handler6;
        case 7:return handler7;case 8:return handler8;case 9:return handler9;
        default:return handler4;
        }
    }
    static int handlerId(std::uint32_t address){
        switch(address){
        case handler0:return 0;case handler2:return 2;case handler3:return 3;
        case handler4:return 4;case handler5:return 5;case handler6:return 6;
        case handler7:return 7;case handler8:return 8;case handler9:return 9;
        default:return -1;
        }
    }
    // sub_82266318 / sub_822663C8: facing(+62480) * (targetX - ownX) > 0.
    static bool facesTarget(float facing,float ownX,float targetX){
        return facing*(targetX-ownX)>0.f;
    }
    struct Decision {
        int action=0;
        std::uint32_t queued=0;      // object+62508 after close/behind overrides
        std::uint32_t savedClose=0;  // object+62564 when close override applied
        std::uint32_t savedBehind=0; // object+62568 when behind override applied
        std::uint32_t active=0;      // object+62496 (transition handler)
        bool close=false, behind=false;
    };
    // state: current action id (object+62512); found: sub_82266630 result;
    // sameRoom: sub_82266250 result; inFront: sub_82266318()!=0;
    // targetFront: sub_822663C8(targetId)!=0 (early branch only).
    // range(a,b) must match sub_825C0958 (uniform float range).
    template<class R>
    static Decision select(int state,bool found,bool sameRoom,float ownX,float targetX,
                           bool inFront,bool targetFront,R& rng){
        Decision d;
        bool close=false, behind=false;
        if(state!=6 && found){
            std::uint32_t draw=SelectRng::next(rng);
            if(((draw>>3)%100u)<30u){
                d.action=6;
                close=false;
                behind=!targetFront;
                goto finish;
            }
        }
        {
            float dist;
            if(sameRoom){
                dist=std::fabs(targetX-ownX);
            }else{
                float r=rng.range(-128.f,128.f);
                dist=std::fabs(r);
            }
            std::uint32_t draw=SelectRng::next(rng);
            int pick=int((draw>>3)%3u);
            float threshold;
            if(pick==0){
                if(state==9){d.action=8;threshold=nearThreshold;}
                else{d.action=9;threshold=farThreshold;}
            }else if(pick==1){
                if(state==8){d.action=7;threshold=midThreshold;}
                else{d.action=8;threshold=nearThreshold;}
            }else{
                if(state==7){d.action=9;threshold=farThreshold;}
                else{d.action=7;threshold=midThreshold;}
            }
            close=dist>threshold;
            behind=!inFront;
        }
finish:
        d.close=close;d.behind=behind;
        d.queued=handler(d.action);
        if(close){d.savedClose=d.queued;d.queued=handler4;}
        if(behind){d.savedBehind=d.queued;d.queued=handler5;}
        d.active=handler3; // 0x82262798 transition handler
        return d;
    }
};

struct PuppetSelection {
    // sub_822AF728 priority/decision subset. Action ids are the state ids
    // passed to sub_822AFBD8; the auto-attack timer uses uniform(0,100) with a
    // 40.0 threshold (or 0.0 when object+63100 is set).
    struct Inputs {
        bool gate=false;        // +62392 != 0
        bool force11=false;     // +62405 != 0
        bool env=false;         // sub_8245CF08()!=0 && +466==0
        int state=0;            // +62376
        bool flag62868=false;   // +62868 (set when hp/max <= 0.75)
        bool flag62869=false;   // +62869
        std::uint32_t target=0; // +63228
        int count=0;            // +63248
        bool timerActive=false; // +63076 != 0
        bool timerRunning=false;// +63077 != 0
        float accum=0.f,interval=0.f; // +63080, +63084
        bool hard=false;        // +63100 != 0
        int pending=0;          // +63088 (-1 none)
        bool flag63205=false;   // +63205
        bool targetValid=false; // target precheck passes (missing entity table entry passes, dead rejects)
        int distBucket=-1;      // sub_822B5D48 result 0..3 or -1
        bool fastInterval=false;      // sub_82223348()->+4036 != 0 -> 0.5
        bool noExtraInterval=true;    // !sub_8243F6D0() adds 1.0 when false
    };
    struct Outputs {
        int action=-1;          // r4 passed to sub_822AFBD8 (-1 none)
        int stateBefore=-1;     // written state before the action call
        float accum=0.f,interval=0.f;
        int pending=0;
        bool flag62868=false,flag62869=false,flag63205=false;
        bool timerRunning=false;
        int count=0;
        int bucket=-1;
        bool rejected=false;    // pre-bucket event-7 reject branch ran
    };
    // sub_822B5D48: nearest of up to four candidate slot positions whose
    // vector length is in [20,110] (initial best 120). Missing candidates or
    // out-of-range distances return -1; otherwise the slot index 0..3.
    struct Candidate {bool valid=false;float x=0.f,y=0.f;};
    static constexpr float bucketMin=20.f;   // 0x820F8CDC
    static constexpr float bucketMax=110.f;  // 0x821F2AD0
    static int distanceBucket(float ownX,float ownY,const Candidate* slots,int n){
        int best=-1;
        float bestDistance=120.f; // 0x821C3110 initial r11
        for(int i=0;i<n&&i<4;++i){
            if(!slots[i].valid)continue;
            float dx=slots[i].x-ownX,dy=slots[i].y-ownY;
            float d=std::sqrt(dx*dx+dy*dy);
            if(d<bucketMin||d>bucketMax||d>=bestDistance)continue;
            bestDistance=d;best=i;
        }
        return best;
    }
    template<class R>
    static Outputs step(Inputs in,float dt,R& rng){
        Outputs o;
        o.accum=in.accum;o.interval=in.interval;o.pending=in.pending;
        o.flag62868=in.flag62868;o.flag62869=in.flag62869;
        o.flag63205=in.flag63205;o.count=in.count;
        o.timerRunning=in.timerRunning;
        if(!in.gate)return o;
        if(in.force11){o.action=8;o.stateBefore=11;return o;}
        if(in.env){o.action=9;return o;}
        if(in.state==4||in.state==6||in.state==7){o.action=3;return o;}
        if(in.flag62868&&!in.flag62869&&in.target!=0&&in.count==0){
            o.action=5;o.flag62869=true;
            return o;
        }
        if(in.timerActive&&in.timerRunning){
            float a=in.accum+dt;
            o.accum=a;
            if(a>=in.interval){
                float roll=rng.range(0.f,100.f);
                o.pending=roll<(in.hard?0.f:40.f)?6:7;
                o.accum=0.f;
                o.timerRunning=false; // stb +63077=0
                o.interval=in.fastInterval?0.5f:rng.range(1.f,2.f);
                if(!in.noExtraInterval)o.interval+=1.f;
            }
        }
        if(o.pending==6){o.action=6;o.pending=-1;return o;}
        if(o.pending==7){
            if(!(in.target!=0&&in.targetValid&&in.count<3&&!in.flag63205)){
                // loc_822AFA90: clear +63205, track targets, reset counters.
                o.flag63205=false;o.count=0;o.flag62869=false;
                o.rejected=true;
                return o;
            }
            int bucket=in.distBucket;
            o.bucket=bucket;
            if(bucket<0||bucket>3)return o; // pending 7 stays queued
            o.action=7;o.flag62869=false;o.pending=-1;o.count=in.count+1;
        }
        return o;
    }
};

// Last (stage 2) selection model recovered from TU2 sub_822A67D0
// (base chase/threshold logic, persistent object flags +63325/6326/6327/
// +63330/63331/62730, counters +63348/63352/63356 and the 35/50-roll
// branches). Coordinates: bx/by is the boss position, px/py the stored aim
// point +62484/+62488, tx/ty the stored target point +62476/+62468. The
// original gate helpers sub_8243F6D0/82441B00/82441F48 set state=1 and require
// flag +63329; with the single-player values used by the host differential
// this matches the PPC body bit for bit.
struct LastSelection {
    struct State {
        bool f25=true,f26=false,f27=false,f30=false,f31=true,f730=false;
        int c48=0,c52=0,c56=0;
    };
    struct Inputs {
        float bx=0,by=0,px=0,py=0,tx=0,ty=0;
        int state=1;
        bool gate=true,enabled=true;
    };
    static constexpr float scale=std::bit_cast<float>(std::uint32_t(0x3b46980c));
    static bool inBox(float bx,float by,float px,float py,double x1,double y1,double x2,double y2){
        double ax=bx,ay=by,bx2=px,by2=py;
        return bx2>=ax+x1&&bx2<=ax+x2&&by2>=ay+y1&&by2<=ay+y2;
    }
    template<class R>
    static int step(State& st,const Inputs& in,R& rng){
        int state=in.state;
        if(in.gate){
            state=1;
            if(!in.enabled)return -1;
        }
        const float bx=in.bx,by=in.by,px=in.px,py=in.py,tx=in.tx,ty=in.ty;
        float diff=px-bx;
        if(diff<0.f)diff=-diff;
        int b=int(diff*scale);
        if(b>4)b=4;
        if(b<1)b=1;
        int cat=0;
        if(ty<700.f||tx>3000.f)cat=2;
        else if(ty<1050.f||tx>2650.f)cat=1;
        else if(ty<1400.f||tx>2350.f)cat=3;
        if(inBox(bx,by,px,py,-550,-1250,350,-900)&&(st.f26||st.f27)&&state!=11)cat=4;
        int nxt=-1;
        if(cat==4){
            st.f26=st.f27=false;st.c48+=1;nxt=11;
        }else if(cat==2){
            nxt=2*b+(bx<=1875.f?1:0);
        }else if(cat==3){
            if(bx<1875.f){
                if(px<bx)nxt=10;
                else if(px<2350.f){
                    int r=rng.intRange(0,2);
                    nxt=(r==0)?2*b+3:2*b+1;
                }else nxt=2*b+1;
            }else if(bx==1875.f){
                nxt=10;
            }else{
                if(px>bx)nxt=10;
                else if(px==bx){
                    if(bx<2350.f){
                        int r=rng.intRange(0,2);
                        nxt=(r==0)?2*b+3:2*b+1;
                    }else nxt=2*b+1;
                }else{
                    if(px<=1400.f)nxt=2*b;
                    else{
                        int r=rng.intRange(0,2);
                        nxt=(r==0)?2*b+2:2*b;
                    }
                }
            }
        }else if(cat==1){
            if(bx>1875.f){
                if(px<bx)nxt=2*b;
                else if(px==bx)nxt=2*b+1;
                else{
                    int r=rng.intRange(0,10000)%100;
                    nxt=(r<=50)?0:10;
                }
            }else if(bx==1875.f){
                rng.intRange(0,10000);nxt=10;
            }else{
                if(px>=bx)nxt=2*b+1;
                else if(bx<=1170.f){
                    rng.intRange(0,10000);
                    int d2=rng.intRange(0,2);
                    st.f25=false;
                    bool hit=inBox(bx,by,px,py,-500,0,0,400);
                    bool f31hit=inBox(bx,by,px,py,-300,-300,0,0);
                    int base=hit?17:3;
                    if(st.f730){
                        int r=rng.intRange(0,5);
                        if(r==0){
                            int r2=rng.intRange(0,2);
                            nxt=(r2==0)?3:5;st.c56=0;
                        }else if(bx>700.f&&f31hit&&st.f31){
                            int r3=rng.intRange(0,100);
                            if(r3<=50){nxt=14;st.c52+=1;}
                            else{nxt=15;st.c52+=1;st.c56+=1;}
                        }else{nxt=base;st.c56=0;}
                    }else if(st.f30&&d2==0){
                        int r=rng.intRange(0,2);
                        nxt=(r==0)?5:7;st.c56=0;
                    }else if(bx>700.f&&f31hit&&st.f31){
                        int r3=rng.intRange(0,100);
                        if(r3<=50){nxt=14;st.c52+=1;}
                        else{nxt=15;st.c52+=1;st.c56+=1;}
                    }else{nxt=base;st.c56=0;}
                }else{
                    rng.intRange(0,10000);nxt=10;
                }
            }
        }else{
            bool r1=inBox(bx,by,px,py,-300,-300,50,0);
            bool r2=inBox(bx,by,px,py,-400,100,300,400);
            bool r3=inBox(bx,by,px,py,-500,0,0,400);
            if(r1||r2||r3){
                int a=rng.intRange(0,100);
                if(a<=30)nxt=2*b+(px>=bx?1:0);
                else if(r1&&bx>700.f){
                    int bb=rng.intRange(0,100);
                    int threshold=st.c56*20;
                    if(bb>threshold){st.c56+=1;nxt=15;}
                    else{st.c56=std::max(0,st.c56-1);nxt=14;}
                }else if(r3){
                    nxt=17;st.c56=0;
                }else{
                    nxt=16;st.c56=0;
                }
            }else{
                if(px<bx){
                    if(px<=1875.f)nxt=2*b;
                    else{
                        int r=rng.intRange(0,2);
                        nxt=(r==0)?2*b+2:2*b;
                    }
                }else{
                    if(px<1875.f){
                        int r=rng.intRange(0,2);
                        nxt=(r==0)?2*b+3:2*b+1;
                    }else nxt=2*b+1;
                }
            }
        }
        return nxt;
    }
};
// Death (stage 4) selection model recovered from TU2 sub_822BC260 (state 1
// attack queue + precondition gates) and sub_822BC028 (state transition).
// The body is compared against the original PPC function by
// campaign/combat/death_verify.py. The queue starts as 0..count-1 and is
// transposed count times with raw RNG draws modulo count; count is 6 when the
// fast flag is set or hp <= half, otherwise 5. Every selection waits for the
// 1.0 s decision timer, consumes one raw draw and passes only when
// (draw>>8) % ((b64244?6:5)-1) != 0. Values 0..5 map to states 4,5,6,7(if
// |tx-bx|<128),8(if active and geometric gate),9; b64244 selects the event
// variant used by sub_822BBB88.
struct DeathSelection {
    struct State {
        std::array<std::uint32_t,6> queue={0,1,2,3,4,5};
        int qidx=0;
        float timer=0.f;
    };
    struct Inputs {
        float bx=0,by=0,tx=0,ty=0;
        bool b64244=false;      // object+64244 event bit
        bool active=false;      // object+62392
        bool gate=true;
        bool targetMatch=true;  // entity id / direction precondition
        bool fast=false;        // session+4036
        float hp=1.f,maxHp=1.f;
        float bbb88=0.f;        // sub_822BBB88() result for b64244 branch
    };
    struct Output {
        int state=0;            // next attack state 4..9, 0 = none
        bool selected=false;
        int draws=0;
    };
    template<class R>
    static Output step(State& s,const Inputs& in,float dt,R& rng){
        Output o;
        s.timer+=dt;
        if(s.qidx==0){
            int count=(in.fast||in.hp<=in.maxHp*0.5f)?6:5;
            for(int i=0;i<count;++i)s.queue[i]=std::uint32_t(i);
            for(int i=0;i<count;++i){
                std::uint32_t raw=SelectRng::next(rng);++o.draws;
                int rem=int(raw%std::uint32_t(count));
                std::swap(s.queue[i],s.queue[rem]);
            }
            s.qidx=count-1;
        }
        if(!in.targetMatch)return o;
        if(!(s.timer>1.0f))return o;
        s.timer=0.f;
        std::uint32_t raw=SelectRng::next(rng);++o.draws;
        int div=(in.b64244?6:5)-1;
        if(((raw>>8)%std::uint32_t(div))==0)return o;
        if(!in.gate)return o;
        std::uint32_t val=s.queue[s.qidx];
        int nxt=0;
        if(val==0)nxt=4;
        else if(val==1)nxt=5;
        else if(val==2)nxt=6;
        else if(val==3){
            if(std::fabs(in.tx-in.bx)<128.f)nxt=7;
        }else if(val==4){
            if(in.active){
                if(!in.b64244){
                    if(in.ty>in.by&&std::fabs(in.tx-in.bx)>32.f)nxt=8;
                }else{
                    if(in.bbb88>in.by&&std::fabs(in.ty-in.by)>32.f)nxt=8;
                }
            }
        }else if(val==5)nxt=9;
        if(nxt){
            --s.qidx;
            o.state=nxt;o.selected=true;
        }
        return o;
    }
};

// Brau (stage 3) pattern selection model recovered from TU2 sub_8226AD30
// (phase 0..2 dispatcher) and sub_82269360 (state/fire setup; gate-clear
// branch). Phase 0 sets animation state 3; phase 1 rolls the 0..2 pattern
// with intRange(0,1000)%3, fills the 20-entry random table with
// intRange(0,1000) and sets animation state 4..6; phase 2 rolls
// intRange(0,2) to choose state 2 or 1. The model matches the original PPC
// bodies in campaign/combat/brau_verify.py for the gate-clear branch.
struct BrauSelection {
    struct State {
        int phase=0;        // object+62624
        int pattern=0;      // object+62780
        int animState=0;    // object+62372
        float timer=0.f;    // object+62588
        int table[20]={};   // object+62824 random offsets
    };
    struct Inputs {
        bool byte62384=false; // object+62384
    };
    struct Output {
        bool selected=false;
        int pattern=-1;
        int state=0;
        int draws=0;
    };
    template<class R>
    static Output step(State& s,const Inputs& in,R& rng){
        Output o;
        if(s.phase==0){
            if(s.timer>0.f)return o;
            s.animState=in.byte62384?7:3;
            s.phase=1;
            return o;
        }
        if(s.phase==1){
            if(s.timer>0.f)return o;
            int roll=rng.intRange(0,1000)%3;++o.draws;
            for(int i=0;i<20;++i){s.table[i]=rng.intRange(0,1000);++o.draws;}
            s.animState=in.byte62384?7:(4+roll);s.phase=2;
            o.selected=true;o.pattern=roll;o.state=s.animState;
            return o;
        }
        s.phase=0;
        int r=rng.intRange(0,2);++o.draws;
        s.animState=in.byte62384?7:((r==0)?2:1);
        o.state=s.animState;
        return o;
    }
};

}
