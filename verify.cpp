#include "app/motion.hpp"
#include <fstream>
#include <cassert>
#include <cstdio>
using namespace native19;
auto data(const char* path){
 std::ifstream in(path,std::ios::binary);
 if(!in)throw std::runtime_error(path);
 return std::vector<uint8_t>(std::istreambuf_iterator<char>(in),{});
}
int main(){
 auto a=data("private/assets/stage00_00_set.dat"),b=data("private/assets/stage00_00_hit.hit2");
 Play g(a,b);
 #include "hazards/checks.inc"
 printf("spawn %.1f %.1f view %.1f %.1f lights %zu books %zu enemies %zu\n",g.foot.x,g.foot.y,g.cameraX,g.cameraY,g.lights.size(),g.books.size(),g.mobs.size());
 assert(g.foot.x==400&&g.foot.y==2352&&g.cameraX==80&&g.cameraY==2072);
 assert(!g.lights.empty()&&!g.books.empty()&&!g.mobs.empty());
 for(int hz:{30,60,90,120,144}){
  Clock timer;Commands q;int ticks=0,presses=0;
  q.push(1000001,Jump,Jump);q.push(1000002,0,0);
  for(int i=0;i<=hz*60;i++)timer.update(1+1000000000LL*i/hz,q,[&](Input in){++ticks;presses+=in.pressed==Jump;});
  assert(ticks==3600 && presses==1);
 }
 puts("60s clock, 30/60/90/120/144Hz and latched input passed");
 {
   Clock late;Commands queue;int i=0;
   late.update(1000000000LL,queue,[](Input){assert(false);});
   queue.push(1021000000LL,128,128);
   queue.push(1140000000LL,Jump,Jump);queue.push(1141000000LL,0,0);
   late.update(1150000000LL,queue,[&](Input in){
      ++i;assert((in.x==1)==(i>=2&&i<9));assert(bool(in.pressed&Jump)==(i==9));
   });
   assert(i==9&&!queue.queued());
   late.update(1150000000LL,queue,[](Input){assert(false);});
   for(int j=0;j<256;++j)queue.push(1150000000LL+j,j%2?0:128,j%2?0:128);
   auto end=queue.through(1160000000LL);
   assert(!end.down&&(end.pressed&128)&&!queue.queued());
   puts("150ms catch-up, short tap, held direction and overflow release PASS");
 }
 {
   Play run=g,reference=g;Clock time;Commands queue;Motion motion;
   queue.push(1,128,128);std::vector<float> xs;
   for(int i=0;i<=90;i++){
      time.update(1+1000000000LL*i/90,queue,[&](Input in){motion.before(run);run.tick(in);});
      float alpha=motion.fraction(run,time.scaled,90);
      auto xy=Motion::blend(motion.hero,run.foot.x,run.foot.y,alpha);
      assert(xy.x<=run.foot.x && motion.fraction(run,time.scaled,60)==1);
      if(xs.empty() || xs.back()!=xy.x)xs.push_back(xy.x);
   }
   for(int i=0;i<60;++i)reference.tick({1});
   assert(xs.size()>=89&&reference.foot.x==run.foot.x&&run.ticks==60&&reference.hp==run.hp);
   printf("90 Hz motion pass: %zu distinct positions including start, 60 simulation steps, same endpoint\n",xs.size());
 }
 auto p=g;
 p.tick({0,0,0,Jump});assert(p.foot.vy<0&&!p.foot.grounded);
 for(int i=0;i<100;i++)p.tick({});
 assert(p.foot.y==2352&&p.foot.grounded);
 p.tick({0,0,0,Pause});int t=p.ticks;
 for(int i=0;i<60;i++)p.tick({1});
 assert(p.ticks==t&&p.foot.x==400);
 assert(!p.retry({0,0,0,Pause}) && !p.retry({0,0,0,Jump}) && p.retry({0,0,0,Reset}));
 p.tick({0,0,0,Pause});assert(p.ticks==t&&!p.paused);
 p.tick({});assert(p.ticks==t+1);
 p.tick({0,0,0,Pause});
 p.wake({0,0,0,Pause});
 assert(!p.frozen() && p.ticks==t+1);
 puts("pause + wake did not borrow game time");
 for(int i=0;i<3;i++)p.tick({0,0,0,Zoom});
 assert(p.zoom==0);
 p=g;
 for(int i=0;i<64;i++)p.tick({1});
 p.tick({0,0,0,Jump});
 for(int i=0;i<37;i++)p.tick({});
 p.tick({0,0,0,Strike});
 for(int i=0;i<30;i++)p.tick({});
 assert(p.events&Break);printf("air strike %d\n",!!(p.events&Break));
 p=g;
 for(int i=0;i<90;i++)p.tick({});
 for(int i=0;i<93;i++)p.tick({1});
 for(int i=0;i<29;i++)p.tick({0,0,0,i==0?Strike:0u});
 printf("hit %d hp=%d first mob %.1f player %.1f\n",p.score,p.hp,p.mobs[0].foot.x,p.foot.x);
 assert(p.score==1&&p.hp==303);
 p=g;
 for(int i=0;i<930;i++)p.tick({});
 assert(p.hp<303&&(p.events&Damage));
 printf("contact hp=%d\n",p.hp);
 p=g;p.mobs.clear();
 for(int i=0;i<350;i++)p.tick({1});
 printf("ramp %.1f %.1f\n",p.foot.x,p.foot.y);
 assert(p.foot.x>965&&p.foot.y==2320);
 p=g;
 p.tick({0,1,0,Strike});assert(p.anim==116);
 for(int i=0;i<8;i++)p.tick({});
 assert(p.blade()&&p.blade()->t==p.foot.y-24);
 p=g;
 p.tick({0,0,0,Jump});p.tick({0,0,0,Strike});assert(p.anim==118);
 p=g;
 p.foot.x=376;p.mp=85;
 for(int i=0;i<55;i++)p.tick({0,0,0,i==0?Strike:0u});
 assert((p.events&Break) && (p.events&1024) && p.hearts.empty() && p.mp==90);
 p.tick({0,0,0,Zoom});p.tick({0,0,0,Zoom});
 assert(p.viewW==4320&&p.viewH==2432);
 p.ticks=107999;p.tick({});assert(p.frozen());
 for(int i=0;i<5;i++)p.tick({1});assert(p.ticks==108000);
 assert(p.retry({0,0,0,Pause}) && p.retry({0,0,0,Jump}));
 p=g;p.hp=0;assert(p.retry({0,0,0,Pause}) && p.retry({0,0,0,Jump}));
 assert(!g.retry({0,0,0,Reset}));
 puts("crouch, aerial, pickup, all-map extent, time limit PASS");
}
