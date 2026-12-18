#pragma once
namespace raid23 {
inline void Encounter::initPaths(const topology19::Terrain& map){
    // 8BF12870 scans vertically through the SET anchor, then horizontally
    // through the top clear cell. HIT2 supplies the native wall callback.
    int cx=get(stage)->x,cy=get(stage)->y;
    auto scan=[&](int dx,int dy,int tx,int ty){
        int u=tx,v=ty;
        while(u+dx>=arena.left&&u+dx<arena.right&&v+dy>=arena.top&&v+dy<arena.bottom&&
              !map.wall(u+dx,v+dy)){u+=dx;v+=dy;}
        return ((dx?u:v)/16)*16+8;
    };
    int top=scan(0,-16,cx,cy),bottom=scan(0,16,cx,cy);
    int left=scan(-16,0,cx,top),right=scan(16,0,cx,top);
    if(right-left<96){left=arena.left+8;right=arena.right-8;}
    if(bottom-top<96){top=arena.top+8;bottom=arena.bottom-8;}
    paths.init(cx,cy,left+16,top+16,right-16,bottom-16);
}
inline void Encounter::swarmTick(float px,float py){
    constexpr float dt=fc24::step;
    int active=0;
    paths.angle=std::fma(fc24::pi2*.5f,dt,paths.angle);
    if(paths.angle>=fc24::pi2*.5f)paths.angle-=fc24::pi2;
    auto aim=[](Bolt& b,FlyPaths::Point p,float speed){
        float dx=p.x-b.x,dy=p.y-b.y;
        float length=std::sqrt(std::fma(dx,dx,dy*dy));
        float k=length<.0001f?0.f:speed*fc24::step/length;
        b.vx=dx*k;b.vy=dy*k;
    };
    for(auto& b:shots)if(b.life){
        int slot=int(&b-shots.data());
        if(b.kind==Shot::Fly){
            if(!b.route){
                if(!b.waypoint&&(!deadline||time<deadline))aim(b,paths.orbit(slot),350.f);
                else if(!b.waypoint){aim(b,{px,py-18},350.f);b.waypoint=1;}
            }else{
                FlyPaths::Point target;
                if(paths.target(target,slot,b.route,b.waypoint)){
                    float dx=target.x-b.x,dy=target.y-b.y;
                    if(dx*dx+dy*dy<=(dx-b.vx)*(dx-b.vx)+(dy-b.vy)*(dy-b.vy)
                      &&paths.target(target,slot,b.route,++b.waypoint))
                        aim(b,target,FlyPaths::speed(slot,b.route));
                }
            }
            b.advance();
            if(b.x<arena.left||b.x>=arena.right||b.y<arena.top||b.y>=arena.bottom){
                if(!b.route||b.waypoint>0)b.life=0;
            }
        }
        if(b.life)++active;
    }
    if(state==State::Waiting||state==State::Recover){
        if(time<deadline)return;
        RaidDraws rng{(std::uint64_t(hard)<<63)|std::uint64_t(stage),swarm.draws};
        swarm.choose(rng,Swarm::capacity(hp,maxHp,swarm.detach(hp,maxHp),swarm.enhanced),active);
        paths.angle=0;
        enter(State::Casting,0,swarm.action);
        deadline=0;
        return;
    }
    if(state!=State::Casting)return;
    if(!deadline){
        int id=swarm.emit(dt);
        if(id>=0)for(auto& b:shots)if(!b.life){
            int slot=int(&b-shots.data());
            auto origin=paths.anchor[0];
            b={origin.x,origin.y,0,0,0,1200,Shot::Fly};
            b.route=id;
            if(id){
                FlyPaths::Point first,second;
                if(paths.target(first,slot,id,0)&&paths.target(second,slot,id,1)){
                    b.x=first.x;b.y=first.y;
                    aim(b,second,FlyPaths::speed(slot,id));
                    b.x-=b.vx*37.5f;b.y-=b.vy*37.5f;
                }
            }
            ++fired;
            break;
        }
        if(swarm.sent>=swarm.count)deadline=time+(swarm.action==1?fc24::delay(9.f)+61:fc24::delay(.1f));
        return;
    }
    if(time>=deadline&&(swarm.action==1||!active)){
        int recovery=swarm.action==1?fc24::delay(3.f):fc24::delay(1.5f);
        enter(State::Recover,recovery+31);
    }
}
}
