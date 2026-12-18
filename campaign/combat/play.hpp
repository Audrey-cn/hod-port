#pragma once
#include "../scene.hpp"
#include <algorithm>
#include <filesystem>
#include <stdexcept>

namespace campaign {
using namespace native19;
using ch1::Tape;
inline Play fresh(int stage){return journey::start(stage,false,journey::standard(stage));}
struct Run {
    Play p;
    Tape tape;
    unsigned last=0;
    explicit Run(int stage):p(fresh(stage)){}
    void step(unsigned down){
        if(p.frozen())throw std::logic_error("advance after freeze");
        ch1::advance(p,down,last);
        tape.push_back(down);last=down;
    }
    void apply(const Tape& t){for(unsigned m:t)step(m);}
    bool inside()const{return p.raid.inRoom(p.map,p.foot.x,p.foot.y);}
};
inline int gold(const Play& p){
    for(int i=0;i<int(p.props.list.size());++i){
        auto& o=p.props.list[i];
        if(o.kind==stage20::Kind::Chest&&o.type==4)return i;
    }
    throw std::runtime_error("missing gold chest");
}
}
