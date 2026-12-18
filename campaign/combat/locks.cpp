#include "play.hpp"
using namespace campaign;
int main(int argc,char**argv){
    Run r(atoi(argv[1]));auto& p=r.p;
    r.apply(ch1::read(std::cin));
    if(argc>2){for(int i=2;i+1<argc;i+=2)for(int j=0;j<atoi(argv[i]);++j)r.step(unsigned(atoi(argv[i+1])));}
    ch1::log(p);
    for(int i=0;i<int(p.props.list.size());++i){
       auto& a=p.props.list[i];
       if(a.kind!=stage20::Kind::EnemyLock&&a.kind!=stage20::Kind::Plate&&a.kind!=stage20::Kind::Lever)continue;
       int room=p.map.room(a.x,a.y-8);
       std::cerr<<"k"<<int(a.kind)<<" #"<<i<<" r"<<room<<" ("<<a.x<<","<<a.y<<") start="<<a.start<<"\n";
       if(a.kind!=stage20::Kind::EnemyLock)continue;
       auto check=[&](float x,float y,int hp,std::string_view name){if(hp>0&&p.map.room(int(x),int(y)-12)==room)std::cerr<<"  "<<name<<" "<<x<<" "<<y<<" hp="<<hp<<"\n";};
       for(auto& e:p.field.objects)check(e.x,e.y,e.hp,"field");
       for(auto& e:p.others.active)check(e.x,e.y,e.hp,e.name);
       for(auto& e:p.guards)check(e.x,e.y,e.hp,"guard");
       for(auto& e:p.mobs)if(!e.gone)check(e.foot.x,e.foot.y,e.hp,"mob");
    }
    ch1::write(std::cout,r.tape);
}
