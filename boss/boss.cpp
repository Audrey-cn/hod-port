#include "boss.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace boss20 {
namespace {
struct Joint { uint8_t parent, frame, flags; };
struct Sample { int16_t angle; uint8_t length, frame; };
struct Pose { int8_t x, y; Sample node[20]; };
struct Contact { int16_t angle; uint8_t length, width, height, joint; };
struct Key { uint8_t pose, ticks, ease; };
struct Clip { int first, count, length; };
#include "private/boss_data.inc"
constexpr float rad = std::numbers::pi_v<float>/32768;
constexpr int frameBase = 10;
constexpr int turnTicks = 84;
bool overlap(Rect a, Rect b) {
    return a.w>0 && a.h>0 && b.w>0 && b.h>0 && a.x < b.x+b.w &&
           b.x < a.x+a.w && a.y < b.y+b.h && b.y < a.y+a.h;
}
struct Arc {const Pose &a,&b;float t;};
Arc sample(int id,int time) {
    auto c=clips[id];
    time=std::clamp(time,0,c.length-1);
    int i=c.first;
    while(time>=keys[i].ticks)time-=keys[i++].ticks;
    auto k=keys[i];
    float t=float(time)/k.ticks;
    if(k.ease==1)t=t*t;
    else if(k.ease==2)t=t*(2.f-t);
    return {poses[k.pose],poses[i+1==c.first+c.count?0:keys[i+1].pose],t};
}
}

Boss::Boss(const stage18::Stage& setup,const topology19::Terrain& map) {
    size_t count=0;
    int spawnY=0;
    for(auto& r:setup.requests()) {
        if(!r.enabled(false)) continue;
        if(r.raw_name=="fafni"){
            auto* e=std::get_if<stage18::Entry>(&r.body);
            if(!e || spawnY)throw std::invalid_argument("unexpected Fafni entry");
            x=float(e->arg4);spawnY=e->arg5;
        } else if(r.raw_name=="fafniFloor"){
            auto* f=std::get_if<stage18::Placed>(&r.body);
            if(!f || count==floors.size() || (count && left!=f->origin.x))
                throw std::invalid_argument("unexpected Fafni floor");
            left=f->origin.x;
            floors[count++]=f->origin.y;
        }
    }
    if(!spawnY && !count)return;
    std::sort(floors.begin(),floors.end());
    right=left+448;
    if(count!=floors.size() || !map.valid() || x<left || x>=right ||
       spawnY>floors.front() || spawnY<floors.front()-32 || floors.back()>=map.height() ||
       std::adjacent_find(floors.begin(),floors.end())!=floors.end())
        throw std::invalid_argument("Fafni tower mismatch");
    hp=maxHp=health;
    y=float(floors.front());
    pose();
}

bool Boss::floorIntact(float h) const {
    return maxHp && std::any_of(floors.begin()+level,floors.end(),[h](int f){return std::abs(f-h)<.5f;});
}
void Boss::enter(Phase s) {
    state=s;age=0;
    if(s==Phase::Stomp || s==Phase::Dying)shots={};
}
void Boss::pose() {
    partCount=0;
    boxes={};
    if(state==Phase::Dead)return;
    auto add=[this](int action,int t,float px,float py,int facing=1,float angle=0){
        parts[partCount++]={action,t,px,py,facing,angle};
    };
    if(state==Phase::Turn){
        // These three-quarter views have their own whole-body OPD sequences.
        add(level?2:0,age,x,y-1,dir);
        boxes[3]={x-48,y-101,96,64};
        boxes[1]={x-32,y-40,64,40};
    } else {
        int clip=32,t=0;
        float lift=0;
        switch(state){
        case Phase::Walk:clip=0;t=age;break;
        case Phase::Bite:clip=3;t=age;break;
        case Phase::Charge:clip=28;t=age;break;
        case Phase::Fire:clip=9;t=age;break;
        case Phase::Stomp:
            clip=1;t=age;
            if(age>45)lift=-42.f*std::sin((age-45)*std::numbers::pi_v<float>/40);
            break;
        case Phase::Falling:clip=21;t=age%clips[21].length;break;
        case Phase::Land:clip=1;t=85+age;break;
        case Phase::Dying:clip=24;t=std::min(age,clips[24].length-20);break;
        default:break;
        }
        auto [a,b,w]=sample(clip,t);
        struct Pivot {float x,y,angle;int frame;};
        Pivot p[20]{};
        for(int i=0;i<20;++i) {
            auto j=joints[i];
            auto u=a.node[i],v=b.node[i];
            // JNT2 angles use a signed binary turn. Choose the short arc across zero.
            float angle=(u.angle+w*int16_t(v.angle-u.angle))*rad;
            float px=39+a.x+w*(b.x-a.x), py=-100+a.y+w*(b.y-a.y);
            if(i) {
                auto& parent=p[j.parent];
                float d=u.length+w*(v.length-u.length);
                float basis=parent.angle+(j.flags&3)*std::numbers::pi_v<float>*.5f;
                px=parent.x+d*std::cos(basis);
                py=parent.y+d*std::sin(basis);
                if(j.flags&4)angle=parent.angle;
            }
            p[i]={px,py,angle,u.frame==255?j.frame:u.frame};
        }
        // Align the lowest sole with the dynamic floor. The OPD foot pivot is
        // 29 pixels above the sole. Both drawn poses and contacts move together.
        auto sole=[](Pivot f){return f.y+29*std::cos(f.angle)-10*std::sin(f.angle);};
        float correction=state==Phase::Falling?0:std::max(sole(p[5]),sole(p[13]));
        float base=y+lift-correction;
        for(unsigned i=0;i<std::size(contacts);++i) {
            auto c=contacts[i];
            auto q=p[c.joint];
            float theta=q.angle+c.angle*rad;
            boxes[i]={x+dir*(q.x+c.length*std::cos(theta))-.5f*c.width,
                      base+q.y+c.length*std::sin(theta)-.5f*c.height,
                      float(c.width),float(c.height)};
        }
        for(int i:drawOrder) {
            if(level && (i==6 || i==14))continue; // shattered shackles
            auto q=p[i];
            if(state==Phase::Dying && age>110 && (age/4)%2)continue;
            add(frameBase+q.frame,0,x+dir*q.x,base+q.y,dir,dir*q.angle);
        }
        if(state==Phase::Dying){
            for(int i=0;i<4;++i) {
                int dt=(age+13*i)%40;
                add(frameBase+29+dt/8,0,x-51+i*32,y-58-dt-i%2*25);
            }
        }
    }
    for(auto s:shots)if(s.life)add(1,180-s.life,s.x,s.y);
}

Result Boss::tick(const topology19::Terrain& map,Rect player,Rect blade,int swing,int damage,const float* focus) {
    Result r;
    if(!maxHp || state==Phase::Dead)return r;
    float cx=player.x+player.w*.5f,cy=player.y+player.h*.5f;
    if(focus){cx=focus[0];cy=focus[1];}
    if(!active){
        if(player.w<=0 || player.h<=0 || cx<left || cx>=right ||
           cy<y-285 || cy>y || map.room(int(cx),int(cy))!=map.room(int(x),int(y)-1))return r;
        active=true;enter(Phase::Watch);
    }
    ++age;
    bool below=level+1<int(floors.size());
    bool collapse=below && hp*int(floors.size())<=maxHp*(int(floors.size())-level-1);
    switch(state){
    case Phase::Watch:
        if(age>=65){
            if((cx-x)*dir>32)enter(Phase::Turn);
            else if(std::abs(cx-x)>180 && turn%2==0)enter(Phase::Walk);
            else {
                constexpr Phase actions[]={Phase::Bite,Phase::Fire,Phase::Bite,Phase::Charge};
                enter(actions[turn++%4]);
            }
        }
        break;
    case Phase::Turn:
        if(age>=turnTicks){dir=-dir;enter(Phase::Watch);}
        break;
    case Phase::Walk:
        x=std::clamp(x-dir*.65f,float(left+90),float(right-90));
        if(age>=clips[0].length || std::abs(cx-x)<=100){++turn;enter(Phase::Watch);}
        break;
    case Phase::Bite:
        if(age>=clips[3].length)enter(Phase::Watch);
        break;
    case Phase::Fire:
        if(age==75 || age==105 || age==135){
            auto mouth=boxes[0];
            float sx=mouth.x+mouth.w*.5f-dir*14.f,sy=mouth.y+mouth.h*.5f;
            float d=std::max(1.f,std::hypot(cx-sx,cy-sy));
            for(auto& s:shots)if(!s.life){
                s={sx,sy,(cx-sx)*2.2f/d,(cy-sy)*2.2f/d,180};
                break;
            }
        }
        if(age>=clips[9].length)enter(Phase::Watch);
        break;
    case Phase::Charge:
        if(age>=30 && age<85)x=std::clamp(x-dir*2.35f,float(left+90),float(right-90));
        if(age>=clips[28].length)enter(Phase::Watch);
        break;
    case Phase::Stomp:
        if(age>=85){++level;vy=0;enter(Phase::Falling);}
        break;
    case Phase::Falling:
        vy=std::min(7.f,vy+.28f);y+=vy;
        if(y>=floors[level]){y=float(floors[level]);vy=0;enter(Phase::Land);}
        break;
    case Phase::Land:
        if(age>=clips[1].length-85) {
            if(collapse)enter(Phase::Stomp);
            else if(hp==0){enter(Phase::Dying);r.died=true;}
            else enter(Phase::Watch);
        }
        break;
    case Phase::Dying:
        if(age>=clips[24].length){enter(Phase::Dead);active=false;}
        pose();return r;
    default:break;
    }
    for(auto& s:shots)if(s.life){
        --s.life;s.x+=s.dx;s.y+=s.dy;
        if(s.x<left || s.x>=right || s.y>=floors[level] || map.wall(int(s.x),int(s.y)))s.life=0;
        else if(overlap({s.x-11,s.y-11,22,22},player)){
            r.hurt=true;r.from=s.x;s.life=0;
        }
    }
    pose();
    if(state==Phase::Stomp || state==Phase::Falling || state==Phase::Land || !hp)return r;
    for(auto box:boxes) {
        if(damage>0 && swing!=lastSwing && overlap(box,blade)){
            auto result=strike(blade,swing,damage);
            result.hurt=r.hurt&&hp>0;result.from=r.from;
            return result;
        }
        if(overlap(box,player)){r.hurt=true;r.from=box.x+box.w*.5f;}
    }
    return r;
}

Result Boss::contact(Rect player,Rect weapon,int swing,int damage){
    auto hit=strike(weapon,swing,damage);
    if(active&&hp)for(auto& s:shots)if(s.life&&overlap({s.x-11,s.y-11,22,22},player)){
        hit.hurt=true;hit.from=s.x;s.life=0;
    }
    if(!hit.hit && active && hp && state!=Phase::Stomp && state!=Phase::Falling && state!=Phase::Land)
        for(auto b:boxes)if(overlap(b,player)){hit.hurt=true;hit.from=b.x+b.w*.5f;break;}
    return hit;
}
// A second contact rectangle or a skill uses the current pose without
// advancing its clock. Negative ids are projectiles and do not reset a swing.
Result Boss::strike(Rect blade,int swing,int damage,dual25::Filter gate){
    Result r;
    if(!active||!hp||damage<=0||(swing>=0&&swing==lastSwing)||state==Phase::Stomp||
       state==Phase::Falling||state==Phase::Land||state==Phase::Dying||state==Phase::Dead)return r;
    for(auto box:boxes)if(overlap(box,blade)&&gate.allows(box.x,box.y,box.w,box.h)){
        if(swing>=0)lastSwing=swing;
        hp=std::max(0,hp-damage);
        r.hit=true;
        r.x=std::clamp(blade.x+blade.w*.5f,box.x,box.x+box.w);
        r.y=std::clamp(blade.y+blade.h*.5f,box.y,box.y+box.h);
        if(level+1<int(floors.size()) && hp*int(floors.size())<=maxHp*(int(floors.size())-level-1))enter(Phase::Stomp);
        else if(!hp){enter(Phase::Dying);r.died=true;}
        break;
    }
    return r;
}
}
