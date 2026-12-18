#pragma once
#include "room.hpp"
#include <deque>
namespace lan24 {
// Store the *samples*, not just a count. A press, its release and a second
// press during one Wi-Fi pause belong to distinct simulation ticks. A retry
// of a posted command must not latch its edges onto the next tick.
struct Pace {
    std::deque<native19::Input> samples;
    int peak=0;
    void push(native19::Input v){
        // A real timeout tears down Room. Bound memory if throughput stays
        // below target for minutes, retaining new edges at the tail.
        if(samples.size()>=360){
            v.pressed|=samples.back().pressed;samples.back()=v;
        }else samples.push_back(v);
        peak=std::max(peak,int(samples.size())-1);
    }
    template<class R> bool advance(R& room){
        if(samples.empty())return false;
        auto& next=samples.front();
        if(!room.step(next)){next.pressed=0;return false;}
        samples.pop_front();return true;
    }
};
}
