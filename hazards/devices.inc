// Mutable device state belongs to the world. Per-actor contacts never advance
// clocks or integrate box gravity twice in one cooperative step.
uint64_t digest()const {
    uint64_t v=0xcbf29ce484222325ULL;
    auto include=[&](uint32_t n){v=(v^n)*0x100000001b3ULL;};
    for(const auto& p:list){
        include(unsigned(p.kind));include(uint32_t(p.start));include(uint32_t(p.hit));
        if(p.thrown>=0)include(uint32_t(p.thrown));
        if((p.kind==Kind::Gate||p.kind==Kind::Horizontal)&&p.start>=0){
            const auto& d=p.drive;
            include(uint32_t(d.signal));include(d.mode|(d.direction<<8)|(d.queued<<9)|(d.requested<<10));
            include(std::bit_cast<uint32_t>(d.elapsed));include(std::bit_cast<uint32_t>(d.position));
        }
        if(p.kind==Kind::Crate){include(std::bit_cast<uint32_t>(p.x));include(std::bit_cast<uint32_t>(p.y));include(std::bit_cast<uint32_t>(p.vy));}
        if(p.kind==Kind::Plate){
            include(uint32_t(p.plate.phase)|(p.plate.flag<<8)|(p.plate.active<<9));
            include(uint32_t(p.plate.phaseTick));include(uint32_t(p.plate.pressTick));
            include(uint32_t(p.contactTick));
        }
        if(p.kind==Kind::FallingCeiling||p.kind==Kind::CeilingBlade||p.kind==Kind::CeilingSpike){
            include(uint32_t(p.ceilState)|(p.ceilArmed<<8)|(p.ceilLatch<<9));
            include(std::bit_cast<uint32_t>(p.ceilTimer));
            include(std::bit_cast<uint32_t>(p.ceilVel));
            include(std::bit_cast<uint32_t>(p.ceilPos));
            include(std::bit_cast<uint32_t>(p.ceilLimit));
        }
        if(p.kind==Kind::Crumble){
            include(std::bit_cast<uint32_t>(p.crumbleTime));
            include(uint32_t(p.crumbleContactTick));
            include(uint32_t(p.crumbleContacts));
        }
        if(p.kind==Kind::Rock){
            include(std::bit_cast<uint32_t>(p.rockTimer));
            include(uint32_t(p.rockRemaining)|(unsigned(p.rockDir>0)<<16));
        }
        if(p.kind==Kind::Projector)include(std::bit_cast<uint32_t>(p.beamLength));
        if(p.pendingTick>=0)include(uint32_t(p.pendingTick)|(p.pendingOn<<31));
    }
    for(const auto& p:pillars){
        include(p.mode|(p.lit<<8)|(p.requested<<9)|(p.next<<10));
        include(uint32_t(p.signal));include(p.through);include(p.length);
        include(std::bit_cast<uint32_t>(p.elapsed));
        include(std::bit_cast<uint32_t>(p.head));include(std::bit_cast<uint32_t>(p.tail));
        for(auto& s:p.plume)include(std::bit_cast<uint32_t>(s.travel)|uint32_t(s.live)<<31);
    }
    include(uint32_t(rocks.size()));
    for(const auto& s:rocks){
        include(uint32_t(s.age)|(s.dir>0?1u:0u)|(unsigned(s.active)<<2));
        include(std::bit_cast<uint32_t>(s.x));
        include(std::bit_cast<uint32_t>(s.y));
        include(std::bit_cast<uint32_t>(s.vx));
    }
    return v;
}
bool toggleable(int index)const {
    return size_t(index)<list.size()&&list[size_t(index)].child;
}
const Object* exitFor(const Object& a)const {
    if(a.kind==Kind::Frame)return a.parent>=0?&list[size_t(a.parent)]:nullptr;
    if(a.kind!=Kind::Painting)return nullptr;
    bool alternate=a.parent>=0&&list[size_t(a.parent)].start>=0;
    for(auto& frame:list)if(frame.kind==Kind::Frame&&frame.parent>=0&&
        &list[size_t(frame.parent)]==&a&&frame.subtype==int(alternate))return &frame;
    return nullptr;
}
bool transport(const topology19::Terrain& map,Body& b,const Object& a)const {
    int x=a.targetX,y=a.targetY;
    if(a.kind!=Kind::Mirror){
        auto* other=exitFor(a);
        if(!other)return false;
        x=int(other->x);y=int(other->y)+(other->kind==Kind::Frame?80:0);
    }
    auto floor=map.floor(x,y-16,y+20);
    if(!floor)return false;
    for(int dy=1;dy<=36;++dy)
        if(map.wall(x-6,*floor-dy)||map.wall(x+5,*floor-dy))return false;
    b={float(x),float(*floor),0,0,true};
    return true;
}
// Children receive the switch broadcast at its completion tick.  Gate and
// fire drives accept a future delivery tick, matching their original
// message order.  State-carrying children (light/portals, hammer, falling
// ceiling, projector) change at the same delivery tick instead of at the
// moment the lever is touched.
void signalChild(int index,bool on,int delivery,int tick){
    auto& child=list[size_t(index)];
    if(child.kind==Kind::Gate||child.kind==Kind::Horizontal){
        child.advance(tick-1);child.drive.send(on,delivery);child.start=tick;
    }else if(child.kind==Kind::Fire){
        pillars[size_t(child.targetX)].send(on,delivery);child.start=tick;
    }else if(child.kind==Kind::FallingCeiling||child.kind==Kind::CeilingBlade||child.kind==Kind::CeilingSpike){
        // 8239D640: 522 with a zero level is ignored; 521/522=on sets byte324
        // only while byte325 is clear. The latch (our ceilLatch) clears at
        // the end of the retract state, not when the switch turns off.
        if(!on)return;
        if(delivery<=tick){
            if(!child.ceilLatch)CeilingDrive::arm(child);
            child.start=delivery;child.pendingTick=-1;
        }else{
            child.pendingTick=delivery;child.pendingOn=true;
        }
    }else if(delivery<=tick){
        child.start=on?delivery:-1;child.pendingTick=-1;
    }else{
        child.pendingTick=delivery;child.pendingOn=on;
    }
}
void signalChildren(int index,bool on,int delivery,int tick){
    for(size_t j=0;j<list.size();++j)if(list[j].parent==index)signalChild(int(j),on,delivery,tick);
}
void applyPending(int tick){
    for(auto& a:list)if(a.pendingTick>=0&&a.pendingTick<=tick){
        if(a.kind==Kind::FallingCeiling||a.kind==Kind::CeilingBlade||a.kind==Kind::CeilingSpike){
            if(a.pendingOn){CeilingDrive::arm(a);a.start=a.pendingTick;}
        }else{
            a.start=a.pendingOn?a.pendingTick:-1;
        }
        a.pendingTick=-1;
    }
}
// 82392C40 / 82392850. A plate press (and release) changes the level after
// exactly six update ticks. The contact sample of tick-1 is closed at the
// head of the next logic tick so every seat's stance contributes once.
void updatePlates(int tick){
    for(size_t i=0;i<list.size();++i){
        auto& a=list[i];
        if(a.kind!=Kind::Plate||a.processedTick==tick)continue;
        a.processedTick=tick;
        bool contact=a.contactTick==tick-1;
        unsigned event=a.plate.update(contact,tick-1,tick,a.contactTick);
        if(event&PlateDrive::Pressed){
            a.thrown=a.plate.pressTick;a.start=a.plate.pressTick;
            signalChildren(int(i),true,a.plate.phaseTick+PlateDrive::delay,tick);
        }
        if(event&PlateDrive::ReleaseStarted)
            signalChildren(int(i),false,a.plate.phaseTick+PlateDrive::delay,tick);
        if(event&PlateDrive::TurnedOff)a.start=-1;
    }
}
// 82391D58 state 2: each 516 contact message increments +256 (reset at the
// end of the update); the model animation advances min(count,4)*0.25 ticks
// per dt until the 823D3330 24-tick target duration is reached.
void updateCrumble(int tick){
    for(auto& a:list)if(a.kind==Kind::Crumble&&a.start<0){
        if(a.crumbleContactTick==tick-1){
            int count=std::clamp(a.crumbleContacts,1,4);
            a.crumbleTime+=float(count)*0.25f*(1.f/60.f);
            if(a.crumbleTime>=CrumbleDrive::breakTime){
                a.start=tick;a.crumbleContacts=0;
            }
        }
    }
}
void trigger(int index,int tick){
    auto& a=list.at(size_t(index));
    if(a.kind==Kind::Chest&&a.start>=0)return;
    bool on=true;
    int delivery=tick;
    if(a.kind==Kind::Lever||a.kind==Kind::Plate){
        if(a.kind==Kind::Plate){
            if(a.plate.phase!=PlateDrive::Idle||a.plate.flag)return;
            if(a.thrown>=0&&tick-a.thrown<SwitchDrive::delay(true))return;
            a.plate.flag=true;a.plate.phase=PlateDrive::Pressing;
            a.plate.phaseTick=a.plate.pressTick=tick;
            a.thrown=tick;a.start=tick;
            signalChildren(index,true,tick+PlateDrive::delay,tick);
            return;
        }
        if(a.thrown>=0&&tick-a.thrown<SwitchDrive::delay(false)+SwitchDrive::delay(true))return;
        bool current=a.initial!=(a.start>=0);
        if(current&&!toggleable(index))return;
        on=!current;
        a.thrown=tick;
        a.start=(on!=a.initial)?tick:-1;
        delivery+=SwitchDrive::delay(false);
    }else{
        a.start=on?tick:-1;
    }
    if(a.kind==Kind::Chest)++opened;
    if(a.kind==Kind::Lever||a.kind==Kind::EnemyLock)
        signalChildren(index,on,delivery,tick);
}
void eraseWall(int x,int y,int tick){
    for(auto& a:list)if(a.kind==Kind::Mask&&a.targetX==x&&a.targetY==y&&a.start<0)
        a.start=tick;
}
// A short native swing uses the SET hinge. The decorative pose is
// deliberately excluded from combat until original damage data is known.
static float hammerAngle(const Object& a,int tick){
    if(a.start<0||tick<=a.start||tick-a.start>=120)return 0;
    float t=(tick-a.start)/120.f;
    return -.42f*std::sin(t*6.2831853f)*(1-t);
}
bool attackSwitch(float l,float t,float width,float height,int tick){
    for(auto& a:list)if(a.kind==Kind::HitSwitch&&a.parent>=0&&a.start<0&&
        l<a.x+28&&l+width>a.x-28&&t<a.y+28&&t+height>a.y-28){
        auto& hammer=list[a.parent];
        if(hammer.kind!=Kind::Hammer)continue;
        a.start=tick;hammer.start=tick;
        if(hammer.parent>=0)trigger(hammer.parent,tick);
        return true;
    }
    return false;
}
template<class Occupied>
void enemyLocks(const topology19::Terrain& map,int tick,Occupied occupied){
    for(size_t i=0;i<list.size();++i){
        auto& a=list[i];
        if(a.kind!=Kind::EnemyLock||a.start>=0)continue;
        auto room=map.room(int(a.x),int(a.y)-8);
        if(room&&!occupied(room))trigger(int(i),tick);
    }
}
static std::pair<float,float> bladeEnd(const Object& a,int tick) {
    if(a.kind==Kind::SwingBlade)return GuillotineDrive::endpoint(a,tick);
    if(a.kind==Kind::Pendulum)return BladeDrive::endpoint(a,tick);
    // 8239CF58 loads +268 = SET y + per-type anchor (32/40/0); 8239D2B8
    // moves +280 from 0 to the fall limit and back from that base.
    (void)tick;
    return {a.x,a.y+float(CeilingDrive::anchor(a))+a.ceilPos};
}
static int rise(const Object& o,int tick){
    if(o.start<0)return 0;
    auto d=o.drive;
    d.advance(tick,o.door(),o.speed,o.origin(),o.travel,o.kind==Kind::Horizontal);
    float shift=o.door()?(1-d.position)*o.extent:std::abs(d.position-o.origin());
    return std::clamp(int(shift),0,o.extent);
}
void gates(Body& b,float oldX,int tick){
    for(size_t i=0;i<list.size();++i){
        auto& a=list[i];
        if(a.kind==Kind::Plate&&b.grounded&&std::abs(b.x-a.x)<=16&&(std::abs(b.y-a.y)<=5 || a.y-b.y==16)){
            a.contactTick=tick;
            if(a.plate.phase==PlateDrive::Idle&&!a.plate.flag){
                a.plate.flag=true;a.plate.phase=PlateDrive::Pressing;
                a.plate.phaseTick=a.plate.pressTick=tick;
                a.thrown=tick;a.start=tick;
                signalChildren(int(i),true,tick+PlateDrive::delay,tick);
            }
        }
        if(a.kind!=Kind::Gate||a.type==3)continue;
        // A standalone door has no incoming SET signal.
        if(a.parent<0&&a.start<0&&std::abs(b.x-a.x)<72&&std::abs(b.y-a.y-64)<96){
            a.start=tick;a.drive.send(true,tick);
        }
        if(a.start>=0)a.advance(tick);
        int d=rise(a,tick);
        float top=a.y+(a.travel>0?d:0),bottom=a.y+a.extent-(a.travel<0?d:0);
        if(b.y<=top||b.y-36>=bottom||d==a.extent||std::abs(b.x-(a.x+8))>=14)continue;
        b.x=oldX<a.x+8?a.x-6:a.x+22;b.vx=0;b.wall=true;
    }
}
static bool supportsTop(const Object& a,int tick) {
    if(a.kind==Kind::Crumble)return CrumbleDrive::solid(a.start,tick);
    if(a.start<0)return true;
    int age=tick-a.start;
    return a.kind==Kind::Turn ? TurnDrive::frame(age,a.targetX)<0 : true;
}
// Cell rows are permanent one-way treads in this port. Query the same
// surface for end-of-stage rewards and player collision. Keep the chest
// in the source room even when the static HIT2 floor lies much lower.
static bool spans(const Object& a,float x){
    return x>=a.x-a.extent/2 && x<a.x-a.extent/2+a.extent*a.targetX;
}
bool supports(const Body& b,int ticks)const{
    if(!b.grounded)return false;
    for(const auto& a:list){
        if(a.kind==Kind::Cells&&spans(a,b.x)&&std::abs(b.y-a.y+a.extent/2)<.01f)return true;
        if((a.kind==Kind::Crumble||a.kind==Kind::Turn)&&supportsTop(a,ticks)
           &&std::abs(a.x-b.x)<=a.extent&&std::abs(b.y-a.y)<.01f)return true;
        if(a.kind==Kind::Lamp&&std::abs(a.x-b.x)<=60&&std::abs(b.y-a.y)<.01f)return true;
    }
    return false;
}
std::optional<int> ground(const topology19::Terrain& map,int x,int y)const{
    if(!map.valid()||x<0||x>=map.width()||y<0||y>=map.height())return {};
    auto floor=map.floor(x,y,map.height()-1);
    for(const auto& a:list)if(a.kind==Kind::Cells&&spans(a,float(x))){
        int top=int(a.y)-a.extent/2;
        if(top>=y-128&&(!floor||std::abs(top-y)<std::abs(*floor-y))
           &&map.room(x,top-1)==map.room(x,y))floor=top;
    }
    return floor;
}
void resolve(const topology19::Terrain& map,Body& b,float oldX,float oldY,int ticks,bool drop,bool advance){
    if(advance){
        applyPending(ticks);
        updatePlates(ticks);
        updateCrumble(ticks);
        for(auto& a:list)if(a.kind==Kind::FallingCeiling||a.kind==Kind::CeilingBlade||a.kind==Kind::CeilingSpike){
            float limit=144.f;
            if(map.valid()){
                auto ground=map.floor(int(a.x),int(a.y)+16,map.height()-1,false);
                if(ground)limit=float(*ground)-(a.y+CeilingDrive::anchor(a));
            }
            CeilingDrive::advance(a,std::max(0.f,limit));
        }
        for(auto& emitter:pillars){
            if(!emitter.mode)emitter.initialize([&](int x,int y){return map.tile(x,y);});
            emitter.advance(ticks);
        }
        constexpr float dt=1.f/60;
        for(auto& a:list)if(a.kind==Kind::Rock){
            if(!a.rockUnlimited&&a.rockRemaining<=0)continue;
            a.rockTimer-=dt;
            if(a.rockTimer<=0.f){
                a.rockTimer+=a.rockPeriod;
                if(!a.rockUnlimited){--a.rockRemaining;}
                RockShot s;
                s.x=a.x;s.y=a.y;s.dir=a.rockDir;s.vx=0;s.age=0;s.active=true;
                rocks.push_back(s);
            }
        }
        for(size_t i=0;i<rocks.size();++i){
            auto& s=rocks[i];
            if(!s.active)continue;
            ++s.age;
            // 82509048 state 2: 0.2s spawn intro (+ state1 ~0.15s) then
            // horizontal acceleration toward the original 400 px/s cap.
            if(s.age>=20){
                float speed=std::min(400.f,std::fabs(s.vx)+100.f*dt);
                s.vx=float(s.dir)*speed;
                s.x=std::fma(s.vx,dt,s.x);
            }
            const bool out=map.valid()&&(s.x<-64.f||s.y<-64.f||s.x>float(map.width())+64.f||s.y>float(map.height())+64.f);
            if(out||s.age>=25*60)s.active=false;
        }
        if(rocks.size()>256){
            rocks.erase(std::remove_if(rocks.begin(),rocks.end(),[](const RockShot& s){return !s.active;}),rocks.end());
        }
        for(auto& a:list)if(a.kind==Kind::Projector){
            if(map.valid()){
                int yy=int(a.y)-1;
                const int limit=std::max(0,int(a.y)-1280);
                while(yy>=limit&&!map.wall(int(a.x),yy))--yy;
                float len=float(int(a.y)-(yy+1));
                a.beamLength=std::clamp(len,1.f,1280.f);
            }else a.beamLength=144.f;
        }
    }
    for(auto& a:list){
        if(a.kind==Kind::Crate&&advance){
            Body box{a.x,a.y,0,a.vy};
            map.move(box,0,a.vy,16,32);
            a.y=box.y;a.vy=box.grounded?0:std::min(6.f,box.vy+.235f);
        }
        if(std::abs(a.x-b.x)>512||std::abs(a.y-b.y)>384)continue;
        auto land=[&](float y,float left,float right){
            if(drop||b.vy<0||oldY>y||b.y<y||b.x<left||b.x>=right)return false;
            b.y=y;b.vy=0;b.grounded=true;return true;
        };
        if(a.kind==Kind::Cells){
            float left=a.x-a.extent/2;
            land(a.y-a.extent/2,left,left+a.extent*a.targetX);
        }else if(a.kind==Kind::Horizontal){
            if(a.parent<0&&a.start<0&&std::abs(b.y-a.y)<96&&b.x>=a.x-32&&b.x<=a.x+a.extent+32){
                a.start=ticks;a.drive.send(true,ticks);
            }
            if(a.start>=0)a.advance(ticks);
            float left=a.x+rise(a,ticks),last=a.x+a.extent;
            if(b.x>=left&&b.x<last){
                if(b.vy<0&&oldY-36>=a.y+32&&b.y-36<a.y+32){b.y=a.y+68;b.vy=0;b.ceiling=true;}
                else land(a.y,left,last);
            }
        }else if(a.kind==Kind::Turn||a.kind==Kind::Crumble){
            if(!supportsTop(a,ticks))continue;
            bool landed=land(a.y,a.x-a.extent,a.x+a.extent);
            if(a.kind==Kind::Crumble){
                if(a.start<0&&landed&&b.grounded&&std::abs(b.y-a.y)<.01f&&
                   std::abs(a.x-b.x)<=a.extent){
                    if(a.crumbleContactTick!=ticks){a.crumbleContactTick=ticks;a.crumbleContacts=1;}
                    else ++a.crumbleContacts;
                }
            }else if(landed&&(a.start<0||ticks-a.start>=a.targetX+TurnDrive::animation)){
                a.start=ticks;
            }
        }else if(a.kind==Kind::Crate){
            if(land(a.y-32,a.x-16,a.x+16))continue;
            if(b.y<=a.y-32||b.y-36>=a.y||std::abs(b.x-a.x)>=22)continue;
            float side=oldX<a.x?-1.f:1.f;
            Body box{a.x,a.y};
            map.move(box,b.x-(a.x+side*22),0,16,32);
            a.x=box.x;b.x=a.x+side*22;b.wall=box.wall;
        }else if(a.kind==Kind::Maiden&&std::abs(a.x-b.x)<=21&&std::abs(a.y-b.y)<36){
            if(a.start<0||ticks-a.start>150)a.start=ticks;
        }else if(a.kind==Kind::Lamp)land(a.y,a.x-60,a.x+60);
    }
    gates(b,oldX,ticks);
}
