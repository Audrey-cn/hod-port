    // Exactly one atlas change per set of parts. Rotate around each OPD
    // origin, including its pivot offset and the selected facing direction.
    void rotated(const Play& p,const Sheet& a,int action,int tick,float x,float y,int dir,float radians,float scale=1,float opacity=1,bool topAnchored=false){
        if(radians==0&&scale==1&&opacity==1&&!topAnchored){actor(p,a,action,tick,x,y,dir);return;}
        const auto* f=a.frame(action,tick);
        if(!f)return;
        float cx=x-viewX,cy=y-viewY;
        float radius=float(std::abs(f->dx)+std::abs(f->dy)+f->w+f->h)*scale;
        if(cx < -radius||cy < -radius||cx>width+radius||cy>height+radius)return;
        if(bound!=a.t.id){flush();bound=a.t.id;}
        float c=std::cos(radians),s=std::sin(radians);
        float ox=float(f->dx),oy=topAnchored?0.f:float(f->dy);
        // The atlas carries premultiplied pixels; opacity must scale RGB too.
        Color bias{opacity,opacity,opacity,opacity};
        auto vertex=[&](int u,int v){
            float dx=(ox+u)*scale*dir,dy=(oy+v)*scale;
            return Vertex{(cx+dx*c-dy*s)/width,(cy+dx*s+dy*c)/height,
                float(f->x+u)/a.t.w,float(f->y+v)/a.t.h,bias};
        };
        auto tl=vertex(0,0),tr=vertex(f->w,0),br=vertex(f->w,f->h),bl=vertex(0,f->h);
        batch.insert(batch.end(),{tl,tr,br,tl,br,bl});
    }
    // +SearchLight beam/glow use the original search00 textures packed in
    // the mechanisms atlas (ids 89/90). The cone is clipped by the terrain
    // ceiling height stored in beamLength; its UV spans the soft-edged beam
    // strip so the alpha falls off at the cone edges like the original quad.
    void beamCone(const Play& p,float x,float bottom,float top,float halfWidth,float opacity){
        (void)p;
        const auto* f=mechanisms.frame(89,0);
        if(!f||top>=bottom||halfWidth<=0)return;
        if(x+halfWidth<viewX||x-halfWidth>viewX+width||top>viewY+height||bottom<viewY)return;
        if(bound!=mechanisms.t.id){flush();bound=mechanisms.t.id;}
        Color bias{opacity,opacity,opacity,opacity};
        auto vertex=[&](float px,float py,float u,float v){
            return Vertex{(px-viewX)/width,(py-viewY)/height,
                (float(f->x)+u*float(f->w))/mechanisms.t.w,
                (float(f->y)+v*float(f->h))/mechanisms.t.h,bias};
        };
        auto tl=vertex(x-halfWidth,top,0.f,0.f);
        auto tr=vertex(x+halfWidth,top,1.f,0.f);
        auto ap=vertex(x,bottom,0.5f,1.f);
        batch.insert(batch.end(),{tl,tr,ap});
    }
    void beamGlow(const Play& p,float x,float y,float scale,float opacity){
        (void)p;
        const auto* f=mechanisms.frame(90,0);
        if(!f)return;
        float w=float(f->w)*scale,h=float(f->h)*scale;
        float left=x-w*.5f-viewX,top=y-h*.5f-viewY;
        if(left>=width||top>=height||left+w<=0||top+h<=0)return;
        blit(mechanisms.t,left,top,w,h,float(f->x),float(f->y),float(f->w),float(f->h),Color{1,1,1,opacity});
    }
    void machinery(const Play& p){
        using stage20::Kind;
        using stage20::Mechanisms;
        if(p.machines.visible(viewX,viewY,width,height)){
            p.machines.draw(p.props,p.ticks,[&](int action,int age,float x,float y,int dir,float angle){
                if(x<viewX-416||x>viewX+width+416||y<viewY-512||y>viewY+height+512)return;
                rotated(p,machineSheet,action,age,x,y,dir,angle);
            });
        }
        for(const auto& a:p.props.list){
            float x=a.x,y=a.y;
            int t=p.ticks,age=t-a.start;
            float margin=a.kind==Kind::Fire?float(p.props.pillars[a.targetX].length+64):a.kind==Kind::Hammer?1500.f:a.kind==Kind::Mask?816.f:a.kind==Kind::Cells?896.f:432.f;
            if(x<viewX-margin||y<viewY-margin||x>viewX+width+margin||y>viewY+height+margin)continue;
            auto sprite=[&](int id,int frame){actor(p,mechanisms,id,frame,x,y);};
            switch(a.kind){
            case Kind::Lever:{
                bool on=a.initial!=(a.start>=0);
                float f=a.thrown<0?1.f:stage20::SwitchDrive::pose(false,t-a.thrown);
                if(!on)f=1-f;
                sprite(f<.25f?25:f<.75f?26:27,0);sprite(24,0);break;
            }
            case Kind::Plate:{
                float f=0;
                if(a.plate.phase==stage20::PlateDrive::Pressing)
                    f=stage20::SwitchDrive::pose(true,t-a.plate.pressTick);
                else if(a.plate.phase==stage20::PlateDrive::On)f=1;
                else if(a.plate.phase==stage20::PlateDrive::Releasing)
                    f=1-stage20::SwitchDrive::pose(true,t-a.plate.phaseTick);
                if(f<1)y+=4*f;
                sprite(f<1?28:29,0);break;
            }
            case Kind::Horizontal:
            case Kind::Gate:{
                if(a.kind==Kind::Gate&&a.type==3)break;
                int d=Mechanisms::rise(a,t);
                if(d>=a.extent)break;
                bool horizontal=a.kind==Kind::Horizontal;
                auto& sheet=(horizontal||a.subtype)?deviceSheet:mechanisms;
                if(const auto* f=sheet.frame(horizontal?(a.extent==320?37:38):36,0)){
                    int w=horizontal?std::min(f->w,a.extent-d):f->w;
                    int h=horizontal?f->h:std::min(f->h,a.extent-d);
                    int offset=a.travel>0||horizontal?0:f->h-h;
                    blit(sheet.t,x-viewX+f->dx+(horizontal?d:0),y-viewY+f->dy+(!horizontal&&a.travel>0?d:0),w,h,
                         f->x,f->y+offset,w,h);
                }
                break;
            }
            case Kind::Chest:{
                if(a.type==4){
                    if(!p.defeated())break;
                    y+=32;
                }
                // 823A87A0 selects action 0 for types 0 and 6 (default palette
                // row 0), and the row increment table at 0x821D57B8 maps type
                // 6 to row 0 like type 0. Types 1..5 add rows above the frame
                // default row 1. Use the matching wooden bank for hard type 6.
                int bank=Mechanisms::chestBank(a.type);
                sprite(4*bank+(a.start<0?0:age<69&&!p.cleared?1:3),a.start<0?0:age);
                if(a.start>=0&&age<55)sprite(35,age);
                break;
            }
            case Kind::Mirror:
                if(a.type==2)actor(p,deviceSheet,24,t,x,y);else sprite(31,t);
                sprite(35,t);break;
            case Kind::Hook:sprite(32,t);break;
            case Kind::Gear:sprite(40+a.type,t);break;
            case Kind::Cog:rotated(p,mechanisms,84,0,x,y,1,Mechanisms::angle(a,t));break;
            case Kind::Bell:rotated(p,mechanisms,30,0,x,y,1,Mechanisms::angle(a,t));break;
            case Kind::Pendulum:{
                float angle=Mechanisms::angle(a,t);
                auto [ex,ey]=stage20::BladeDrive::endpoint(a,t);
                rotated(p,mechanisms,66+a.type,0,x,y,1,-angle);
                actor(p,mechanisms,a.type>=3?65:64,0,ex,ey);
                break;
            }
            case Kind::Rotor:{
                auto angle=Mechanisms::angle(a,t);
                for(int i=0;i<(a.type?2:4);i++,angle+=a.type?3.14159265f:1.57079633f)
                    rotated(p,mechanisms,80+(i%3),0,x,y,1,angle);
                rotated(p,mechanisms,83,0,x,y,1,angle);
                break;
            }
            case Kind::Fire:{
                float angle=a.type==1?3.141593f:a.type==2?-1.570796f:a.type==3?1.570796f:0;
                rotated(p,mechanisms,76,t,x,y,1,angle);
                const auto& emitter=p.props.pillars[a.targetX];
                int vx=stage20::Pillar::dx[a.type],vy=stage20::Pillar::dy[a.type];
                for(auto& s:emitter.plume)if(s.live&&s.opacity>0){
                    float px=emitter.x+int(s.travel*vx)-s.jitter*vy;
                    float py=emitter.y+int(s.travel*vy)+s.jitter*vx;
                    rotated(p,mechanisms,72+s.action,t,px,py,s.flip?-1:1,angle,s.scale,s.opacity);
                }
                break;
            }
            case Kind::Cells:
                if(auto f=deviceSheet.frame(14+a.type,0)){
                    float l=x-a.extent*.5f-viewX,top=y-a.extent*.5f-viewY;
                    for(int j=0;j<a.targetY;++j)for(int i=0;i<a.targetX;++i)
                        blit(deviceSheet.t,l+i*a.extent,top+j*a.extent,a.extent,a.extent,f->x,f->y,f->w,f->h);
                }
                break;
            case Kind::Mask:
                if(a.start<0){
                    int key=1000+a.type*64+a.subtype*2;
                    actor(p,deviceSheet,key,0,x,y);
                    actor(p,deviceSheet,key+1,0,x,y);
                }
                break;
            case Kind::Painting:
                actor(p,deviceSheet,20,0,x,y);
                actor(p,deviceSheet,21+(t/8)%2,0,x,y-90);
                break;
            case Kind::Frame:
                actor(p,mechanisms,35,t,x,y+24);
                break;
            case Kind::Turn:
                actor(p,deviceSheet,0,a.start<0?0:std::max(0,stage20::TurnDrive::frame(age,a.targetX)),x,y);
                break;
            case Kind::Crumble:{
                int frame=a.start<0?stage20::CrumbleDrive::crackFrame(a.crumbleTime)
                                   :stage20::CrumbleDrive::debrisFrame(a.start,t);
                if(frame>=0)
                    actor(p,deviceSheet,2+a.type,frame*stage20::CrumbleDrive::frameTicks,
                          x,y+8+stage20::CrumbleDrive::debrisDrop(a.start,t));
                break;
            }
            case Kind::Crate:actor(p,deviceSheet,5,0,x,y);break;
            case Kind::Maiden:actor(p,deviceSheet,a.start<0||age>=90?7:age<45?10:9,age,x,y);break;
            case Kind::Lamp:actor(p,deviceSheet,11+(t/12)%2,0,x,y);break;
            case Kind::Hand:
                rotated(p,deviceSheet,25,0,x,y,1,t*.00436f);
                rotated(p,deviceSheet,26,0,x,y,1,t*.0003636f);
                break;
            case Kind::SwingBlade:
            case Kind::CeilingBlade:
            case Kind::CeilingSpike:
            case Kind::FallingCeiling:{
                auto [xx,yy]=Mechanisms::bladeEnd(a,t);
                int key=a.kind==Kind::CeilingSpike?32:a.kind==Kind::FallingCeiling?34:30;
                float len=std::hypot(yy-y,xx-x);
                float r=std::atan2(x-xx,yy-y);
                if(a.kind==Kind::SwingBlade){
                    // 823A1690 places the three hit boxes around the rotated
                    // crown at pivot+R(0,len+32..36), while the blade texture
                    // hangs down from its top-center attachment at the chain
                    // end. Keep the crown rotated on the same ray as the chain
                    // instead of drawing an upright sprite at the old pivot.
                    for(float q=16;q<len-2;q+=16)
                        rotated(p,deviceSheet,key,0,x+(xx-x)*q/len,y+(yy-y)*q/len,1,r);
                    rotated(p,deviceSheet,key+1,0,xx,yy,1,r,1,1,true);
                }else{
                    for(float q=16;q<len-22;q+=16)rotated(p,deviceSheet,key,0,x+(xx-x)*q/len,y+(yy-y)*q/len,1,r);
                    actor(p,deviceSheet,key+1,0,xx,yy);
                }
                break;
            }
            case Kind::Decoration:
                actor(p,deviceSheet,100+32*a.type+8*a.extent+a.subtype,t,x,y);
                break;
            case Kind::HitSwitch:actor(p,mechanisms,32,t,x,y);break;
            case Kind::Projector:{
                // 823BF7F8 + 823C1728 + 823C0870: the fixture sparkles and,
                // while enabled (start>=0), projects the upward cone to the
                // first wall/ceiling above the SET floor coordinate.
                actor(p,mechanisms,86,t,x,y);
                if(a.start>=0){
                    float h=std::max(1.f,std::min(1280.f,a.beamLength));
                    float top=y-h;
                    rotated(p,mechanisms,88,0,x,y,1,t*.0036f);
                    beamCone(p,x,y,top,h*.36f,.88f);
                }
                break;
            }
            case Kind::Hammer:
                rotated(p,deviceSheet,40,0,x,y,1,Mechanisms::hammerAngle(a,t));
                break;
            case Kind::EnemyLock:
            case Kind::Floor:
            case Kind::Rock:break;
            }
        }
        // Rock projectiles spawned by the SET spawners use the original
        // paobj action 0 flame (mechanisms id 85), one 84-tick cycle.
        for(const auto& s:p.props.rocks)if(s.active)
            actor(p,mechanisms,85,s.age,s.x,s.y,s.dir);
        for(const auto& d:p.bag.items())if(!d.taken)actor(p,item,d.id&65535,p.ticks,d.x,d.y);
        for(const auto& a:p.props.list)if(a.kind==Kind::Floor&&p.boss.floorIntact(a.y))
            actor(p,bossSheet,3,0,a.x,a.y);
        for(const auto& v:p.boss.sprites())rotated(p,bossSheet,v.action,v.age,v.x,v.y,v.dir,v.angle);
    }
