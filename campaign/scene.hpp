#pragma once
#include "../route/route.hpp"
namespace journey {
using namespace native19;
struct Equipment {int hero,weapon,armor,skill;};
inline Equipment standard(int i){
    if(i==7)return {0,191,722,1655};
    if(i==5||i==6||i==9)return {1,193,722,i==5?1855:1852};
    return {0,191,722,1674};
}
inline Play start(int stage,bool hard,Equipment g){
    if(stage<1||stage>10)throw std::runtime_error("invalid stage");
    std::string key=world22::worlds[stage].key;
    Play p(ch1::asset((key+(hard?"_set_hard.dat":"_set.dat")).c_str()),ch1::asset((key+"_hit.hit2").c_str()),hard,stage,g.hero);
    if(!p.gear.restore(g.hero,g.weapon,g.armor,g.skill))throw std::runtime_error("invalid loadout");
    p.preview=p.gear;return p;
}
}
