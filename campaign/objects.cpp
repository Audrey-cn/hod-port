#include "scene.hpp"
using namespace journey;
int main(){
 for(int i=1;i<=10;++i){
   auto p=start(i,false,standard(i));
   for(auto& r:p.setup.requests())if(auto* a=std::get_if<stage18::Placed>(&r.body)){
     std::cout<<i<<" "<<a->origin.x<<" "<<a->origin.y<<" "<<r.raw_name<<" ";
     for(auto c:a->params)printf("%02x",c);
     std::cout<<"\n";
   }
 }
}
