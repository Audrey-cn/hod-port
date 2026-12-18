// Included in native.cpp. JNI and scene access stay on the GLSurfaceView thread.
lan24::Room lobby;
using Phase=lan24::State;
Phase announced=Phase::Idle;
bool online=false,usingRoomTextures=false;
int seatsShown=-1,roomZoom=0,roomBest=0;
lan24::Pace pace;
void announce(JNIEnv* j,jobject self,Phase state,const std::string& text={}){
    int seats=lobby.connected();
    if(announced==state&&(state!=Phase::Listening||seats==seatsShown))return;
    seatsShown=seats;
    announced=state;
    if(state==Phase::Playing){pace={};clock19.resume();}
    auto cls=j->GetObjectClass(self);
    auto id=j->GetMethodID(cls,"roomStatus","(ILjava/lang/String;II)V");
    auto message=j->NewStringUTF(text.c_str());
    j->CallVoidMethod(self,id,jint(state),message,jint(seats),jint(lobby.capacity()));
    j->DeleteLocalRef(message);j->DeleteLocalRef(cls);
    LOG("room state=%d members=%d/%d",int(state),seats,lobby.capacity());
}
void roomSlot(JNIEnv* j,jobject self,bool active,int stage,const roster22::Loadout& g){
    auto cls=j->GetObjectClass(self);
    auto set=j->GetMethodID(cls,"networkSlot","(Z)V");
    auto slot=j->GetMethodID(cls,"chooseSlot","(IIIIIZ)V");
    roster22::Loadout def;def.reset(0);
    auto identity=g;identity.cooldown=0;
    j->CallVoidMethod(self,set,jboolean(active));
    j->CallVoidMethod(self,slot,stage,g.hero,g.weaponId(),g.armorId(),g.skillId(),
                      jboolean(!stage&&def.digest()==identity.digest()));
    j->DeleteLocalRef(cls);
}
void trackFor(JNIEnv* j,jobject self,const Play& p){
    int cue=p.stageIndex+(p.fighting()&&!p.defeated()?11:0);
    if(cue==playingCue)return;
    auto cls=j->GetObjectClass(self);
    j->CallVoidMethod(self,j->GetMethodID(cls,"selectTrack","(I)V"),cue);
    j->DeleteLocalRef(cls);playingCue=cue;
}
int saveRoom(JNIEnv* j,jobject self,const Play& p){
    // Called once after the transport has exchanged matching
    // terminal digests. Local storage is never an input to network physics.
    auto cls=j->GetObjectClass(self);
    auto readPouch=j->GetMethodID(cls,"readPouch","(ZZ)Ljava/lang/String;");
    auto record=j->GetMethodID(cls,"recordClear","(IIIIZZLjava/lang/String;)I");
    auto data=(jstring)j->CallObjectMethod(self,readPouch,jboolean(validating),jboolean(p.hard));
    if(!data||j->ExceptionCheck())return -1;
    auto raw=j->GetStringUTFChars(data,nullptr);
    if(!raw)return -1;
    p21::Pouch stored;
    bool valid=stored.decode(raw);
    j->ReleaseStringUTFChars(data,raw);j->DeleteLocalRef(data);
    if(!valid){j->DeleteLocalRef(cls);return -1;}
    auto encoded=lan24::merged(stored,p.pouch).encode();
    auto saved=j->NewStringUTF(encoded.c_str());
    if(!saved)return -1;
    int best=j->CallIntMethod(self,record,p.ticks,p.score,p.props.opened,jint(p.bag.mask()),
                              jboolean(validating),jboolean(p.hard),saved);
    j->DeleteLocalRef(saved);
    auto persisted=(jstring)j->CallObjectMethod(self,readPouch,jboolean(validating),jboolean(p.hard));
    if(!persisted)return -1;
    auto text=j->GetStringUTFChars(persisted,nullptr);
    if(!text||encoded!=text)best=-1;
    if(text)j->ReleaseStringUTFChars(persisted,text);
    j->DeleteLocalRef(persisted);j->DeleteLocalRef(cls);
    LOG("room commit slot=%d stage=%d tick=%d reward=%d saved=%d",lobby.slot(),p.stageIndex+1,p.ticks,p.completion.awards[0],best);
    return best>0?best:-1;
}
void renderSetup(JNIEnv* j,jobject self){
    screen.reset();
    if(online&&usingRoomTextures&&lobby.game()){
        lan24::LocalView view(*lobby.game(),lobby.slot(),roomZoom,false,roomBest);
        screen=std::make_unique<Renderer>(j,self,assets,view.scene(),&view);
    }else if(game)screen=std::make_unique<Renderer>(j,self,assets,*game);
}
void leave(JNIEnv* j,jobject self){
    if(!online)return;
    lobby.stop();online=false;
    if(usingRoomTextures&&game){
        usingRoomTextures=false;
        roomSlot(j,self,false,game->stageIndex,game->gear);
        trackFor(j,self,*game);renderSetup(j,self);
    }
    announce(j,self,Phase::Idle);
    queue19.clear();clock19.resume();lastFrame=start=0;motion.tick=-2;
}
int paintRoom(JNIEnv* j,jobject self,int w,int h,int64_t now,int buttons,uint64_t stick,int hz,bool option){
    auto state=lobby.state();
    if(state==Phase::Closed||state==Phase::Failed||state==Phase::Idle){
        announce(j,self,state,lobby.reason());leave(j,self);return -1;
    }
    announce(j,self,state);
    if(state==Phase::Loading){
        std::string key=world22::worlds[lobby.stage()].key;
        if(lobby.load(read(assets,key+(lobby.hard()?"_set_hard.dat":"_set.dat")),read(assets,key+"_hit.hit2"),true)){
            usingRoomTextures=true;
            auto& team=*lobby.game();
            roomSlot(j,self,true,lobby.stage(),team.player(lobby.slot()).gear);
            renderSetup(j,self);
            trackFor(j,self,team.world);
            clock19.resume();motion.tick=-2;queue19.clear();
            // Never advance the lobby clock while a peer is uploading its
            // room textures. A held direction survives loading, edges do not.
            queue19.push(now,buttons&8147u,0);
            lobby.presentable();
        }
        // Re-read on the next display callback. 'now' predates upload.
        state=Phase::Ready;
    }
    bool done=state==Phase::Cleared||state==Phase::Defeated;
    bool exiting=false;unsigned sounds=0;
    if(state==Phase::Playing){
        auto& team=*lobby.game();
        int slot=lobby.slot();
        clock19.update(now,queue19,[&](Input in){
            if(exiting||(in.pressed&Pause)){exiting=true;return;}
            if(in.pressed&Zoom)roomZoom=(roomZoom+1)%3;

            pace.push(unpack(in.down&8147u,in.pressed&8147u));
        },6000000000LL);
        // A spare presentation callback at 90 Hz can retire a delayed
        // sample without accruing a fresh tick. Never predict a remote input.
        for(int burst=0;!exiting&&burst<3&&!pace.samples.empty();burst++){
            if(hz>60){
                motion.before(team.world);
                auto& f=team.player(slot).foot;motion.hero={f.x,f.y};motion.zoom=roomZoom;
            }
            if(!pace.advance(lobby))break;
            for(int i=0;i<int(team.size());++i)sounds|=team.player(i).events;
            int tick=team.world.ticks;
            if(tick%60==0)
                LOG("room stage=%d slot=%d tick=%d hash=%016llx hp=%d,%d x=%.1f,%.1f casts=%d,%d",
                    team.world.stageIndex+1,slot,tick,(unsigned long long)team.digest(),team.player(0).hp,team.player(1).hp,
                    team.player(0).foot.x,team.player(1).foot.x,team.player(0).spells.serial,team.player(1).spells.serial);
        }
    }else{
        auto in=queue19.through(now);
        exiting=(in.pressed&Pause)||(done&&(in.pressed&(Reset|Jump)));
        clock19.resume();
    }
    if(state==Phase::Cleared&&!roomBest){
        const auto& team=*lobby.game();
        auto m=lobby.timing();
        LOG("room timing ticks=%u turns=%u gaps=%u empty_us=%llu max_gap_us=%u sim_us=%llu max_sim_us=%u net_us=%llu max_turn_us=%u peak_debt=%d",
            m.updates,m.turns,m.starved,(unsigned long long)m.emptyUs,m.longestGap,(unsigned long long)m.physicsUs,
            m.slowestUpdate,(unsigned long long)m.networkUs,m.slowestTurn,pace.peak);
        LOG("room terminal tick=%d hash=%016llx members=%zu claimed=%u",team.world.ticks,(unsigned long long)team.digest(),team.size(),unsigned(team.world.completion.claimed));
    }
    if(!usingRoomTextures){
        if(exiting){leave(j,self);return -1;}
        screen->paint(*game,w,h,0,0,motion,1,hz,option);
        return 0;
    }
    {
        lan24::LocalView view(*lobby.game(),lobby.slot(),roomZoom,state==Phase::Cleared,roomBest);
        auto& p=view.scene();
        if(p.cleared&&!roomBest){roomBest=saveRoom(j,self,p);lobby.game()->world.best=roomBest;}
        if(p.cleared&&p.completion.awards[0]>0)screen->syncGear(j,self,p.gear,p.completion.awards[0]);
        trackFor(j,self,p);
        screen->paint(p,w,h,buttons,stick,motion,motion.fraction(p,clock19.scaled,hz),hz,option,&view);
    }
    if(exiting){leave(j,self);return -1;}
    return int(sounds)|(done?65536:0)|(queue19.queued()?131072:0);
}
