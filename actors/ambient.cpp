#include "ambient.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <string_view>

namespace ambient19 {
namespace {
struct Pose { int end; Hitbox body,extra; };
struct Clip { int begin,end,ticks; };
struct Kind { std::string_view name; int hp,power,first,count; };
#include "private/enemies.inc"

const Clip& clip(const Kind& k,int action) {
    return clips[k.first+action];
}
Hitbox orient(Hitbox b,int dir) {
    // OPD source faces left. The exported atlas faces right.
    if (dir>0) b.x=-b.x-b.w;
    return b;
}
const Pose& pose(const Kind& k,int action,int age) {
    const auto& c=clip(k,action);
    return *std::upper_bound(poses+c.begin,poses+c.end,age,
        [](int t,const Pose& q){return t<q.end;});
}
void sync(Actor& a,const Kind& k) {
    if (a.action<0 || a.action>=k.count) a.action=a.age=0;
    const auto& c=clip(k,a.action);
    if (a.age<0 || a.age>=c.ticks) a.age=0;
    const auto& frame=pose(k,a.action,a.age);
    a.hitbox=orient(frame.body,a.dir);
    a.weapon={};
    if ((k.name=="axe_am" && a.action==4 && a.age>=17 && a.age<33) ||
        (k.name=="minoHD" && a.action==3 && a.age>=8 && a.age<16))
        a.weapon=orient(frame.extra,a.dir);
}
bool grounded(std::string_view name) {
    return name=="axe_am" || name=="ya_skl" || name=="boosk" ||
           name=="minoHD" || name=="honeb" || name=="fm68";
}
bool walker(std::string_view name) {
    return name=="axe_am" || name=="ya_skl" || name=="boosk" || name=="minoHD" || name=="fm68";
}
std::optional<int> support(const topology19::Terrain& map,int x,int y) {
    // The set file places several walking actors by their centre rather
    // than sole. Limit correction to one actor height; never change the seed.
    for (int row=y-2; row<=y+64;) {
        auto f=map.floor(x,row,y+64);
        if (!f) return {};
        if (*f>0 && !map.solid(x,*f-1)) return f;
        row=*f+1;
    }
    return {};
}
void advance(Actor& a,const topology19::Terrain& map) {
    // Conservative native patrol for the walk clip. These speeds are not
    // encoded in an OPD. Do not cross walls or unsupported edges.
    const int hw=std::clamp(a.hitbox.w/2,3,15);
    const int h=std::clamp(a.hitbox.h,12,66);
    const float dx=a.dir*0.25f;
    topology19::Body b{a.x,a.y,0,0,true};
    const auto ahead=map.floor(int(a.x+dx)+hw*a.dir,int(a.y)-hw,int(a.y)+hw);
    if (!ahead) { a.dir=-a.dir;return; }
    map.move(b,dx,0,hw,h);
    if (!b.grounded || b.wall) { a.dir=-a.dir;return; }
    a.x=b.x;
    a.y=b.y;
}
// Hit2 one-way platforms permit projectiles to pass. Check the leading
// edges at sub-tile intervals, including the muzzle and every room boundary.
bool clear(const topology19::Terrain& map,std::uint8_t room,int x,int y) {
    return room && map.room(x,y)==room && !map.solid(x,y);
}
bool fits(const topology19::Terrain& map,std::uint8_t room,float x,float y,Hitbox b) {
    const int left=int(std::floor(x))+b.x,top=int(std::floor(y))+b.y;
    const int right=left+b.w-1,bottom=top+b.h-1;
    for(int i=left;i<=right;i=std::min(i+8,right)) {
        if (!clear(map,room,i,top) || !clear(map,room,i,bottom)) return false;
        if (i==right) break;
    }
    for(int i=top+8;i<bottom;i+=8)
        if (!clear(map,room,left,i) || !clear(map,room,right,i)) return false;
    return b.w>0 && b.h>0;
}
bool trace(const topology19::Terrain& map,std::uint8_t room,
           float x,float y,float dx,float dy) {
    const int steps=std::max(1,int(std::ceil(std::max(std::abs(dx),std::abs(dy)))));
    for(int j=0;j<=steps;j++) {
        float t=float(j)/steps;
        if (!clear(map,room,int(x+t*dx),int(y+t*dy))) return false;
    }
    return true;
}
bool fly(Shot& q,const topology19::Terrain& map,const Kind& kind) {
    if (--q.remaining<=0) return false;
    if (++q.age>=clip(kind,q.action).ticks) q.age=0;
    q.hitbox=orient(pose(kind,q.action,q.age).body,q.dir);
    const int steps=std::max(1,int(std::ceil(std::max(std::abs(q.vx),std::abs(q.vy)))));
    for(int j=1;j<=steps;++j) {
        float t=float(j)/steps;
        if (!fits(map,q.room,q.x+t*q.vx,q.y+t*q.vy,q.hitbox)) return false;
    }
    q.x+=q.vx;
    q.y+=q.vy;
    q.vy+=q.gravity;
    if (q.name=="axe_am" && q.action==6 && q.remaining<=134) q.vy=0;
    return true;
}
bool overlaps(Hitbox b,float x,float y,float l,float t,float w,float h) {
    return b.w>0 && b.h>0 && x+b.x<l+w && x+b.x+b.w>l &&
           y+b.y<t+h && y+b.y+b.h>t;
}
// Native behavior parameters. Action lengths, poses and hitboxes come
// from OPD. Ranges, speeds, cooldowns and branch conditions do not.
int chooseAttack(std::string_view name,float dx,float dy) {
    const float d=std::abs(dx);
    if (name=="amala")
        return d>=40 && d<=208 && dy>38 && std::abs(dy-18-d)<=28 ? 2 : 0;
    if (std::abs(dy)>48 || d>232) return 0;
    if (name=="axe_am") return d<=32 ? 4 : 2;
    if (name=="ya_skl") return d>=24 && d<=176 ? 1 : 0;
    if (name=="minoHD") return d<=72 ? 2 : 0;
    if (name=="honeb" || name=="fm68") return std::abs(dy)<30 ? 1 : 0;
    return 0;
}
void start(Actor& a,int action) {
    a.action=action;
    a.age=0;
}
void flight(Actor& a,const topology19::Terrain& map,std::uint8_t room,
            float vx,float vy) {
    // Bat anchors sit directly under a ceiling before they detach.
    // A narrow core may leave the roost even as the wings overlap it.
    const int cx=int(a.x+vx),cy=int(a.y+vy);
    if (clear(map,room,cx+a.dir*4,cy) && clear(map,room,cx,cy)) {
        a.x+=vx;
        a.y+=vy;
    } else {
        a.dir=-a.dir;
        if (clear(map,room,int(a.x),cy)) a.y+=vy;
    }
}
}
Enemies::Enemies(const stage18::Stage& setup,const topology19::Terrain& map) {
    if (!map.valid()) return;
    shots.reserve(24);
    active.reserve(setup.requests().size());
    state_.reserve(setup.requests().size());
    const auto& requests=setup.requests();
    for (std::size_t index=0; index<requests.size(); ++index) {
        const auto& req=requests[index];
        if (!req.enabled(false)) continue;
        auto it=std::find_if(std::begin(kinds),std::end(kinds),
            [&](const Kind& k){return k.name==req.raw_name;});
        if (it==std::end(kinds)) continue;
        const Kind& k=*it;
        auto place=[&](float x,float y,int dir,std::uint32_t param,std::uint32_t member) {
            Actor a;
            a.name=req.raw_name;
            a.x=a.spawnX=x;
            a.y=a.spawnY=y;
            a.hp=a.maxHp=k.hp;
            a.dir=dir;
            a.power=k.power;
            a.visible=true;
            a.stageIndex=std::uint32_t(index);
            a.member=member;
            a.param=param;
            State s;
            s.kind=std::uint16_t(it-std::begin(kinds));
            if (grounded(k.name)) {
                if (auto floor=support(map,int(x),int(y))) {
                    s.supported=true;
                    a.y=float(*floor);
                }
            }
            sync(a,k);
            active.push_back(std::move(a));
            state_.push_back(s);
        };
        if (auto* e=std::get_if<stage18::Entry>(&req.body)) {
            place(float(e->arg4),float(e->arg5),e->arg6?1:-1,e->arg7,0);
        } else if (auto* r=std::get_if<stage18::Region>(&req.body); r && k.name=="sf_bor") {
            // Keep the source rectangle's population, using stable member
            // positions in place of the original randomized spawn scheduler.
            const int n=r->arg6;
            for (int m=0; m<n; ++m) {
                const float t=(m+0.5f)/n;
                place(r->first.x+t*(r->second.x-r->first.x),
                      r->first.y+t*(r->second.y-r->first.y),
                      r->arg8?1:-1,r->arg9,std::uint32_t(m));
            }
        }
    }
}

void Enemies::tick(const topology19::Terrain& map,float x,float y) {
    fired=false;
    if (!map.valid() || !std::isfinite(x) || !std::isfinite(y) ||
        x<0 || y<0 || x>map.width() || y>map.height()) return;
    const auto room=map.room(int(x),int(y)-18);
    std::erase_if(shots,[&](Shot& q){
        return !q.visible || q.owner>=state_.size() ||
               !fly(q,map,kinds[state_[q.owner].kind]);
    });
    for (std::size_t i=0;i<active.size() && i<state_.size();++i) {
        auto& a=active[i];
        auto& state=state_[i];
        if (!a.visible) continue;
        if (a.hp<=0) {
            a.hp=0;a.visible=false;a.hitbox={};a.weapon={};
            ++a.generation;
            continue;
        }
        const Kind& k=kinds[state.kind];
        const auto name=k.name;
        if (a.action<0 || a.action>=k.count) start(a,0);
        const int length=clip(k,a.action).ticks;
        if (state.cooldown>0) --state.cooldown;
        if (a.age<0 || a.age>=length-1) {
            a.age=0;
            if (name=="sf_bor") a.action=1;
            else if (name=="armc02") { if (a.action==1) a.action=2; }
            else if (name=="minoHD" && a.action==2) a.action=3;
            else if (name=="honeb" && (a.action==1 || a.action==2)) ++a.action;
            else if (a.action) {
                start(a,0);
                state.cooldown=name=="axe_am" ? 48 : 66;
            }
        } else ++a.age;
        const float dx=x-a.x,dy=y-a.y;
        const bool nearby=std::abs(dx)<640 && std::abs(dy)<360;
        if (!nearby) { sync(a,k);continue; }
        if (walker(name) && state.supported && a.action==0) advance(a,map);
        const int originY=int(a.y)-(grounded(name)?18:0);
        const auto sourceRoom=map.room(int(a.x),originY);
        const bool engaged=room!=0 && sourceRoom==room;
        if (engaged && name=="armc02" && a.action==0 &&
            std::abs(dx)<144 && std::abs(dy)<128) {
            start(a,1);
            state.dive=dy>0 ? 2*clip(k,2).ticks : 0;
            a.dir=dx>0 ? 1 : -1;
        } else if (engaged && ((name=="armc02" && a.action==2) ||
                   (name=="sf_bor" && a.action==1) || name=="nirus")) {
            const float speed=name=="armc02" ? 1.25f : .625f;
            if (name!="armc02" && std::abs(dx)>24) a.dir=dx>0 ? 1 : -1;
            // The first downstroke commits to a dive. Avoid instantaneous
            // homing reversals when a jumping target clears the roost.
            const float drop=state.dive ? 1.5f : std::clamp((dy-18)*.03125f,-.5f,.5f);
            if (state.dive) --state.dive;
            flight(a,map,room,speed*a.dir,drop);
        } else if (engaged && name=="eye" && a.action==0 && !state.cooldown) {
            start(a,1);
        } else if (engaged && a.action==0 && !state.cooldown &&
                   (state.supported || name=="amala")) {
            int action=chooseAttack(name,x-a.x,y-a.y);
            if (action && trace(map,room,a.x,float(originY),x-a.x,y-18-originY)) {
                if (name=="axe_am" && action==2) {
                    if (state.alternate && std::abs(dy)<20) action=3;
                    state.alternate=!state.alternate;
                }
                a.dir=x>a.x ? 1 : -1;
                state.spent=false;
                start(a,action);
            }
        }
        sync(a,k);
        if (!a.action || !engaged) { a.weapon={}; continue; }
        auto launch=[&](int action,float sx,float sy,float vx,float vy,float gravity) {
            Shot q;
            q.name=a.name;q.x=sx;q.y=sy;q.dir=a.dir;q.action=action;
            q.visible=true;q.vx=vx*a.dir;q.vy=vy;q.gravity=gravity;
            q.power=a.power;q.remaining=150;q.owner=std::uint32_t(i);q.room=room;
            q.hitbox=orient(pose(k,action,0).body,a.dir);
            if (!trace(map,room,a.x,float(originY),sx-a.x,sy-originY) ||
                !fits(map,room,sx,sy,q.hitbox)) return;
            shots.push_back(std::move(q));
            fired=true;
        };
        if (name=="axe_am" && ((a.action==2 && a.age==19) ||
                              (a.action==3 && a.age==18))) {
            // Frame 21 -> 22 (high) and 6 -> 7 (low) drop the held box.
            const auto held=orient(pose(k,a.action,a.age-1).extra,a.dir);
            const float sx=a.x+held.x+held.w*.5f,sy=a.y+held.y+held.h*.5f;
            // The two throws travel in distinct lanes. Drop the raised
            // axe into the head-height lane, where a crouch can evade it.
            if (a.action==2) launch(6,sx,sy,2.5f,1,0);
            else launch(7,sx,sy,2.5f,0,0);
        } else if (name=="ya_skl" && a.action==1 && a.age==36) {
            const float sx=a.x+a.dir*9,sy=a.y-34;
            const float t=std::clamp(std::abs(x-sx)/2.f,26.f,90.f);
            launch(6,sx,sy,2,(y-18-sy)/t-.03125f*(t-1),.0625f);
        } else if (name=="amala" && a.action==2 && a.age==50) {
            launch(7,a.x+a.dir*24,a.y+23,2.5f,2.5f,0);
        } else if (name=="honeb" && a.action==3 && a.age==8) {
            launch(5,a.x+a.dir*32,a.y-13,2,0,0);
        } else if (name=="fm68" && a.action==1 && a.age==110) {
            launch(4,a.x+a.dir*16,a.y-36,2.25f,0,0);
        }
    }
}
Contact Enemies::contact(float left,float top,float width,float height) {
    if (!(width>0 && height>0)) return {};
    for (auto& q:shots) {
        if (q.visible && overlaps(q.hitbox,q.x,q.y,left,top,width,height)) {
            q.visible=false;
            return {true,q.x,q.power};
        }
    }
    for (std::size_t i=0;i<active.size() && i<state_.size();++i) {
        const auto& a=active[i];
        if (!state_[i].spent && a.visible && a.hp>0 &&
            overlaps(a.weapon,a.x,a.y,left,top,width,height)) {
            state_[i].spent=true;
            return {true,a.x,a.power};
        }
    }
    return {};
}
}
