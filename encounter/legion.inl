#pragma once
namespace raid23 {
inline Rect Encounter::plateBox(int id)const{
    auto b=detail::regionShell[id];
    return {x+b.x,regionY()+b.y,float(b.w),float(b.h)};
}
inline int Encounter::regionPart(Rect box)const{
    for(int i=0;i<9;++i)if(!(region.mask&(1<<i))&&box.overlaps(plateBox(i)))return i;
    if((region.mask&256)&&box.overlaps(plateBox(9)))return 9;
    return -1;
}
inline Rect Encounter::regionTarget(bool limbOnly)const{
    // Preserve the reachable underside through each shell change. Every
    // remaining plate is independently collidable, even when not targeted.
    if(!limbOnly)return plateBox((region.mask&256)?9:8);
    if(region.mask==Legion::all)return {};
    for(int i:{0,1,7,2,6,3,5,4})if(!(region.mask&(1<<i)))return plateBox(i);
    return {};
}
inline bool Encounter::regionContact(Rect body)const{
    if(regionPart(body)>=0)return true;
    for(auto& arm:region.arms)if(arm.ray.pose && arm.ray.phase && arm.ray.opacity>0){
        float ox=x+arm.radius*arm.dx,oy=regionY()+arm.radius*arm.dy;
        // Segment versus player bounds, expanded by the live beam radius.
        float near=0,far=arm.ray.length,w=5.f*arm.ray.opacity;
        auto axis=[&](float p,float v,float lo,float hi){
            if(std::abs(v)<.00001f)return p>=lo&&p<=hi;
            float a=(lo-p)/v,b=(hi-p)/v;
            near=std::max(near,std::min(a,b));far=std::min(far,std::max(a,b));
            return near<=far;
        };
        if(axis(ox,arm.dx,body.x-w,body.x+body.w+w)&&axis(oy,arm.dy,body.y-w,body.y+body.h+w))return true;
    }
    return false;
}
inline void Encounter::regionTick(const topology19::Terrain& map,float px,float py){
    auto& r=region;
    RaidDraws rng{(std::uint64_t(hard)<<63)|std::uint64_t(stage),r.draws};
    // Keep native pursuit in the horizontal terrain adapter. Vertical
    // speed and period are the bobbing fields in 8BF122C0.
    r.bob=std::fma(Legion::dt,Legion::pi*.25f,r.bob);
    if(r.bob>=Legion::pi*2)r.bob-=Legion::pi*2;
    y=std::min(baseY,std::fma(5.f*Legion::dt,float(std::sin(double(r.bob))),y));
    dir=px>x?1:-1;
    auto nx=x+std::clamp(px-dir*54.f-x,-1.f,1.f);
    if(nx>=arena.left+110&&nx<arena.right-110&&!map.wall(int(nx),int(regionY())))x=nx;
    auto make=[&](float ox,float oy,float vx,float vy,Shot kind){
        for(auto& b:shots)if(!b.life){b={ox,oy,vx*Legion::dt,vy*Legion::dt,0,190,kind};++fired;return;}
    };
    bool casting=state==State::Casting;
    r.step(Legion::dt,[&](int id,int i){
        auto& arm=r.arms[i];
        if(id==6){arm.ray.start();++fired;return;}
        if(id==100){
            float ox=std::fma(arm.dx,10.f,x)+(arm.radius-18)*arm.dx;
            float oy=std::fma(arm.dy,10.f,regionY())+(arm.radius-18)*arm.dy;
            make(ox,oy,280*arm.dx,280*arm.dy,Shot::Ember);
        }
    });
    if(casting){
        if(!r.active)enter(State::Recover,fc24::delay(r.mask==511?2.f:3.f)+1);
        return;
    }
    if(time>=deadline){
        int sector=Legion::sector(px-x,py-regionY());
        int mode=r.choose(rng,sector,hp,maxHp);
        r.begin(mode);++turn;
        enter(State::Casting,0,mode==5?0:mode<=1?1:2);
    }else if(r.mask!=511){
        if((r.idle-=Legion::dt)<0){
            r.idle=r.enhanced?.4f:.6f;
            int i=rng.range(0,90000)/10000;
            if(!(r.mask&(1<<i))){
                float angle=(i+2)*Legion::pi*.25f;
                float ox=float(rng.range(-20,21)),oy=float(rng.range(-20,21));
                if(i!=8){ox+=70.f*float(std::cos(angle));oy+=70.f*float(std::sin(angle));}
                int side=rng.range(0,10000)<5000?-1:1;
                // The native adapter still supplies gravity to the shed
                // bodies. The owner DLL only submits position and facing.
                make(x+int(ox),regionY()+int(oy),side*45,-60,Shot::Husk);
            }
        }
    }
}
}
