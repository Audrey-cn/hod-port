#include "scene.hpp"
using namespace journey;
using namespace stage20;
int main(int argc,char**argv){
 for(int i=1;i<=10;++i){
    if(argc>1&&i!=atoi(argv[1]))continue;
    auto p=start(i,false,standard(i));auto& m=p.map;
    std::cerr<<"s"<<i<<" spawn "<<p.foot.x<<','<<p.foot.y<<" rm"<<ch1::room(p)<<" goal "<<p.raid.x<<","<<p.raid.y<<" rm"<<p.raid.room<<" -> ";int j=0;
    for(auto& a:p.props.list){
        auto at=[&](int x,int y){std::cerr<<x<<','<<y<<'@'<<int(m.room(x,y-10));};
        if(a.kind==Kind::Mirror||a.kind==Kind::Frame||a.kind==Kind::Painting){
           topology19::Body to{};
           if(p.props.transport(m,to,a)){std::cerr<<" W";at(a.x,a.y+(a.kind==Kind::Frame?80:0));std::cerr<<"-";at(to.x,to.y);}
        }
        if((a.kind==Kind::Gate||a.kind==Kind::Horizontal)&&a.parent>=0){
           std::cerr<<" G"<<j<<" ";at(a.x,a.y+24);auto& k=p.props.list[a.parent];std::cerr<<"<"<<int(k.kind)<<":";at(k.x,k.y);
        }
        if(argc>1&&a.kind==Kind::Hook){std::cerr<<" H";at(a.x,a.y);}
        ++j;
    }
    std::cerr<<"\n";
 }
}
