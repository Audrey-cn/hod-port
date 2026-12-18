#pragma once
#include "../app/runtime.hpp"
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace ch1 {
using native19::Play;
inline auto asset(const char* name) {
    const char* root=std::getenv("STAGE");
    std::string path=std::string(root?root:"../private/assets")+"/"+name;
    std::ifstream in(path,std::ios::binary);
    if(!in)throw std::runtime_error(path);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in),{});
}
inline Play start(){
    return Play(asset("stage00_00_set.dat"),asset("stage00_00_hit.hit2"));
}
using Tape=std::vector<unsigned>;
inline Tape read(std::istream& in) {
    Tape t;
    std::string line;
    while(std::getline(in,line)){
        std::istringstream row(line);
        row>>std::ws;
        if(row.eof()||row.peek()=='#')continue;
        unsigned n,mask;
        std::string extra;
        if(!(row>>n>>mask) || (row>>extra && extra[0]!='#') || !n || n>108000-t.size() ||
            mask&~(1u|2u|16u|64u|128u|256u|512u|1024u|2048u|4096u) || ((mask&192)==192) || ((mask&768)==768))
            throw std::runtime_error("bad input: "+line);
        t.insert(t.end(),n,mask);
    }
    return t;
}
inline void write(std::ostream& out,const Tape& t){
    for(size_t i=0,j;i<t.size();i=j){
        j=i+1;
        while(j<t.size()&&t[j]==t[i])++j;
        out<<(j-i)<<" "<<t[i]<<"\n";
    }
}
inline unsigned room(const Play& p){return p.map.room(int(p.foot.x),int(p.foot.y)-1);}
inline void advance(Play& p,unsigned mask,unsigned last) {
    p.events=0;
    p.tick(native19::unpack(mask,mask&~last));
}
inline void log(const Play& p) {
    const auto& b=p.foot;
    std::cerr<<std::fixed<<std::setprecision(1)<<p.ticks<<" r"<<room(p)<<" ("<<b.x<<", "<<b.y<<") vy="<<b.vy
             <<" j"<<p.jumps<<(b.grounded?p.floors.supports(b)?" rider":" ground":b.ceiling?" ceiling":" air")
             <<(b.wall?" wall":"")<<" hp="<<p.hp<<" score="<<p.score<<"\n";
}
}
