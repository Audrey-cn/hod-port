#include <algorithm>
#include <cassert>
#include <cstdio>
struct Play {int hp=303,mp=100,ticks=0;bool paused=false;};
struct Color {float r=1,g=1,b=1,a=1;};
struct Renderer{
 int hud=1,ui=2;
 void blit(int t,float x,float y,float w,float h,float u,float v,float a,float b,Color c={}){
  if(t!=hud)return;
  assert(u>=0 && v>=0 && u+a<=768 && v+b<=512);
  assert(w>=0&&h>=0);
  if(print)printf("%f %f %f %f %f %f %f %f %f %f %f\n",x,y,w,h,u,v,a,b,c.r,c.g,c.b);
 }
 bool print=false;
 void box(float,float,float,float,Color){}
 #include "hud.inc"
};
int main(){
 Renderer r;
 Play p;
 for(int i=0;i<=1800*60;++i){
  p.ticks=i;p.hp=i%304;p.mp=i%101;p.paused=i%2;
  r.status(p);
 }
 p={303,100,767,false};r.print=true;r.status(p);
}
