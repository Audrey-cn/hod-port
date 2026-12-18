#pragma once
#include "room.hpp"
#include <algorithm>
#include <deque>
namespace lan24 {
// Store the *samples*, not just a count. A press, its release and a second
// press during one Wi-Fi pause belong to distinct simulation ticks. A retry
// of a posted command must not latch its edges onto the next tick.
// Consecutive neutral samples are run-length packed; every pressed edge stays
// an individual sample so retry clearing cannot alter another sample.
struct Pace {
    // Bounded logical sample backlog. A recoverable burst below this limit is
    // absorbed at 60 Hz and caught up by the caller's up-to-3 step burst. When
    // full, callers MUST stop generating new samples (backpressure) instead of
    // dropping, merging, or skipping a logical tick. 120 samples = 2 s at
    // 60 Hz; this is the explicit sustained-overload bound.
    static constexpr uint32_t capacity=120;
    struct Run { native19::Input sample; uint32_t count=1; };
    struct Store {
        std::deque<Run> runs;
        uint32_t total=0;
        bool empty() const { return total==0; }
        size_t size() const { return total; }
    } samples;
    int peak=0;
    uint32_t rejected=0;
    // R6 shared adaptive sampling. Small recoverable queues (normal jitter,
    // short bursts) keep the existing 60 Hz sample clock and catch-up burst.
    // Once the queue reaches adaptiveThreshold, stop pre-sampling stale wall
    // inputs and keep one live lookahead sample instead: that lookahead lets
    // the network worker schedule the next canonical turn in the same display
    // frame as the normal path (throughput/digest/edge order unchanged), but
    // queued input age stays bounded instead of growing to ~120 samples /
    // several seconds. No prediction, drop, merge or logical tick skip.
    static constexpr size_t adaptiveThreshold=12;
    bool adaptive=false;
    // Hold at most one sampling credit. Display refresh must not change the
    // logical rate after a long stall, even when every peer renders at 90 Hz.
    int64_t adaptiveLast=0,adaptiveCredit=0;
    bool adaptiveDue(int64_t now){
        constexpr int64_t unit=1000000000;
        if(!adaptiveLast){adaptiveLast=now;adaptiveCredit=60;return samples.empty();}
        if(now>adaptiveLast){
            adaptiveCredit=std::min(unit*2-1,adaptiveCredit+std::min<int64_t>(now-adaptiveLast,unit)*60);
            adaptiveLast=now;
        }
        if(!samples.empty()||adaptiveCredit<unit)return false;
        adaptiveCredit-=unit;
        return true;
    }
    uint64_t adaptive_holds=0;
    void updateAdaptive(){
        if(!adaptive&&samples.total>=adaptiveThreshold)adaptive=true;
    }
    bool canSample(const Room& room){
        (void)room;
        updateAdaptive();
        if(adaptive){
            if(samples.empty())return true;
            ++adaptive_holds;
            return false;
        }
        return !full();
    }
    bool full() const { return samples.total>=capacity; }
    size_t room() const { return samples.total>=capacity?0:size_t(capacity-samples.total); }
    static bool same(const native19::Input& a,const native19::Input& b){
        return a.x==b.x&&a.y==b.y&&a.down==b.down&&a.pressed==b.pressed;
    }
    bool push(native19::Input v){
        if(full()){++rejected;return false;}
        if(v.pressed==0&&!samples.runs.empty()&&samples.runs.back().sample.pressed==0&&
           same(samples.runs.back().sample,v))
            ++samples.runs.back().count;
        else
            samples.runs.push_back({v,1});
        ++samples.total;
        peak=std::max(peak,int(samples.total)-1);
        return true;
    }
    template<class R> bool advance(R& room){
        if(samples.empty())return false;
        auto& run=samples.runs.front();
        auto next=run.sample;
        if(!room.step(next)){run.sample.pressed=0;return false;}
        if(--run.count==0)samples.runs.pop_front();
        --samples.total;
        return true;
    }
};
}
