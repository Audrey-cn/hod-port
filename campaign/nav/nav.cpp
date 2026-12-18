// Host-only search. Every actual candidate is advanced by the input path.
#include "../scene.hpp"
#include <queue>
#include <unordered_map>
#include <map>
using namespace ch1;
using K=stage20::Kind;
static int env(const char* name,int d=0){auto s=std::getenv(name);return s?std::atoi(s):d;}
static bool sliding=false,attacking=false;
static Play boot(int stage){
    if(stage<=0||stage>10)throw std::runtime_error("stage index");
    auto kit=journey::standard(stage);
    kit.skill=env("SKILL",kit.skill);
    return journey::start(stage,false,kit);
}
struct Goal{
    int x=0,y=0,rx=-1,ry=-1;
    bool accept(const Play& p,float px,float py,int margin=0)const{
        if(rx>=0)return std::abs(px-x)<=rx+margin&&std::abs(py-y)<=ry+margin;
        return p.raid.inRoom(p.map,px,py);
    }
};
struct Map{
    Goal goal;
    int w,h;
    static constexpr int inf=10000000;
    std::vector<int> cost,next;
    std::vector<bool> air;
    std::unordered_multimap<int,int> portals;
    int idx(int x,int y)const{return std::clamp(x/16,0,w-1)+std::clamp((y-1)/16,0,h-1)*w;}
    int x(int i)const{return 16*(i%w)+8;}
    int y(int i)const{return 16*(i/w)+16;}
    Map(const Play& p,Goal g):goal(g),w(p.map.width()/16),h(p.map.height()/16),cost(w*h,inf),next(w*h,-1),air(w*h){
        using Row=std::pair<int,int>;
        std::priority_queue<Row,std::vector<Row>,std::greater<Row>> q;
        if(env("INFO")){
            for(auto& a:p.walls.list)std::cerr<<"wall "<<a.x<<","<<a.y<<" "<<a.width()<<"x"<<a.height()<<" broken="<<a.brokenAt<<"\n";
            for(auto& e:p.field.objects)std::cerr<<"enemy "<<world22::species[e.kind].name<<" "<<e.x<<","<<e.y<<" hp:"<<e.hp<<" r"<<int(p.map.room(e.x,e.y-12))<<"\n";
        }
        for(int i=0;i<w*h;i++){
            int ax=x(i),ay=y(i);
            auto clear=[&](int yy){return !p.map.wall(ax,yy)||(attacking&&p.walls.solid(ax,yy));};
            air[i]=clear(ay-1)&&(sliding||(clear(ay-17)&&clear(ay-36)));
            if(air[i]&&goal.accept(p,ax,ay,8)){cost[i]=0;q.push({0,i});}
        }
        for(auto& a:p.props.list){
            if(env("INFO")&&(a.kind==K::Hook||a.kind==K::Gate||a.kind==K::Lever||a.kind==K::Plate||a.kind==K::EnemyLock||a.kind==K::Horizontal))
                std::cerr<<"prop "<<int(a.kind)<<" at "<<a.x<<","<<a.y<<" parent="<<a.parent<<" start="<<a.start<<"\n";
            if(a.kind!=K::Mirror&&a.kind!=K::Painting&&a.kind!=K::Frame)continue;
            // Only estimate an edge here. Activation requires an actual press in advance().
            int tx=a.targetX,ty=a.targetY;
            if(a.kind!=K::Mirror){
                auto* other=p.props.exitFor(a);if(!other)continue;
                tx=int(other->x);ty=int(other->y)+(other->kind==K::Frame?80:0);
            }
            auto fy=p.map.floor(tx,ty-16,ty+20);
            if(!fy)continue;
            int dst=idx(tx,*fy),src=idx(a.x,a.y+(a.kind==K::Frame?80:0));
            if(env("INFO"))std::cerr<<"portal "<<int(a.kind)<<" "<<x(src)<<","<<y(src)<<" => "<<x(dst)<<","<<y(dst)<<"\n";
            if(air[dst]&&air[src]&&!env("NOWARP"))portals.emplace(dst,src);
        }
        while(!q.empty()){
            auto [d,i]=q.top();q.pop();if(cost[i]!=d)continue;
            auto relax=[&](int u,int n){
                if(u>=0&&u<w*h&&air[u]&&cost[u]>d+n){cost[u]=d+n;next[u]=i;q.push({cost[u],u});}
            };
            for(int k:{1,-1})if(std::abs(x(i+k)-x(i))==16)relax(i+k,16);
            relax(i-w,8);relax(i+w,12);
            auto [a,b]=portals.equal_range(i);for(;a!=b;++a)relax(a->second,12);
        }
    }
    int cell(float px,float py)const{
        int i=idx(int(px),int(py+.01f));
        if(cost[i]<inf)return i;
        for(int d:{-w,w,-1,1,-w-1,-w+1,w-1,w+1,2*w,-2*w})if(i+d>=0&&i+d<w*h&&cost[i+d]<inf)return i+d;
        return i;
    }
    float dist(const Play& p)const{
        const auto& b=p.foot;
        int i=cell(b.x,b.y),j=next[i];
        if(j<0)return cost[i]+(goal.rx<0?0.f:std::abs(b.x-goal.x)+std::abs(b.y-goal.y));
        return cost[i]+std::abs(x(i)-b.x)*.8f+std::abs(y(i)-b.y-7)*.55f;
    }
    void path(const Play& p)const{
        int i=cell(p.foot.x,p.foot.y);
        std::cerr<<"start distance="<<cost[i]<<" boss "<<p.raid.x<<","<<p.raid.y<<" room="<<p.raid.room<<"\n";
        if(env("INFO"))for(int n=0;i!=-1&&n<20000;n++,i=next[i]){
            if(n%8==0||next[i]==-1||std::abs(x(i)-x(next[i]))>=32)
                std::cerr<<" "<<cost[i]<<"@"<<x(i)<<","<<y(i)<<" r"<<int(p.map.room(x(i),y(i)-1))<<"\n";
        }
    }
};
struct Act{
    unsigned base,pulse;
    unsigned mask(int j)const{return j?base:base|pulse;}
};
struct State{
    Play p;
    Tape t;
    unsigned last=0;
    void play(unsigned m){advance(p,m,last);last=m;t.push_back(m);}
};
static uint64_t key(const Play& p){
    auto& b=p.foot;
    uint64_t k=uint64_t(b.x/10)*1024+int(b.y/10);
    k=k*24+int((b.vy+10)*1.3);
    k=k*3+p.jumps;k=k*2+b.grounded;
    k=k*2+(p.props.hook>=0);
    k=k*2+(p.dir>0);k=k*3+(p.immune>0)+(p.stagger>0);
    k=k*2+(p.dash>0);
    if(sliding)k=k*5+(p.slide+11)/12;
    if(attacking)k=k*4+(p.attack+10)/10;
    return k;
}
static std::vector<Act> actions(const Play& p){
    std::vector<Act> a;
    bool drop=p.foot.grounded&&(p.map.platform(int(p.foot.x),int(p.foot.y))||p.floors.supports(p.foot)||p.props.supports(p.foot,p.ticks));
    bool hook=p.props.hook>=0||p.props.findHook(p.foot)>=0;
    for(unsigned m:{64u,128u,0u}){
        a.push_back({m,0});
        if(p.jumps<2&&p.dash<=1)a.push_back({m,1});
        if(drop)a.push_back({m,257});
        if(sliding&&m&&p.foot.grounded&&p.attack<0&&!p.dash&&!p.slide)a.push_back({m,272});
        if(attacking&&m&&p.attack<0&&!p.dash&&!p.slide){
            a.push_back({m,2});if(p.jumps<2)a.push_back({m,3});
        }
        if(p.props.nearby>=0)a.push_back({m,1024});
        if(hook){
            if(!m)a.push_back({512,0});
            if(p.props.hook>=0)a.push_back({m|512u,1});
        }
    }
    if(p.foot.grounded&&p.attack<0&&!p.dash)a.push_back({p.dir>0?64u:128u,16});
    return a;
}
int main(int argc,char** argv)try{
    if(argc!=2&&argc!=6)throw std::runtime_error("nav stage [x y rx ry]");
    if(!std::getenv("STAGE"))setenv("STAGE","private/assets",0);
    int stage=std::stoi(argv[1]);
    sliding=env("SLIDE",stage==10||stage==7);
    attacking=env("STRIKE",stage==10||stage==7);
    State root{boot(stage),{}};
    Goal g;
    if(argc==6)g={std::stoi(argv[2]),std::stoi(argv[3]),std::stoi(argv[4]),std::stoi(argv[5])};
    for(unsigned m:read(std::cin)){
        root.play(m);
        if(root.p.frozen())throw std::runtime_error("invalid prefix");
        if(env("TRACE")&&root.p.ticks%env("TRACE")==0)log(root.p);
    }
    log(root.p);
    Map map(root.p,g);
    map.path(root.p);
    int span=std::clamp(env("STEP",13),2,40),limit=env("LIMIT",5000);
    int cap=std::clamp(env("WIDTH",250),10,5000);
    int stale=env("STALE",800),hpCost=env("HEALTH",8);
    std::unordered_map<uint64_t,float> seen;
    std::multimap<float,State> q;
    q.emplace(0,root);
    float best=map.dist(root.p)+hpCost*(303-root.p.hp);
    int age=0;
    Play p=root.p;
    for(int n=0;n<limit&&!q.empty()&&age<stale;++n,++age){
        auto node=q.extract(q.begin());auto& s=node.mapped();
        if(g.accept(s.p,s.p.foot.x,s.p.foot.y)){
            log(s.p);write(std::cout,s.t);return 0;
        }
        if(n%200==0)std::cerr<<"n="<<n<<" best="<<best<<" q="<<q.size()<<" age="<<age<<"\n";
        for(auto a:actions(s.p)){
            p=s.p;
            auto last=s.last;
            for(int j=0;j<span;++j){
                unsigned m=a.mask(j);advance(p,m,last);last=m;
                if(p.frozen())break;
                if(g.accept(p,p.foot.x,p.foot.y)){
                    Tape t=s.t;for(int k=0;k<=j;++k)t.push_back(a.mask(k));
                    log(p);write(std::cout,t);return 0;
                }
            }
            if(p.frozen())continue;
            float d=map.dist(p)+hpCost*(303-p.hp)+p.stagger*2.f;
            float value=d+.4f*p.ticks;
            auto [it,fresh]=seen.emplace(key(p),value);
            if(!fresh&&it->second<=value)continue;
            it->second=value;
            if(int(q.size())>=cap&&q.rbegin()->first<=value)continue;
            auto& child=q.emplace(value,State{p,s.t,last})->second;
            for(int j=0;j<span;++j)child.t.push_back(a.mask(j));
            if(d<best){
                best=d;root=child;age=0;
                if(n%8==0)log(p);
            }
            if(int(q.size())>cap)q.erase(std::prev(q.end()));
        }
    }
    std::cerr<<"partial distance="<<map.dist(root.p)<<" mp="<<root.p.mp<<"\n";
    log(root.p);map.path(root.p);write(std::cout,root.t);return 2;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
