#include "play.hpp"
using namespace campaign;
int main(int argc,char**argv){
    for(int i=1;i<=10;++i){
        auto p=fresh(i);auto& e=p.raid;auto& b=e.arena;
        auto& g=p.props.list[gold(p)];
        std::cout<<"i="<<i<<" boss="<<e.x<<","<<e.y<<" arena=["<<b.left<<","<<b.top<<".."<<b.right<<","<<b.bottom<<"] chest="<<g.x<<","<<g.y+32<<" same="<<e.inRoom(p.map,g.x,g.y+32)<<std::endl;
        if(argc==1||atoi(argv[1])!=i)continue;
        for(int y=b.top;y<=b.bottom;y+=16){
            std::cout<<y<<" ";
            for(int x=b.left;x<b.right;x+=16){
                std::cout<<(x/16==int(g.x)/16&&y/16==int(g.y+32)/16?'G':x/16==int(e.x)/16&&y/16==int(e.y)/16?'B':p.map.wall(x,y)?'#':p.map.platform(x,y)?'-':p.map.tile(x,y)?'~':' ');
            }
            std::cout<<std::endl;
        }
        for(auto& s:p.floors.items())if(e.inRoom(p.map,s.x,s.y))
            std::cout<<"platform "<<s.x<<","<<s.y<<" half "<<s.halfWidth<<std::endl;
        for(auto& s:p.props.list)if(e.inRoom(p.map,s.x,s.y))
            std::cout<<"prop "<<int(s.kind)<<" "<<s.x<<","<<s.y<<std::endl;
    }
}
