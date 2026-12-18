#include "route.hpp"
#include <unordered_set>
using namespace ch1;

struct Goal {
    int x,y,rx,ry,budget;
    bool ground,strike,magnet,allowHit;
    bool reached(const Play& p)const{
        return (!ground || p.foot.grounded) && std::abs(p.foot.x-x)<=rx && std::abs(p.foot.y-y)<=ry;
    }
    float distance(const Play& p) const {
        auto& b=p.foot;
        float dx=std::abs(b.x-x),dy=std::abs(b.y-y);
        return std::max(0.f,dx-rx)+.76f*std::max(0.f,dy-ry)+.05f*(dx+dy)
              +(ground&&!b.grounded?5.f:0.f)+p.stagger*1.5f+(303-p.hp)*(allowHit?.2f:1.f);
    }
};

struct Action {
    unsigned held,press;
    unsigned mask(int i)const{return held|(i==0?press:0);}
};
struct Node {
    Play p;
    Tape t;
    unsigned last;
};
struct Child {
    float cost;
    size_t from;
    Action a;
    uint64_t key;
};
// Nodes in one beam share the same tick and hence moving-platform phase.
// The key only prunes similar candidates. Each retained node owns an exact Play.
static uint64_t key(const Play& p,unsigned m){
    auto& b=p.foot;
    uint64_t k=(uint64_t(int(b.x/8))<<10)+int(b.y/10);
    k=k*32+int(16+b.vy);
    k=k*4+p.jumps;
    k=k*2+b.grounded;
    k=k*2+(p.dir>0);
    k=k*4+(p.immune/30);
    k=k*2+(p.stagger>0);
    k=k*4+(p.attack<0?0:p.attack/10+1);
    k=k*2+!!(m&512);
    return k;
}

static bool plan(Node& root,const Goal& g,int width,int step) {
    std::vector<Node> active(width,root),next(width,root);
    size_t count=1;
    auto p=root.p;
    std::vector<Child> choices;
    const int initialHP=p.hp;
    float best=g.distance(p);
    for(int time=0;time<g.budget;time+=step) {
        int span=std::min(step,g.budget-time);
        choices.clear();
        for(size_t i=0;i<count;++i) {
            const auto& s=active[i];
            for(unsigned m:{0u,128u,64u,512u,640u,576u}){
                if((m&512u)&&!g.magnet)continue;
                for(unsigned a:{0u,1u,2u,3u}){
                    if((a&2u)&&(!g.strike||s.p.attack>=0))continue;
                    if((a&1u)&&s.p.jumps>=2&&!g.magnet)continue;
                    p=s.p;
                    Action act{m,a};
                    unsigned last=s.last;
                    for(int j=0;j<span;++j){
                        unsigned mask=act.mask(j);
                        advance(p,mask,last);last=mask;
                        if(p.frozen()||(!g.allowHit&&p.hp<initialHP))break;
                        if(g.reached(p)){
                            root=s;
                            root.p=p;root.last=last;
                            for(int h=0;h<=j;++h)root.t.push_back(act.mask(h));
                            return true;
                        }
                    }
                    if(p.frozen()||(!g.allowHit&&p.hp<initialHP))continue;
                    choices.push_back({g.distance(p),i,act,key(p,m)});
                }
            }
        }
        if(choices.empty())break;
        std::stable_sort(choices.begin(),choices.end(),[](auto& a,auto& b){return a.cost<b.cost;});
        std::unordered_set<uint64_t> seen;
        count=0;
        for(auto& c:choices){
            if(!seen.insert(c.key).second)continue;
            auto& n=next[count++];
            n=active[c.from];
            for(int j=0;j<span;++j){
                unsigned mask=c.a.mask(j);
                advance(n.p,mask,n.last);n.last=mask;
                n.t.push_back(mask);
            }
            if(c.cost<best){best=c.cost;root=n;}
            if(count==next.size())break;
        }
        next.swap(active);
    }
    return false;
}

int main(int argc,char** argv) try {
    Node root{start(),read(std::cin),0};
    for(auto m:root.t){
        advance(root.p,m,root.last);
        root.last=m;
        if(std::getenv("TRACE")&&((root.p.ticks%10)==0||root.p.events))log(root.p);
        if(root.p.ended())throw std::runtime_error("prefix ended early");
    }
    if(argc==1){log(root.p);return 0;}
    std::ifstream f(argv[1]);
    if(!f)throw std::runtime_error(argv[1]);
    std::string line;
    while(std::getline(f,line)){
        std::istringstream row(line);
        row>>std::ws;
        if(row.eof()||row.peek()=='#')continue;
        Goal g{};
        std::string mode;
        int width=24,step=11;
        if(!(row>>g.x>>g.y>>g.rx>>g.ry>>g.budget>>mode))throw std::runtime_error("bad goal: "+line);
        row>>std::ws;
        if(!row.eof()&&!(row>>width>>step))throw std::runtime_error("bad goal options: "+line);
        if(width<1||width>512||step<1||step>120||g.budget<1||g.budget>108000||g.rx<0||g.ry<0||
           mode.find_first_not_of("gshm-")!=std::string::npos)throw std::runtime_error("bad goal: "+line);
        auto has=[&](char c){return mode.find(c)!=std::string::npos;};
        g.ground=has('g');g.strike=has('s');g.magnet=has('m');g.allowHit=has('h');
        bool ok=plan(root,g,width,step);
        if(!ok)std::cerr<<"Closest to "<<line<<": ";
        log(root.p);
        if(!ok){write(std::cout,root.t);return 2;}
    }
    write(std::cout,root.t);
} catch(const std::exception& e){
    std::cerr<<"plan failed: "<<e.what()<<'\n';
    return 1;
}
