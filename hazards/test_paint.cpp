#include "mechanisms.hpp"
#include <vector>
#include <unordered_map>
#include <string>
struct Color{float r=1,g=1,b=1,a=1;};
struct Vertex{float x,y,u,v;Color c;};
struct Tex{unsigned id=0;int w=640,h=360;};
struct Frame{int end,x,y,w,h,dx,dy;};
struct Sheet{Tex t;std::unordered_map<int,std::vector<Frame>> seq;
 const Frame* frame(int,int)const{static Frame f{1,0,0,48,48,-24,-48};return &f;}};
struct BagItem{int id=-1;float x=0,y=0;bool taken=false;};
struct Bag{const std::vector<BagItem>& items()const{static std::vector<BagItem> v;return v;}};
struct Sprite{int action=0,age=0,dir=1;float x=0,y=0,angle=0;};
struct Boss{bool floorIntact(float)const{return true;}const std::vector<Sprite>& sprites()const{static std::vector<Sprite> v;return v;}};
struct Machine{bool visible(float,float,float,float)const{return true;}template<class E>void draw(const stage20::Mechanisms&,int,E)const{}};
struct Play{int ticks=0;stage20::Mechanisms props{stage18::Stage{}};Bag bag;Boss boss;Machine machines;bool cleared=false;bool defeated()const{return false;}};
namespace native19{
struct RendererMock{
 unsigned bound=0;int width=640,height=360;float viewX=0,viewY=0;
 std::vector<Vertex> batch;
 Sheet deviceSheet,mechanisms,machineSheet,item,bossSheet,floor;
 void flush(){}
 void blit(Tex,float,float,float,float,float,float,float,float,Color={}){}
 void actor(const Play&,const Sheet&,int,int,float,float,int=1,Color={}){}
 #include "paint.inc"
};
}
#include <cassert>
#include <cstdio>
int main(){
    native19::RendererMock r;
    Play p;
    auto near=[](float a,float b){return std::abs(a-b)<.001f;};
    r.rotated(p,r.deviceSheet,31,0,240,120,1,1.570796327f,1,1,true);
    assert(r.batch.size()==6);
    assert(near(r.batch[0].x*r.width,240)&&near(r.batch[1].x*r.width,240));
    assert(near((r.batch[0].y+r.batch[1].y)*r.height/2,120));
    assert(near(r.batch[2].x*r.width,192));
    r.batch.clear();
    r.rotated(p,r.mechanisms,72,0,240,120,-1,0,.5f,.25f);
    assert(r.batch.size()==6);
    assert(near((r.batch[0].x-r.batch[1].x)*r.width,24));
    assert(near((r.batch[2].y-r.batch[1].y)*r.height,24));
    for(auto v:r.batch)assert(v.c.r==.25f&&v.c.g==.25f&&v.c.b==.25f&&v.c.a==.25f);
    puts("PASS production paint.inc blade top pivot, mirrored two-axis scale, premultiplied fade");
}
