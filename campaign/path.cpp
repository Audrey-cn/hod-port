// Offline search only. Every edge submitted to an unmodified game simulation.
#include "scene.hpp"
#include <queue>
#include <map>
#include <memory>
#include <unordered_map>
#include <chrono>
using namespace journey;
using namespace stage20;
using namespace std;
int env(const char* k,int alt=0){return getenv(k)?atoi(getenv(k)):alt;}
struct Cost {
 int w,h,gx,gy,rx,ry;
 const int INF=99999999;
 vector<int> d,pen;
 int id(int x,int y)const{return (y/8)*w+x/16;}
 bool goal(float x,float y)const{return abs(x-gx)<=rx&&abs(y-gy)<=ry;}
 Cost(const Play& p,int x,int y,int rx,int ry):w(p.map.width()/16),h(p.map.height()/8+2),gx(x),gy(y),rx(rx),ry(ry),d(w*h,INF),pen(w*h){
    vector<int> door(w*h),under(w*h);
    auto& m=p.map;
    using P=pair<int,int>;priority_queue<P,vector<P>,greater<P>> q;
    vector<pair<int,int>> warps;
    for(auto& a:p.props.list){
        if(a.kind==Kind::Gate&&a.parent>=0&&a.start<0&&a.type!=3){
            for(int j=int(a.y);j<=a.y+a.extent+24;j+=8)if(j>=0&&j<m.height())door[id(int(a.x)+8,j)]=env("GATE",200);
        }
        if(a.kind==Kind::Horizontal&&a.parent>=0&&a.start<0){
            for(int j=int(a.x);j<a.x+a.extent;j+=16)if(j>=0&&j<m.width())door[id(j,int(a.y)+16)]=env("GATE",200);
        }
        topology19::Body b{};
        if(p.props.transport(m,b,a))warps.emplace_back(id(b.x,b.y),id(a.x,a.y+(a.kind==Kind::Frame?80:0)));
    }
    for(int i=0;i<w;++i){
        int x=i*16+8,floorY=m.height();
        for(int j=h-2;j>=4;--j){
            int y=j*8,k=j*w+i;
            if(m.floor(x,y,y+7))floorY=y;
            int blocked=0;
            for(int t:{1,17,31})blocked+=m.wall(x,y-t);
            if(blocked){pen[k]=999999;continue;}
            if(!m.room(x,y-12)&&!env("ALLOW0")){pen[k]=999999;continue;}
            pen[k]=1+door[k];
            if(y+144<floorY)under[k]=env("CLIMB",23);
            if(abs(gx-x)<=rx+8&&abs(gy-y)<=ry+4){d[k]=0;q.emplace(0,k);}
        }
    }
    while(!q.empty()){
        auto [v,k]=q.top();q.pop();if(d[k]!=v)continue;
        auto push=[&](int n,int cost){if(n<0||n>=w*h||!pen[n]||pen[n]>10000)return;int s=v+cost+pen[n];if(s<d[n]){d[n]=s;q.emplace(s,n);}};
        push(k+1,15);push(k-1,15);push(k+w,6+under[k]);push(k-w,4);
        for(auto [a,b]:warps)if(a==k)push(b,8);
    }
 }
 int operator()(float xx,float yy)const{
    int x=int(xx),y=int(yy),k=id(x,y);
    int r=INF;
    for(int i=-1;i<=1;++i)for(int j=-2;j<=2;++j){
        int n=k+i+j*w;
        if(n>=0&&n<w*h&&d[n]<INF)r=min(r,d[n]+abs(x-16*(n%w)-8)+abs(y-8*(n/w)));
    }
    return r;
 }
 void dump(const Play& p,int radius=16){
    int cx=p.foot.x/16,cy=p.foot.y/16;
    for(int y=max(0,cy-radius);y<min(h/2,cy+radius);++y){
        cout<<setw(4)<<y*16<<' ';
        for(int x=max(0,cx-radius);x<min(w,cx+radius);++x){
            int xx=16*x+8,yy=16*y+8;
            char c=p.map.wall(xx,yy)?'#':p.map.platform(xx,yy)?'=':p.map.solid(xx,yy)?'/':' ';
            if(c==' '&&p.map.floor(xx,y*16,y*16+15))c='-';
            for(auto& a:p.props.list)if(abs(a.x-xx)<=8&&abs(a.y-yy)<=8){
                if(a.kind==Kind::Hook)c='H';
                if(a.kind==Kind::Plate)c='P';
                if(a.kind==Kind::Lever)c='S';
                if(a.kind==Kind::Gate)c=a.start<0?'G':'g';
                if(a.kind==Kind::Mirror)c='W';
            }
            if(x==cx&&y==cy)c='@';if(abs(gx-xx)<=8&&abs(gy-yy)<=8)c='T';
            cout<<c;
        }cout<<"\n";
    }
 }
};
struct Node {Play p;ch1::Tape t;};
struct Action {unsigned held,edge;int span;};
struct Branch {shared_ptr<Node> parent;Action a;};
uint64_t encode(const Play& p,unsigned last){
 auto& b=p.foot;
 uint64_t r=uint64_t(b.x/9)*1024+int(b.y/10);r=r*20+int(b.vy+9);r=r*4+p.jumps;r=r*2+b.grounded;
 r=r*3+(p.dir>0)+(p.props.hook>=0)*2;r=r*2+!!(last&1024);r=r*4+(p.attack+1)/10;
 r=r*4+p.stagger/5;r=r*8+p.props.launch/10; r=r*5+p.dash/4;
 if(p.props.nearby>=0)r^=uint64_t(p.props.nearby+1)<<45;
 return r;
}
int main(int argc,char**argv)try{
 int stage=stoi(argv[1]);auto g=standard(stage);
 g.hero=env("HERO",g.hero);g.weapon=env("WEAPON",g.weapon);g.armor=env("ARMOR",g.armor);g.skill=env("SKILL",g.skill);
 Node root{start(stage,env("HARD"),g),ch1::read(cin)};
 unsigned last=0;
 for(auto m:root.t){ch1::advance(root.p,m,last);last=m;if(root.p.frozen())throw runtime_error("prefix stopped");}
 auto& p=root.p;ch1::log(p);
 Cost dist(p,argc>2?atoi(argv[2]):int(p.raid.x),argc>3?atoi(argv[3]):int(p.raid.y),argc>4?atoi(argv[4]):145,argc>5?atoi(argv[5]):65);
 if(int rad=env("SHOW")){dist.dump(p,rad);return 0;}
 auto done=[&](const Play& a){
   if(argc==2&&a.raid.inRoom(a.map,a.foot.x,a.foot.y)&&abs(a.foot.y-a.raid.y)<115)return true;
   if(!dist.goal(a.foot.x,a.foot.y))return false;
   if(env("GROUND")&&!a.foot.grounded)return false;
   if(env("SW",-1)>=0&&a.props.list.at(env("SW")).start<0)return false;
   return argc>2||a.raid.inRoom(a.map,a.foot.x,a.foot.y);
 };
 multimap<float,Branch> queue;
 unordered_map<uint64_t,int> visited;
 int n=0,limit=env("LIMIT",5000),stride=env("STEP",14),keep=env("KEEP",300),penalty=env("LOSS",60),force=env("FORCE"),minHP=env("HP",1);
 auto estimate=[&](const Play& a){return dist(a.foot.x,a.foot.y)+a.stagger*2+(303-a.hp)*penalty+max(0,a.jumps-1)*4;};
 int best=estimate(p);float current=0;
 cerr<<"d0="<<best<<"\n";
 if(best>=dist.INF/2)return 5;
 auto clock=chrono::steady_clock::now();
 auto bestTape=root.t;
 auto add=[&](Node& dest,Action a){
   unsigned l=dest.t.empty()?0:dest.t.back();
   for(int j=0;j<a.span;++j){unsigned k=a.held|(!j?a.edge:0);ch1::advance(dest.p,k,l);dest.t.push_back(k);l=k;}
 };
 auto base=make_shared<Node>(root);auto state=p;
 int improved=0;
 for(;;){
    auto alive=base;auto& b=base->p;
    if(done(b)){
       ch1::log(b);cerr<<"COMPLETE expansions="<<n<<"\n";ch1::write(cout,base->t);return 0;
    }
    unsigned m=base->t.empty()?0:base->t.back();
    vector<Action> actions;
    int span=stride;
    bool hook=b.props.findHook(b.foot)>=0||b.props.hook>=0;
    bool portal=b.props.nearby>=0;
    for(unsigned side:{64u,128u,0u}){
        actions.push_back({side,0,span});
        if(b.jumps<2&&b.stagger<=1)actions.push_back({side,1,span});
        if(b.foot.grounded&&(b.map.platform(b.foot.x,b.foot.y)||b.props.supports(b.foot,b.ticks)||b.floors.supports(b.foot)))actions.push_back({side,257,span});
        if(hook){actions.push_back({side|1024,0,span});if(b.props.hook>=0)actions.push_back({side|1024,1,span});}
        if(portal&&!(m&1024))actions.push_back({side,1024,span});
        if((b.foot.wall||force)&&b.attack<0)actions.push_back({side,2,span});
        if(force>=2&&b.attack<0&&b.jumps<2)actions.push_back({side,3,span});
    }
    if(b.foot.grounded&&!b.dash&&!b.stagger&&b.attack<0)actions.push_back({0,16,12});
    if(b.foot.wall||b.props.hook>=0||b.foot.grounded)actions.push_back({0,0,max(span/2,4)});
    for(auto act:actions){
        state=b;
        unsigned prev=m;
        for(int j=0;j<act.span;++j){
            unsigned mask=act.held|(j?0:act.edge);ch1::advance(state,mask,prev);prev=mask;
            if(state.frozen()||state.hp<minHP)break;
            if(done(state)){
                auto tape=base->t;for(int t=0;t<=j;t++)tape.push_back(act.held|(t?0:act.edge));
                ch1::log(state);cerr<<"COMPLETE expansions="<<n<<"\n";ch1::write(cout,tape);return 0;
            }
        }
        if(state.frozen()||state.hp<minHP)continue;
        auto code=encode(state,prev);int score=estimate(state);
        int cost=state.ticks+(303-state.hp)*100;
        if(visited.contains(code)&&visited[code]<=cost)continue;
        visited[code]=cost;
        float f=score+state.ticks*.24f;
        queue.emplace(f,Branch{base,act});
    }
    if(++n>limit||queue.empty()||n-improved>env("STALE",1200))break;
    while(queue.size()>size_t(keep))queue.erase(prev(queue.end()));
    auto it=queue.begin();current=it->first;
    auto next=make_shared<Node>(*it->second.parent);add(*next,it->second.a);queue.erase(it);base=next;
    int h=estimate(base->p);
    if(h<best){
        if(best-h>230||n%80==0||ch1::room(base->p)!=ch1::room(b)) {cerr<<n<<" h="<<h<<" ";ch1::log(base->p);}
        best=h;bestTape=base->t;improved=n;
    }
 }
 auto copy=root;for(size_t j=root.t.size();j<bestTape.size();j++)add(copy,{bestTape[j],0,1});
 cerr<<"Stop expansions="<<n<<" cost="<<current<<" h="<<best<<" elapsed="<<chrono::duration<double>(chrono::steady_clock::now()-clock).count()<<" ";
 ch1::log(copy.p);ch1::write(cout,bestTape);return 2;
}catch(exception& ex){cerr<<ex.what()<<'\n';return 1;}
