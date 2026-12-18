#include "mechanisms.hpp"
#include <vector>
#include <unordered_map>
#include <string>
struct Color{float r=1,g=1,b=1,a=1;};
struct Vertex{float x,y,u,v;Color c;};
struct Tex{unsigned id=0;int w=640,h=360;};
struct Frame{int end,x,y,w,h,dx,dy;};
struct Sheet{Tex t;std::unordered_map<int,std::vector<Frame>> seq;
 const Frame* frame(int id,int)const{
  static Frame generic{1,0,0,48,48,-24,-48};
  static Frame beam{1,0,0,96,1280,0,0};
  static Frame glow{1,0,0,128,128,0,0};
  static Frame spin{1,0,0,32,32,-16,-16};
  static Frame wisp{1,0,0,32,32,-16,-29};
  if(id==89)return &beam;if(id==90)return &glow;if(id==88)return &spin;if(id==85)return &wisp;
  return &generic;
 }};
struct BagItem{int id=-1;float x=0,y=0;bool taken=false;};
struct Bag{const std::vector<BagItem>& items()const{static std::vector<BagItem> v;return v;}};
struct Sprite{int action=0,age=0,dir=1;float x=0,y=0,angle=0;};
struct Boss{bool floorIntact(float)const{return true;}const std::vector<Sprite>& sprites()const{static std::vector<Sprite> v;return v;}};
struct Machine{bool visible(float,float,float,float)const{return true;}template<class E>void draw(const stage20::Mechanisms&,int,E)const{}};
struct Play{int ticks=0;stage20::Mechanisms props{stage18::Stage{}};Bag bag;Boss boss;Machine machines;bool cleared=false;bool defeated()const{return false;}};
struct Seen{int action,tick,dir;float x,y;};
namespace native19{
struct RendererMock{
 unsigned bound=0;int width=640,height=360;float viewX=0,viewY=0;
 std::vector<Vertex> batch;
 std::vector<Seen> seen;
 Sheet deviceSheet,mechanisms,machineSheet,item,bossSheet,floor;
 void flush(){}
 void blit(Tex,float,float,float,float,float,float,float,float,Color={}){}
 void actor(const Play&,const Sheet&,int action,int tick,float x,float y,int dir=1,Color={}){seen.push_back({action,tick,dir,x,y});}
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
    // R6: +SearchLight beam cone vertices from production paint.inc.
    r.batch.clear();r.seen.clear();r.bound=0;r.mechanisms.t.id=91;
    p.props.list.clear();
    stage20::Object lamp{};lamp.kind=stage20::Kind::Projector;lamp.x=300;lamp.y=200;
    lamp.start=0;lamp.beamLength=144;
    p.props.list.push_back(lamp);
    r.machinery(p);
    assert(r.batch.size()==3); // beam triangle vertices (spinner at tick0 uses actor)
    const auto& a=r.batch[0];const auto& b=r.batch[1];const auto& c=r.batch[2];
    assert(near(a.x*r.width,300-144*.36f)&&near(b.x*r.width,300+144*.36f));
    assert(near(a.y*r.height,200-144)&&near(b.y*r.height,200-144)&&near(c.y*r.height,200));
    assert(near(c.x*r.width,300)&&near(a.u,0)&&near(a.v,0)&&near(b.u,96.f/r.mechanisms.t.w)&&near(c.u,48.f/r.mechanisms.t.w)&&near(c.v,1280.f/r.mechanisms.t.h));
    assert(near(a.c.a,.88f)&&near(c.c.r,.88f));
    assert(r.seen.size()==2&&r.seen[0].action==86&&r.seen[1].action==88);
    // Rock projectile uses paobj id85, animation age, and spawn direction.
    r.batch.clear();r.seen.clear();p.props.list.clear();p.props.rocks.clear();
    p.props.rocks.push_back({250,180,0,-1,30,true});
    p.ticks=30;r.machinery(p);
    assert(r.seen.size()==1&&r.seen[0].action==85&&r.seen[0].tick==30&&
           r.seen[0].dir==-1&&near(r.seen[0].x,250)&&near(r.seen[0].y,180));
    puts("PASS production paint.inc blade top pivot, mirrored two-axis scale, premultiplied fade");
    puts("PASS production paint.inc R6 searchlight cone vertices and rock projectile sprite");
}
