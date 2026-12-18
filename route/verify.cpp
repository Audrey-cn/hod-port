// A fresh Play, one mask per tick. No planner state is consulted.
#include "route.hpp"
#include <bit>
#include <string_view>

using namespace ch1;

static void require(bool ok,const char* why){
    if(!ok)throw std::runtime_error(why);
}

// Optional arm64 input, compatible with ../replay.sh followed by our text tape.
static std::vector<uint8_t> chunk(){
    uint32_t n=0;
    for(int i=0;i<4;++i){
        int c=std::cin.get();
        require(c!=EOF,"missing stage size");
        n=n*256+unsigned(c);
    }
    require(n>0 && n<=4*1024*1024,"stage size");
    std::vector<uint8_t> v(n);
    require(bool(std::cin.read(reinterpret_cast<char*>(v.data()),n)),"truncated stage");
    return v;
}

static Play streamed(){
    auto set=chunk();
    auto hit=chunk();
    return Play(set,hit);
}

static int verify(Play p,const Tape& tape){
    constexpr unsigned rooms[]={47,41,33,34,35,22,21,20,16,17,14,10,6,7,1,2,3,4};
    size_t seen=0;
    uint64_t hash=0xcbf29ce484222325ULL;
    auto mix=[&](uint32_t word){hash=(hash^word)*0x100000001b3ULL;};
    auto mark=[&](const char* what){
        std::cout<<std::fixed<<std::setprecision(3)<<what<<" t="<<p.ticks<<" room="<<room(p)
                 <<" x="<<p.foot.x<<" y="<<p.foot.y<<" hp="<<p.hp<<" kills="<<p.score
                 <<" boss="<<p.boss.hp<<" active="<<p.boss.active<<'\n';
    };
    bool first=false,second=false;
    int launches=0,damage=0;
    unsigned last=0;
    const int full=p.hp;
    const bool trace=std::getenv("TRACE")!=nullptr;
    for(size_t i=0;i<tape.size();++i){
        auto& b=p.foot;
        const float x=b.x,y=b.y;
        int hook=p.props.hook;
        const bool active=p.boss.active;
        advance(p,tape[i],last);
        last=tape[i];
        require(p.ticks==int(i+1)&&!p.frozen(),"halted or skipped tick");
        require(std::abs(x-b.x)<=8&&std::abs(y-b.y)<=12,"unexpected position discontinuity");
        const unsigned r=room(p);
        if(seen<std::size(rooms)&&r==rooms[seen]){
            ++seen;
            mark("enter");
        }
        if(p.floors.supports(b)){
            if(!first&&r==41){first=true;mark("rider");}
            if(!second&&r==16){second=true;mark("rider");}
        }
        if(hook>=0 && p.props.hook<0 && p.props.launch>0){
            ++launches;
            mark("launch");
        }
        if(active!=p.boss.active)mark("boss");
        if(p.events&native19::Damage){++damage;mark("damage");}
        if(trace)log(p);
        mix(last);mix(p.ticks);mix(r);
        mix(std::bit_cast<uint32_t>(b.x));mix(std::bit_cast<uint32_t>(b.y));
        mix(std::bit_cast<uint32_t>(b.vx));mix(std::bit_cast<uint32_t>(b.vy));
        mix(b.grounded);mix(p.hp);mix(p.mp);mix(p.score);mix(p.events);
        mix(p.props.hook);mix(p.props.launch);mix(p.attack);mix(p.jumps);
        mix(p.boss.active);mix(p.boss.hp);mix(static_cast<unsigned>(p.boss.phase()));
    }
    mark("finish");
    std::cout<<"rooms="<<seen<<" launches="<<launches<<" damage="<<damage
             <<" digest="<<std::hex<<std::setw(16)<<std::setfill('0')<<hash<<'\n';
    require(seen==std::size(rooms)&&first&&second&&launches>=5,"missing route milestones");
    require(room(p)==4 && p.foot.grounded && p.foot.y==364 && p.foot.x>=3088 && p.foot.x<3536,
            "not standing on first boss floor");
    require(p.boss.active&&p.boss.floorIntact(364)&&p.boss.hp==p.boss.maxHp&&p.boss.hp>0,
            "boss did not activate intact");
    require(p.hp==full&&!damage&&p.score>=1,"lost no-damage or combat regression");
    return 0;
}

int main(int argc,char** argv) try {
    bool stream=argc==2&&std::string_view(argv[1])=="--stream";
    require(stream || argc==1,"usage: verify [--stream] < to_fafni.rle");
    auto p=stream?streamed():start();
    auto tape=read(std::cin);
    return verify(std::move(p),tape);
} catch(const std::exception& e) {
    std::cerr<<"route failed: "<<e.what()<<'\n';
    return 1;
}
