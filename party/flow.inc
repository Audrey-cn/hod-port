// Included in Coop. Seat indices always refer to the wire order, never the camera.
    struct Link {
        bool spirit=false;
        int transition=0,request=-1,wait=0,partner=-1,active=0,action=-1,throwing=0;
        float graveX=0,graveY=0,from=0,to=0;
        int approach=0;
    };
    std::array<Link,6> links{};
    static constexpr int readyTicks=12;
    std::array<std::array<unsigned char,6>,6> proximity{};
    // P27 R4: previous-tick HP for hurt/interruption detection of active
    // pair actions. Derived from authoritative actor state, not input.
    std::array<int,6> seenHp{};
    bool seenHpSet=false;
    const Avatar& readSeat(int i)const{
        return i?members.at(size_t(i)-1).hero:static_cast<const Avatar&>(world);
    }
    bool available(int i)const{
        auto& a=readSeat(i);
        return a.hp>0&&a.foot.grounded&&!a.stagger&&!a.slide&&!a.dash&&!a.crouch&&
               a.attack<0&&!links[i].active;
    }
    bool inReach(int i,int k)const{
        if(i==k||!available(i)||!available(k))return false;
        auto& a=readSeat(i).foot;auto& b=readSeat(k).foot;
        // sub_8244F608: 24 horizontal, 8 vertical, 0.2 s dwell.
        return std::abs(a.x-b.x)<=24&&std::abs(a.y-b.y)<=8;
    }
    int candidate(int i)const{
        if(!available(i))return -1;
        if(links[i].wait)return links[i].request;
        for(int k=0;k<int(size());++k)if(links[k].request==i&&links[k].wait)return k;
        int best=-1;float distance=1000;
        for(int k=0;k<int(size());++k){
            if(proximity[i][k]<readyTicks||!inReach(i,k)||links[k].wait)continue;
            bool busy=false;
            for(auto& l:links)if(l.request==k)busy=true;
            if(busy||readSeat(k).mp<dual25::cost(dual25::select(readSeat(i).gear.hero,readSeat(k).gear.hero)))continue;
            float dx=std::abs(readSeat(i).foot.x-readSeat(k).foot.x);
            if(dx<distance){best=k;distance=dx;}
        }
        return best;
    }
private:
    // P27 R4: original external cancel is the generic active-skill cancel
    // path (sub_82487E28 lookup by handle -> virtual +92 sub_8249C260 ->
    // byte365). The port cannot cancel only the leader link: either seat in
    // the pair may own the shared controller in the wire order.
    // P27 R5: every active class-11 wave receives the original generic
    // cancel signal (actor active-shot E28 -> virtual+92 -> byte365). The
    // controller itself decides whether byte365 ends it (0/1/2/7) or is
    // ignored until its own timer (3/4/5/6/8).
    void releaseWave(int i){
        if(i<0||i>=int(size()))return;
        for(auto& shot:player(i).spells.active)
            if(shot.family==9&&!shot.cancelPending)shot.cancel();
    }
    void resetLink(int i){
        auto& l=links[i];
        l.request=-1;l.wait=0;l.partner=-1;l.active=0;l.action=-1;l.approach=0;l.from=l.to=0;
    }
    void cancel(int i,bool waves=true){
        if(i<0||i>=int(size()))return;
        const int partner=links[i].partner;
        if(waves){
            releaseWave(i);
            if(partner>=0&&partner<int(size()))releaseWave(partner);
        }
        resetLink(i);
    }
    void breakPair(int i,bool waves=true){
        const int partner=links[i].partner;
        cancel(i,waves);
        if(partner>=0&&partner<int(size()))cancel(partner,waves);
    }
    bool disturbed(int i)const{
        const auto& a=readSeat(i);
        return a.hp<=0||a.stagger>0||a.slide||a.dash||a.land||a.crouch||
               a.attack>=0||a.hp<seenHp[i];
    }
    void fall(int i){
        auto& a=player(i);auto& l=links[i];
        if(a.hp||l.spirit)return;
        for(int k=0;k<int(size());++k)
            if(k==i||links[k].partner==i||links[k].request==i)cancel(k,true);
        l=Link{};l.spirit=true;l.transition=120;l.graveX=a.foot.x;l.graveY=a.foot.y;
        a.attack=-1;a.stagger=a.slide=a.dash=a.land=a.age=a.anim=0;a.crouch=false;a.anim=7;
        a.foot.vx=a.foot.vy=0;a.spells.active.clear();a.immune=0;a.skeletonHp=0;
        if(i){auto& m=members[i-1];m.hook=m.nearby=-1;m.launch=m.cooldown=0;}
        else{world.props.hook=world.props.nearby=-1;world.props.launch=world.props.cooldown=0;}
    }
    // The grave stays where the actor fell. A walking skeleton can return to a
    // carrier. Recovery and grace period are native parameters.
    bool revive(int i){
        auto& a=player(i);
        if(!a.water||!a.hp||a.stagger||links[i].active||links[i].wait)return false;
        int best=-1;
        for(int k=0;k<int(size());++k){
            const auto& b=player(k);
            if(!links[k].spirit||links[k].transition||b.hp)continue;
            float dx=std::abs(a.foot.x-b.foot.x),dy=std::abs(a.foot.y-b.foot.y);
            if(dx<=24&&dy<=8)best=k; // sub_8244E798 scans to last matching seat
        }
        if(best<0)return false;
        auto& b=player(best);
        a.water=0;links[best]=Link{};b.hp=303;b.skeletonHp=0;b.immune=120;b.age=b.anim=b.stagger=0;
        b.spells.active.clear();b.events|=Revive;a.events|=Revive;
        world.effect(35,b.foot.x,b.foot.y-20);return true;
    }
    bool pairUp(int i,int k){
        auto& a=player(i);auto& b=player(k);
        int id=dual25::select(a.gear.hero,b.gear.hero),price=dual25::cost(id);
        if(!inReach(i,k)||a.mp<price||b.mp<price)return false;
        // P27 R4: release any previous wave owned by either seat before the
        // new cast, so a repeated id2 cast fades the old wave rather than
        // canceling the newly spawned one during link setup.
        releaseWave(i);releaseWave(k);
        int dir=a.foot.x==b.foot.x?a.dir:a.foot.x<b.foot.x?1:-1;
        if(!dual25::cast(a.spells,id,a.foot.x,a.foot.y-20,dir,a.gear.hero))return false;
        a.dir=dir;b.dir=a.foot.x==b.foot.x?dir:-dir;
        a.mp-=price;b.mp-=price;
        for(int n:{i,k}){
            resetLink(n);auto& l=links[n];l.action=id;l.active=dual25::duration(id);
            l.partner=n==i?k:i;player(n).events|=UnionCue;
        }
        auto& response=links[k];
        response.from=b.foot.x;response.to=a.foot.x+dir*24;response.approach=dual25::alignTicks;
        return true;
    }
    float converge(int i){
        // TU2 SOMA response pose. Retain the normal floor and gate collision.
        auto& l=links[i];
        if(!l.approach)return 0;
        return dual25::alignX(l.from,l.to,dual25::alignTicks+1-l.approach--)-world.foot.x;
    }
    void prepare(std::array<Input,6>& in){
        int count=int(size());
        if(!seenHpSet){
            for(int i=0;i<count;++i)seenHp[i]=player(i).hp;
            seenHpSet=true;
        }
        for(int i=0;i<count;++i){player(i).events=0;fall(i);}
        // P27 R4/R5: interruption (damage/stagger/action change) or a partner
        // who fell/disconnected releases both links and every active pair
        // wave through the original cancel signal.
        for(int i=0;i<count;++i)if(links[i].active||links[i].wait){
            const int p=links[i].partner;
            bool interrupt=disturbed(i);
            if(p>=0&&p<count)
                interrupt=interrupt||disturbed(p)||links[p].spirit;
            if(interrupt){
                if(links[i].wait&&!links[i].active)cancel(i,true);
                else breakPair(i,true);
            }
        }
        for(int i=0;i<count;++i){
            auto& l=links[i];
            if(l.active){
                const bool release=l.action==2;
                if(!--l.active)breakPair(i,release);
            }
            // SOMA 830A9CD8 leaves state 34 on a new button edge.
            if(l.wait&&(!inReach(i,l.request)||in[i].pressed)){
                cancel(i,true);in[i].pressed&=~unsigned(Union);
            }
            if((in[i].pressed&Interact)&&revive(i))in[i]={};
        }
        for(int i=0;i<count;++i)for(int k=i+1;k<count;++k)
            proximity[i][k]=proximity[k][i]=inReach(i,k)?std::min(readyTicks,1+proximity[i][k]):0;
        std::array<bool,6> pressed{};
        for(int i=0;i<count;++i)pressed[i]=(in[i].pressed&Union)&&available(i);
        // An existing request wins over new requests even if its owner has a
        // higher seat index. Every edge can pay for at most one fusion.
        for(int i=0;i<count;++i){
            auto& l=links[i];int k=l.request;
            if(!l.wait||!pressed[k])continue;
            pressed[i]=pressed[k]=false;
            if(!pairUp(i,k))cancel(i);
        }
        for(int i=0;i<count;++i)if(pressed[i]&&!links[i].wait&&(in[i].down&512)){
            int k=candidate(i);
            if(k<0||!available(i)||links[k].active||links[k].wait)continue;
            int id=dual25::select(player(i).gear.hero,player(k).gear.hero);
            if(player(i).mp<dual25::cost(id))continue;
            if(pressed[k]){pressed[k]=false;pairUp(i,k);}
            else{links[i].request=k;links[i].wait=1;links[i].action=id;player(i).events|=UnionCue;}
        }
        for(int i=0;i<count;++i)if(links[i].wait||links[i].active)in[i]={};
        for(int i=0;i<count;++i)seenHp[i]=player(i).hp;
    }
    void skeleton(int i,Input in){
        // Uses the same terrain, platforms and hostile hit processing. Never
        // execute a second world tick, inventory interaction, or character skill.
        if(i)members[i-1].exchange(world);
        world.seat=i;auto& l=links[i];auto& b=world.foot;
        float x=b.x,y=b.y;
        if(world.immune)--world.immune;
        if(world.stagger){--world.stagger;in={};}
        if(world.drop)--world.drop;
        if(in.x)world.dir=in.x<0?-1:1;
        if((in.pressed&Jump)&&b.grounded){
            if(in.y>0){world.drop=10;b.vy=1;}else{b.vy=-5.5f;world.events|=Leap;}
            b.grounded=false;
        }
        if(!world.stagger)b.vx=1.65f*std::clamp(in.x,-1,1);
        world.floors.move(world.map,b,b.vx,b.vy,6,36,world.drop!=0);
        world.props.resolve(world.map,b,x,y,world.ticks,world.drop!=0,false);
        world.props.land(b,y,[&](float py){return world.boss.floorIntact(py);});
        if(!b.grounded)b.vy=std::min(6.5f,b.vy+.235f);
        if(l.throwing)--l.throwing;
        if(!l.throwing&&(in.pressed&Strike)){l.throwing=46;world.events|=Slash;}
        auto& shots=world.spells;
        for(auto& s:shots.active){s.x+=s.vx;s.y+=s.vy;s.vy+=.14f;++s.age;}
        std::erase_if(shots.active,[&](auto& s){return s.age>=s.ttl||world.map.wall(int(s.x),int(s.y));});
        if(l.throwing==30&&shots.room()&&shots.serial<108000){
            world22::Spell s;
            s.serial=++shots.serial;s.family=10;s.dir=world.dir;s.damage=5;s.ttl=58;
            s.x=b.x+10*world.dir;s.y=b.y-32;s.vx=3.5f*world.dir;s.vy=-2.1f;s.rx=s.ry=5;
            shots.active.push_back(s);
        }
        if(!world.immune||!shots.active.empty())world.updateMobs(false);
        if(!world.immune)for(auto& o:world.props.list){
            if(world.props.strikes(o,world.ticks,b.x,b.y)){world.hurt(o.x);break;}
        }
        world.anim=l.throwing?1:b.grounded?0:6;world.age=l.throwing?46-l.throwing:world.age+1;
        bool expired=world.skeletonHp==0;
        if(i)members[i-1].exchange(world);
        if(expired){l.spirit=false;fall(i);}
    }
    void finish(const std::array<Input,6>& in){
        bool alive=false;
        for(int i=0;i<int(size());++i){
            if(player(i).hp)alive=true;
            else if(!links[i].spirit)fall(i);
            else if(links[i].transition){
                auto& a=player(i);++a.age;
                // TU2 8244EAB0, 8244ECE0: revive in skeleton state after two seconds.
                if(!--links[i].transition){
                    a.skeletonHp=100;a.immune=300;a.anim=a.age=0;
                }
            }
            else if(!world.cleared)skeleton(i,in[i]);
        }
        if(!alive||world.cleared||world.ticks>=108000)
            for(int i=0;i<int(size());++i)player(i).water=0;
    }
    void partyDigest(sync20::Digest& d)const{
        for(int i=0;i<int(size());++i){
            auto& l=links[i];
            for(int n:{readSeat(i).water,int(l.spirit),l.transition,l.request,l.wait,l.partner,l.active,l.action,l.throwing})d.add(n);
            if(readSeat(i).skeletonHp)d.add(0x75000000u|unsigned(readSeat(i).skeletonHp));
            d.real(l.graveX);d.real(l.graveY);d.add(l.approach);d.real(l.from);d.real(l.to);
            for(int k=i+1;k<int(size());++k)d.add(proximity[i][k]);
        }
    }
    // P27 R5 production path: called by Coop::advance after each seat's
    // original Avatar/Play update so hurt, stagger, action change or death
    // cancels the shared wave on the same tick in which it happened.
    void productionInterrupt(int i){
        for(int k=0;k<int(size());++k){
            if(!(links[k].active||links[k].wait))continue;
            const int p=links[k].partner;
            if(k!=i&&p!=i)continue;
            bool hit=disturbed(k);
            if(p>=0&&p<int(size()))hit=hit||disturbed(p);
            if(!hit)continue;
            if(links[k].wait&&!links[k].active)cancel(k,true);
            else breakPair(k,true);
        }
    }
public:
    // P27 R4 integration hook: a peer leaving/disconnecting cancels every
    // shared effect involving that seat and drops its links. The transport
    // layer (app/lan, out of this worktree) owns the actual seat lifecycle.
    void disconnect(int i){
        if(i<0||i>=int(size()))return;
        for(int k=0;k<int(size());++k)
            if(k==i||links[k].partner==i||links[k].request==i)cancel(k,true);
        auto& l=links[i];
        l=Link{};
        l.spirit=true;l.transition=120;
        l.graveX=player(i).foot.x;l.graveY=player(i).foot.y;
    }
