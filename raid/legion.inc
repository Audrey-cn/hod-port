// Local +Y is the forward axis of Region's OPD pieces. Use the same atlas,
// projection and premultiplied batch as actor(), without a matrix per arm.
bool legionActors(const Play& p,float opacity){
    const auto& r=p.raid;
    if(!r.legion()||!raidSheet.frame(1125,0))return false;
    const float x=r.x,y=r.regionY();
    const auto& reg=r.region;
    Color tint{1,1,1,opacity};
    auto piece=[&](int pose,float ox,float oy,float dx,float dy,float alpha,float length=0.f){
        auto f=raidSheet.frame(1000+pose,0);
        if(!f||alpha<=0)return;
        auto t=raidSheet.t;
        if(bound!=t.id){flush();bound=t.id;}
        auto vert=[&](int i,int j){
            float u=f->dx+i*f->w,v=length>0?length*j:f->dy+j*f->h;
            return Vertex{(ox-viewX+dy*u+dx*v)/width,(oy-viewY-dx*u+dy*v)/height,
                          float(f->x+i*f->w)/t.w,float(f->y+j*f->h)/t.h,{alpha,alpha,alpha,alpha}};
        };
        auto a=vert(0,0),b=vert(1,0),c=vert(1,1),d=vert(0,1);
        batch.insert(batch.end(),{a,b,c,a,c,d});
    };
    if(!reg.mask)actor(p,raidSheet,1125,0,x,y,1,tint);
    else{
        for(int i=0;i<8;++i)if(reg.mask&(1<<i)){
            const auto& arm=reg.arms[i];
            float dx=arm.dx,dy=arm.dy;
            float tipX=x+arm.radius*dx,tipY=y+arm.radius*dy;
            piece(arm.pose,x+arm.ax,y+arm.ay,dx,dy,opacity);
            piece(arm.mouth,tipX-18*dx,tipY-18*dy,dx,dy,opacity);
            const auto& ray=arm.ray;
            if(!ray.pose||r.state==raid23::State::Dying)continue;
            if(!ray.phase)piece(ray.pose,tipX,tipY,dx,dy,opacity);
            else if(ray.length>0){
                float alpha=ray.opacity*opacity;
                piece(99+(r.time/3)%2,tipX,tipY,dx,dy,alpha,ray.length);
                piece(96,tipX,tipY,dx,dy,alpha);
                piece(101+(r.time/3)%3,tipX+ray.length*dx,tipY+ray.length*dy,dx,dy,alpha);
            }
        }
        actor(p,raidSheet,1000,0,x,y,1,tint);
        constexpr int shell[]={78,75,71,68,64,89,85,82,60};
        for(int id:{5,3,4,7,1,0,6,2,8})if(!(reg.mask&(1<<id)))
            actor(p,raidSheet,1000+shell[id],0,x,y,1,tint);
    }
    for(auto& b:r.shots)if(b.life){
        if(b.kind==raid23::Shot::Husk)
            actor(p,raidSheet,1104+(b.age/5)%8,0,b.x,b.y,b.vx>0?1:-1);
        else {
            float speed=std::hypot(b.vx,b.vy);
            if(speed>0)piece(118,b.x,b.y,b.vx/speed,b.vy/speed,1.f);
        }
    }
    return true;
}
