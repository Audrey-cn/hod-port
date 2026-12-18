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
    }
    for(const auto& p:pillars){
        include(p.mode|(p.lit<<8)|(p.requested<<9)|(p.next<<10));
        include(uint32_t(p.signal));include(p.through);include(p.length);
        include(std::bit_cast<uint32_t>(p.elapsed));
        include(std::bit_cast<uint32_t>(p.head));include(std::bit_cast<uint32_t>(p.tail));
        for(auto& s:p.plume)include(std::bit_cast<uint32_t>(s.travel)|uint32_t(s.live)<<31);
    }
    return v;
}
bool toggleable(int index)const {
    for(const auto& a:list)if(a.parent==index&&(a.kind==Kind::Painting||a.kind==Kind::Horizontal||
        (a.kind==Kind::Gate&&a.subtype)))return true;
    return false;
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
void trigger(int index,int tick){
    auto& a=list.at(size_t(index));
    if(a.kind==Kind::Chest&&a.start>=0)return;
    bool on=true;
    int delivery=tick;
    if(a.kind==Kind::Lever||a.kind==Kind::Plate){
        bool plate=a.kind==Kind::Plate;
        if(a.thrown>=0&&(plate||tick-a.thrown<SwitchDrive::delay(false)+SwitchDrive::delay(true)))return;
        if(a.start>=0){if(!toggleable(index))return;on=false;}
        a.thrown=tick;
        delivery+=SwitchDrive::delay(plate);
    }
    a.start=on?tick:-1;
    if(a.kind==Kind::Chest)++opened;
    if(a.kind==Kind::Plate||a.kind==Kind::Lever||a.kind==Kind::EnemyLock){
        for(auto& child:list)if(child.parent==index){
            if(child.kind==Kind::Gate||child.kind==Kind::Horizontal){
                child.advance(tick-1);child.drive.send(on,delivery);
            }
            if(child.kind==Kind::Fire)pillars[size_t(child.targetX)].send(on,delivery);
            child.start=tick;
        }
    }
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
    if(a.kind==Kind::SwingBlade){
        const float t=.01745329252f*a.amplitude*std::sin((tick/60.f+a.phase)*a.speed);
        return {a.x-a.extent*std::sin(t),a.y+a.extent*std::cos(t)};
    }
    if(a.kind==Kind::FallingCeiling){
        float y=a.start<0?0.f:std::clamp((tick-a.start)*3.f,0.f,144.f);
        return {a.x,a.y+y};
    }
    float cycles=tick*std::clamp(a.speed,.05f,4.f)/60.f;
    float phase=cycles-std::floor(cycles);
    return {a.x,a.y+std::clamp(1.f-std::abs(phase-.55f)*4,0.f,1.f)*96};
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
        if(a.kind==Kind::Plate&&a.start<0&&b.grounded&&std::abs(b.x-a.x)<=16&&(std::abs(b.y-a.y)<=5 || a.y-b.y==16))
            trigger(int(i),tick);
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
    if(a.start<0)return true;
    int age=tick-a.start;
    return a.kind==Kind::Turn ? TurnDrive::frame(age,a.targetX)<0 : (age<24||age>=180);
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
    if(advance)for(auto& emitter:pillars){
        if(!emitter.mode)emitter.initialize([&](int x,int y){return map.tile(x,y);});
        emitter.advance(ticks);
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
            if(land(a.y,a.x-a.extent,a.x+a.extent)&&
                (a.start<0||ticks-a.start>=(a.kind==Kind::Turn?a.targetX+TurnDrive::animation:180)))a.start=ticks;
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
