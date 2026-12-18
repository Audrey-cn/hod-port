#pragma once
namespace raid23 {
// The three forms share one ENEM pool. Thresholds are evaluated on
// live HP without clamping overkill to a phase boundary (1FF8).
inline void Encounter::ryuTick(const topology19::Terrain& map,float px,float py){
    auto& a=ryu;
    RaidDraws rng{(std::uint64_t(hard)<<63)|std::uint64_t(stage),a.draws};
    auto pose=[&](int n){action=100+n;a.pose=n;age=0;};
    auto next=Ryu::form(hp,maxHp);
    if(next>a.phase){
        a.phase=next;a.streak=a.variant=a.last=a.frame=0;
        a.velocity=a.lift=0;y=baseY;
        if(next==2){x=std::clamp(4128.f,float(arena.left+80),float(arena.right-32));dir=-1;}
        enter(State::Recover,fc24::delay(1.5f)+fc24::delay(1.f));
        pose(next==1?2:4);
        return;
    }
    if(state!=State::Casting){
        if(time<deadline){
            if(a.phase==1&&a.pose==2&&age>=fc24::delay(1.5f))pose(3);
            if(a.phase==2&&a.pose==4&&age>=fc24::delay(1.5f))pose(5);
            return;
        }
        int previous=a.last;
        int choice=a.choose(rng,px,x,hp,maxHp);
        a.frame=0;
        ++turn;enter(State::Casting,0);
        dir=a.phase==2?-1:a.facing;
        if(a.phase==0){
            pose(choice==2||choice==4?1:0);
            float speed=a.enhanced?89.909996f:59.94f;
            a.velocity=dir*speed*(choice==2?3.f:choice==1?1.f:0.f);
            if(choice==2)a.lift=a.enhanced?-329.66998f:-299.69998f;
        }else if(a.phase==1){
            pose(choice==1?3:choice==2?12:13);
            a.velocity=choice==1?29.97f*dir:0;
        }else{
            if(choice==1)pose(6);
            if(choice==2)pose(previous==2?9:7);
            if(choice==3){
                a.variant=a.enhanced&&rng.next()%1000<300;
                if(!a.variant){
                    float angle=float(std::atan2(double(py-(y-130)),double(px-(x-50))));
                    for(int i=0;i<3;++i){
                        int delta=int((rng.next()>>3)%30)+35*i-50;
                        float theta=std::fma(float(delta),.01745329238f,angle);
                        if(theta<0)theta+=fc24::pi2;
                        a.angles[i]=std::min(360,int((theta/fc24::pi2)*360.f))/2;
                    }
                }
                pose(previous==4?4:7);
            }
            if(choice==4){a.variant=int((rng.next()>>3)%3);pose(4);}
        }
        return;
    }
    ++a.frame;
    constexpr float dt=fc24::step;
    auto submit=[&](float ox,float oy,float dx,float dy,int type,std::uint32_t flags,float param){
        // Spawn points, type ids and descriptor flags come from the enemy DLL
        // sub_8BF17128 records. Flight still uses the retained native speed
        // until the base shot integration is recovered.
        float length=std::hypot(dx,dy);
        if(length<=0)return;
        for(auto& b:shots)if(!b.life){
            b={ox,oy,dx*3.4f/length,dy*3.4f/length,0,190,Shot::Aim};
            b.ryu=true;b.originalType=type;b.originalFlags=flags;b.originalParam=param;
            ++fired;break;
        }
    };
    bool end=false;
    if(a.phase<2){
        if(a.velocity){
            float nx=std::fma(a.velocity,dt,x);
            if(nx<arena.left+16||nx>arena.right-16||map.wall(int(nx)+16*dir,int(y)-12)){
                a.velocity=-a.velocity;dir=a.facing=-dir;
            }else x=nx;
        }
        if(!a.phase&&a.last==2){
            // Common gravity stays in the terrain adapter pending recovery
            // of the original actor integration step.
            a.lift=std::fma(960.f,dt,a.lift);
            y=std::fma(a.lift,dt,y);
            if(y>=baseY){y=baseY;end=true;}
        }else if(!a.phase&&a.last==3){
            if(a.frame==fc24::delay(.75f)){
                float spot=std::fma(62.285713f,float(a.variant),3724.f);
                if(spot>=arena.left+16&&spot<arena.right-16&&!map.wall(int(spot),int(baseY)-12))x=spot;
            }
            end=a.frame>=fc24::delay(1.5f);
        }else{
            if(!a.phase&&a.last==4&&a.frame==fc24::delay(.5f))
                submit(x+24*dir,y-16,float(dir),0,4,0x4000010Au,1.0f);
            if(a.phase&&a.last>1&&a.frame==fc24::delay(std::fma(-15.f,.01668335125f,.5f)))
                submit(x+16*dir,y-(a.last==2?34:17),float(dir),0,4,0x400040AAu,1.0f);
            end=a.frame>=fc24::delay(1.f);
        }
    }else if(a.last==1){
        end=age>=duration(stage,action);
    }else if(a.last==2){
        if(age>=duration(stage,action)){
            if(a.pose==7){
                pose(9);
                if(a.enhanced)submit(px,y-160,0,1,2,0x4000000Au,1.0f);
            }else if(a.pose==9)pose(10);
            else end=true;
        }
    }else if(a.pose==7){
        if(age>=duration(stage,action))pose(4);
    }else if(a.pose==4){
        if(age>=fc24::delay(a.last==3?.5f:1.f)){
            pose(8);
            if(a.last==3){
                if(a.variant)submit(x-50,y-130,px-x+50,py-y+130,4,0x4000100Au,1.0f);
                else for(int degrees:a.angles){
                    float theta=2*degrees*.01745329238f;
                    submit(x-50,y-130,std::cos(theta),std::sin(theta),5,0x4000900Au,1.0f);
                }
            }else if(a.variant==1){
                for(int i=-4;i<=4;++i){
                    float column=px+i*60;
                    if(column>=3710&&column<=4180)submit(column,y-160,0,1,2,0x4000000Au,1.0f);
                }
            }else if(a.variant==0)submit(x-100,y-130,px-x+100,py-y+130,4,0x4000100Au,1.0f);
            else submit(x-100,y-130,-1,0,4,0x4000100Au,1.0f);
        }
    }else end=age>=duration(stage,action);
    if(end){
        a.velocity=a.lift=0;
        enter(State::Recover,fc24::delay(a.enhanced?.3f:.4f));
        pose(a.phase==2?5:a.phase==1?3:0);
    }
}
}
