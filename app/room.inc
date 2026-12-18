// Included in native.cpp. JNI and scene access stay on the GLSurfaceView thread.
lan24::Room lobby;
using Phase=lan24::State;
Phase announced=Phase::Idle;
bool online=false,usingRoomTextures=false;
int seatsShown=-1,roomZoom=0,roomBest=0;
lan24::Pace pace;
int64_t paintLast19=0;
uint64_t paintGapSum19=0;
uint32_t paintFrames19=0,paintMaxGap19=0;
std::deque<Input> pendingRoom;
unsigned pendingDownRoom=0;
int64_t roomOverloadStart=0;
uint64_t roomOverloadNs=0;
uint32_t roomOverloadEvents=0,roomOverloadFrames=0,roomPendingMax=0;
uint32_t roomAdaptiveFrames=0;
bool roomOverloadActive=false;
bool recovering19=false;
std::string roomSaveKey19,roomSavePayload19;
std::string settlementKey19(const lan24::SettlementRecord& r){
    std::string key=std::to_string(r.session)+"/"+std::to_string(r.digest)+"/"+
                    std::to_string(r.ticks)+"/"+std::to_string(r.stage)+"/"+
                    std::to_string(r.hard?1:0)+"/"+std::to_string(r.members)+"/"+
                    std::to_string(r.claimed);
    for(int i=0;i<r.members&&i<6;++i)key+="/"+std::to_string(r.awards[i]);
    return key;
}
void resetRoomInput(){
    pendingRoom.clear();pendingDownRoom=0;roomOverloadStart=0;roomOverloadNs=0;
    roomOverloadEvents=roomOverloadFrames=roomPendingMax=0;roomOverloadActive=false;
    roomAdaptiveFrames=0;
    roomSaveKey19.clear();roomSavePayload19.clear();
}
void announce(JNIEnv* j,jobject self,Phase state,const std::string& text={}){
    int seats=lobby.connected();
    if(announced==state&&(state!=Phase::Listening||seats==seatsShown))return;
    seatsShown=seats;
    announced=state;
    if(state==Phase::Playing){
        pace={};clock19.resume();resetRoomInput();
        paintLast19=0;paintGapSum19=0;paintFrames19=0;paintMaxGap19=0;
    }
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
    // Cache the exact merged payload per completion so a retried persistence
    // call cannot merge the same earned pouch twice; a new room clears it.
    auto cls=j->GetObjectClass(self);
    auto readPouch=j->GetMethodID(cls,"readPouch","(ZZ)Ljava/lang/String;");
    auto record=j->GetMethodID(cls,"recordClearKey","(IIIIZZLjava/lang/String;Ljava/lang/String;)I");
    lan24::SettlementRecord pending;
    bool hasPending=lobby.settlement(pending);
    // Cache identity includes the full completion key (session/digest/ticks/
    // stage/hard/members/claimed/awards), never only tick/award, so two
    // consecutive games can never reuse each other's merged payload/clear key.
    std::string settleKey=hasPending?settlementKey19(pending):"";
    std::string key=settleKey+"/"+std::to_string(lobby.slot())+"/"+std::to_string(int(validating));
    std::string encoded;
    bool retried=!settleKey.empty()&&key==roomSaveKey19&&!roomSavePayload19.empty();
    if(!retried&&(!hasPending||pending.state!=lan24::SettlementRecord::Committed)){
        LOG("room commit duplicate_or_uncommitted slot=%d stage=%d tick=%d",lobby.slot(),p.stageIndex+1,p.ticks);
        j->DeleteLocalRef(cls);return -1;
    }
    if(retried) encoded=roomSavePayload19;
    else{
        auto data=(jstring)j->CallObjectMethod(self,readPouch,jboolean(validating),jboolean(p.hard));
        if(!data||j->ExceptionCheck()){j->DeleteLocalRef(cls);return -1;}
        auto raw=j->GetStringUTFChars(data,nullptr);
        if(!raw){j->DeleteLocalRef(cls);return -1;}
        p21::Pouch stored;
        bool valid=stored.decode(raw);
        j->ReleaseStringUTFChars(data,raw);j->DeleteLocalRef(data);
        if(!valid){j->DeleteLocalRef(cls);return -1;}
        encoded=lan24::merged(stored,p.pouch).encode();
        roomSaveKey19=key;roomSavePayload19=encoded;
    }
    auto saved=j->NewStringUTF(encoded.c_str());
    auto jkey=j->NewStringUTF(settleKey.c_str());
    if(!saved||!jkey)return -1;
    int best=j->CallIntMethod(self,record,p.ticks,p.score,p.props.opened,jint(p.bag.mask()),
                              jboolean(validating),jboolean(p.hard),jkey,saved);
    j->DeleteLocalRef(jkey);j->DeleteLocalRef(saved);
    auto persisted=(jstring)j->CallObjectMethod(self,readPouch,jboolean(validating),jboolean(p.hard));
    if(!persisted)return -1;
    auto text=j->GetStringUTFChars(persisted,nullptr);
    if(!text||encoded!=text)best=-1;
    if(text)j->ReleaseStringUTFChars(persisted,text);
    j->DeleteLocalRef(persisted);j->DeleteLocalRef(cls);
    if(best>0&&!lobby.applySettlementReward()){
        LOG("room reward saved, journal acknowledgement failed");
        return -1;
    }
    lan24::SettlementRecord sr;
    const char* ledgerState=lobby.settlement(sr)?lan24::settlementStateName(uint8_t(sr.state)):"none";
    LOG("room commit slot=%d stage=%d tick=%d reward=%d saved=%d retried=%d settle=%s",
        lobby.slot(),p.stageIndex+1,p.ticks,p.completion.awards[0],best,int(retried),ledgerState);
    return best>0?best:-1;
}
int saveRecovered(JNIEnv* j,jobject self){
    auto cls=j->GetObjectClass(self);
    auto readPouch=j->GetMethodID(cls,"readPouch","(ZZ)Ljava/lang/String;");
    auto recorded=j->GetMethodID(cls,"recordRecovered","(IIIIIZZLjava/lang/String;Ljava/lang/String;)I");
    lan24::SettlementRecord rec;
    if(!recorded||!lobby.settlement(rec)||rec.state!=lan24::SettlementRecord::Committed){
        LOG("room recover uncommitted slot=%d",lobby.slot());
        j->DeleteLocalRef(cls);return -1;
    }
    p21::Pouch stored,earned;
    auto data=(jstring)j->CallObjectMethod(self,readPouch,jboolean(validating),jboolean(rec.hard));
    bool ok=data&&!j->ExceptionCheck();
    std::string raw;
    if(ok){auto text=j->GetStringUTFChars(data,nullptr);ok=text!=nullptr;if(ok)raw=text;if(text)j->ReleaseStringUTFChars(data,text);}
    if(data)j->DeleteLocalRef(data);
    if(!ok||!stored.decode(raw)||!earned.decode(rec.earned)){
        LOG("room recover inventory decode failed slot=%d",lobby.slot());
        j->DeleteLocalRef(cls);return -1;
    }
    auto encoded=lan24::merged(stored,earned).encode();
    auto key=settlementKey19(rec);
    auto saved=j->NewStringUTF(encoded.c_str());
    auto jkey=j->NewStringUTF(key.c_str());
    if(!saved||!jkey){if(saved)j->DeleteLocalRef(saved);if(jkey)j->DeleteLocalRef(jkey);j->DeleteLocalRef(cls);return -1;}
    int best=j->CallIntMethod(self,recorded,rec.stage,rec.ticks,rec.score,rec.opened,jint(rec.lootMask),
                              jboolean(validating),jboolean(rec.hard),jkey,saved);
    j->DeleteLocalRef(jkey);j->DeleteLocalRef(saved);
    if(best<=0||j->ExceptionCheck()){
        LOG("room recover inventory save failed slot=%d",lobby.slot());
        j->DeleteLocalRef(cls);return -1;
    }
    if(!lobby.applySettlementReward()){
        LOG("room recover journal acknowledgement failed slot=%d",lobby.slot());
        j->DeleteLocalRef(cls);return -1;
    }
    lan24::SettlementRecord sr;
    const char* ledgerState=lobby.settlement(sr)?lan24::settlementStateName(uint8_t(sr.state)):"none";
    LOG("room recover slot=%d stage=%d tick=%d reward=%d saved=%d settle=%s",
        lobby.slot(),rec.stage+1,rec.ticks,rec.awards[rec.seat],best,ledgerState);
    j->DeleteLocalRef(cls);
    return best;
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
    lobby.stop();online=false;recovering19=false;
    if(usingRoomTextures&&game){
        usingRoomTextures=false;
        roomSlot(j,self,false,game->stageIndex,game->gear);
        trackFor(j,self,*game);renderSetup(j,self);
    }
    announce(j,self,Phase::Idle);resetRoomInput();
    queue19.clear();clock19.resume();lastFrame=start=0;motion.tick=-2;
}
int paintRoom(JNIEnv* j,jobject self,int w,int h,int64_t now,int buttons,uint64_t stick,int hz,bool option){
    auto state=lobby.state();
    if(state==Phase::Closed||state==Phase::Failed||state==Phase::Idle){
        announce(j,self,state,lobby.reason());leave(j,self);return -1;
    }
    if(!recovering19||state!=Phase::Cleared)announce(j,self,state);
    if(state==Phase::Recovering)return 0;
    if(recovering19){
        if(state==Phase::Cleared){
            lan24::SettlementRecord rec;
            bool found=lobby.settlement(rec);
            bool ok=found&&rec.state==lan24::SettlementRecord::Applied;
            auto cls=j->GetObjectClass(self);
            if(found&&rec.state==lan24::SettlementRecord::Committed&&!rec.localSlot.empty()){
                auto id=j->NewStringUTF(rec.localSlot.c_str());
                j->CallVoidMethod(self,j->GetMethodID(cls,"recoverySlot","(Ljava/lang/String;)V"),id);
                j->DeleteLocalRef(id);
                ok=saveRecovered(j,self)>0;
                roomSlot(j,self,false,game->stageIndex,game->gear);
            }
            j->CallVoidMethod(self,j->GetMethodID(cls,"recoveryNotice","(Z)V"),jboolean(ok));
            j->DeleteLocalRef(cls);
            leave(j,self);
            return -1;
        }
        return 0;
    }
    if(state==Phase::Loading){
        std::string key=world22::worlds[lobby.stage()].key;
        if(lobby.load(read(assets,key+(lobby.hard()?"_set_hard.dat":"_set.dat")),read(assets,key+"_hit.hit2"),true)){
            usingRoomTextures=true;resetRoomInput();
            paintLast19=0;paintGapSum19=0;paintFrames19=0;paintMaxGap19=0;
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
    if(state==Phase::Playing&&usingRoomTextures){
        if(paintLast19&&now>paintLast19){
            uint64_t gap=uint64_t(now-paintLast19);
            paintGapSum19+=gap;++paintFrames19;
            if(gap>paintMaxGap19)paintMaxGap19=gap>0xffffffffULL?0xffffffffu:uint32_t(gap);
        }
        paintLast19=now;
    }
    if(state==Phase::Playing){
        auto& team=*lobby.game();
        int slot=lobby.slot();
        auto sanitize=[](Input in){return unpack(in.down&8147u,in.pressed&8147u);};
        auto localUI=[&](Input in){
            if(exiting||(in.pressed&Pause)){exiting=true;return false;}
            if(in.pressed&Zoom)roomZoom=(roomZoom+1)%3;
            return true;
        };
        auto tickInput=[&](Input in){
            if(!localUI(in))return;
            auto sample=sanitize(in);
            if(!pace.push(sample))lobby.abort("输入积压超过上限");
            else pendingDownRoom=sample.down;
        };
        auto capture=[&](Input in){
            if(!localUI(in))return;
            auto sample=sanitize(in);
            if(sample.pressed||sample.down!=pendingDownRoom){
                if(pendingRoom.size()>=128){lobby.abort("输入边沿积压超过128项上限");return;}
                pendingRoom.push_back(sample);
                pendingDownRoom=sample.down;
                if(pendingRoom.size()>roomPendingMax)roomPendingMax=uint32_t(pendingRoom.size());
            }
        };
        auto adaptiveSample=[&]{
            if(exiting||!lobby.inputOpen()||!pace.samples.empty())return;
            Input sample;
            if(!pendingRoom.empty()){
                sample=pendingRoom.front();pendingRoom.pop_front();
                pendingDownRoom=sample.down;
            }else sample=unpack(pendingDownRoom&8147u,0);
            if(!pace.push(sample))lobby.abort("输入积压超过上限");
        };
        auto drainUI=[&](){capture(queue19.throughTransition(now));};
        pace.updateAdaptive();
        // Bounded backlog/backpressure policy:
        if(pace.adaptive){
            // R6 sustained slow-link mode: freeze the 60 Hz wall accumulation
            // and keep one live lookahead sample (from the lossless transition
            // journal when present). Logical ticks still advance whenever a
            // canonical batch is ready; no sample/edge is dropped or merged.
            if(clock19.last&&now>clock19.last)clock19.last=now;
            drainUI();
            adaptiveSample();
            ++roomAdaptiveFrames;
        }else{
        //  * recoverable burst (< Pace::capacity samples): 60 Hz logical clock
        //    continues and the up-to-6 step burst catches up.
        //  * sustained overload: when Pace is full (or preserved transition
        //    edges are replaying) wall-time accumulation stops by pinning
        //    clock19.last to now; no sample is dropped or merged and no logical
        //    tick is skipped. UI events are drained every display frame into
        //    a lossless transition journal (bounded to 128, explicit abort on
        //    overflow). The upstream queue keeps timestamped transitions.
        if(roomOverloadActive&&pace.samples.empty()&&pendingRoom.empty()){
            roomOverloadNs+=uint64_t(std::max<int64_t>(0,now-roomOverloadStart));
            roomOverloadActive=false;
        }
        if((pace.full()||!pendingRoom.empty())&&!roomOverloadActive){
            roomOverloadActive=true;++roomOverloadEvents;roomOverloadStart=now;
        }
        if(!pendingRoom.empty()){
            if(clock19.last&&now>clock19.last)clock19.last=now;
            drainUI();
            if(!pace.full()){
                auto sample=pendingRoom.front();pendingRoom.pop_front();
                if(!pace.push(sample))lobby.abort("输入积压超过上限");
                else pendingDownRoom=sample.down;
            }
        }else if(pace.full()||roomOverloadActive){
            if(clock19.last&&now>clock19.last)clock19.last=now;
            drainUI();
        }else{
            auto update=[&](int64_t at){
                clock19.update(at,queue19,tickInput,6000000000LL,true);
            };
            constexpr int64_t maxDelta=6000000000LL;
            if(clock19.last&&now>clock19.last){
                int64_t dt=std::min<int64_t>(now-clock19.last,maxDelta);
                int64_t due=(clock19.scaled+dt*60)/1000000000LL;
                int64_t roomTicks=int64_t(pace.room());
                if(due>roomTicks&&roomTicks>=0){
                    int64_t need=roomTicks*1000000000LL-clock19.scaled;
                    int64_t dtLimit=need>0?(need+59)/60:0;
                    update(clock19.last+dtLimit);
                }else update(now);
            }else update(now);
        }
        }
        bool frozen=pace.full()||!pendingRoom.empty()||roomOverloadActive;
        if(frozen)++roomOverloadFrames;
        // Up to six queued canonical samples may retire per presentation
        // callback during catch-up/recovery (still one input sample per tick).
        // A spare 90 Hz callback retires a delayed sample without a fresh tick.
        // Never predict a remote input.
        auto frameStartNs=nowNs();
        int64_t awaitSpentNs=0;
        for(int burst=0;!exiting&&burst<12&&!pace.samples.empty();burst++){
            if(burst>=6&&nowNs()-frameStartNs>=8000000LL)break;
            if(hz>60){
                motion.before(team.world);
                auto& f=team.player(slot).foot;motion.hero={f.x,f.y};motion.zoom=roomZoom;
            }
            bool advanced=false;
            for(int attempt=0;attempt<2;++attempt){
                if(pace.advance(lobby)){advanced=true;break;}
                int64_t elapsed=nowNs()-frameStartNs;
                if(attempt==0&&awaitSpentNs<2500000LL&&elapsed<8000000LL&&!roomOverloadActive&&pace.samples.size()>=3&&pace.samples.size()<=32){
                    auto budget=std::min<int64_t>({1500000,8000000LL-elapsed,2500000LL-awaitSpentNs});
                    auto w0=nowNs();
                    bool ready=lobby.awaitInput(uint32_t(budget/1000));
                    awaitSpentNs+=nowNs()-w0;
                    if(ready)continue;
                }
                break;
            }
            if(!advanced)break;
            for(int i=0;i<int(team.size());++i)sounds|=team.player(i).events;
            int tick=team.world.ticks;
            if(tick%60==0)
                LOG("room stage=%d slot=%d tick=%d hash=%016llx hp=%d,%d x=%.1f,%.1f casts=%d,%d",
                    team.world.stageIndex+1,slot,tick,(unsigned long long)team.digest(),team.player(0).hp,team.player(1).hp,
                    team.player(0).foot.x,team.player(1).foot.x,team.player(0).spells.serial,team.player(1).spells.serial);
            if(pace.adaptive&&pace.samples.empty())adaptiveSample();
        }
    }else{
        auto in=queue19.through(now);
        exiting=(in.pressed&Pause)||(done&&(in.pressed&(Reset|Jump)));
        clock19.resume();
    }
    if(state==Phase::Cleared&&!roomBest){
        const auto& team=*lobby.game();
        auto m=lobby.timing();
        uint64_t overloadNow=roomOverloadNs+(roomOverloadActive&&roomOverloadStart?uint64_t(std::max<int64_t>(0,now-roomOverloadStart)):0);
        LOG("room timing ticks=%u turns=%u gaps=%u empty_us=%llu max_gap_us=%u sim_us=%llu max_sim_us=%u net_us=%llu max_turn_us=%u peak_debt=%d wake_us=%llu max_wake_us=%u write_us=%llu max_write_us=%u read_us=%llu max_read_us=%u display_frames=%u display_avg_gap_us=%llu display_max_gap_us=%u overload_events=%u overload_frames=%u overload_ms=%llu pending_peak=%u pace_cap=%u rejected=%u",
            m.updates,m.turns,m.starved,(unsigned long long)m.emptyUs,m.longestGap,(unsigned long long)m.physicsUs,
            m.slowestUpdate,(unsigned long long)m.networkUs,m.slowestTurn,pace.peak,
            (unsigned long long)m.wakeUs,m.slowestWake,(unsigned long long)m.writeUs,m.slowestWrite,
            (unsigned long long)m.readUs,m.slowestRead,paintFrames19,
            (unsigned long long)(paintFrames19?paintGapSum19/paintFrames19:0ULL),paintMaxGap19,
            roomOverloadEvents,roomOverloadFrames,(unsigned long long)(overloadNow/1000000ULL),
            roomPendingMax,unsigned(lan24::Pace::capacity),pace.rejected);
        LOG("room adaptive frames=%u holds=%llu pending_peak=%u",
            roomAdaptiveFrames,(unsigned long long)pace.adaptive_holds,roomPendingMax);
        if(lobby.slot()==0){
            for(int i=1;i<6;++i){
                const auto& st=m.seats[i];
                if(!st.turns)continue;
                LOG("room seat=%d turns=%u arrive_avg_us=%llu arrive_max_us=%u read_avg_us=%llu read_max_us=%u",
                    i,st.turns,(unsigned long long)(st.arriveUs/st.turns),st.slowestArrive,
                    (unsigned long long)(st.readUs/st.turns),st.slowestRead);
            }
        }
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
