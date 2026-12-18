#include "render.hpp"
#include "../lan/room.hpp"
#include "../lan/pace.hpp"
#include "../lan/view.hpp"
#ifdef HOD_CAMPAIGN
#include "../campaign/accept.hpp"
#include "../party/replay.hpp"
#include "../party/all.hpp"
#endif
#include <time.h>
#ifdef HOD_TOUR
#include "../encounter/tour.hpp"
#elif defined(HOD_TRIAL)
#include "../encounter/trial.hpp"
#endif
using namespace native19;
namespace {
std::unique_ptr<Renderer> screen;
std::unique_ptr<Play> game;
Clock clock19;
Commands queue19;
Motion motion;
int64_t nowNs(){
    timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);
    return 1000000000LL*t.tv_sec+t.tv_nsec;
}
int64_t lastFrame=0;
AAssetManager* assets=nullptr;
int64_t start=0;
int samples=0,previous=0,playingCue=-1;
#ifdef HOD_REPLAY
constexpr bool validating=true;
constexpr unsigned tape[]={
#include "../private/input.inc"
};
#elif defined(HOD_SURVEY) || defined(HOD_TRIAL) || defined(HOD_CAMPAIGN)
constexpr bool validating=true;
#else
constexpr bool validating=false;
#endif
void restart(JNIEnv* j,jobject self,bool hard=false,int stage=0,const roster22::Loadout* gear=nullptr){
    std::string key=world22::worlds[stage].key;
    auto next=std::make_unique<Play>(read(assets,key+(hard?"_set_hard.dat":"_set.dat")),
        read(assets,key+"_hit.hit2"),hard,stage,gear?gear->hero:0);
    auto& g=next->gear;
    if(gear){g=*gear;g.cooldown=0;next->preview=g;}
    auto cls=j->GetObjectClass(self);
    auto track=j->GetMethodID(cls,"selectTrack","(I)V");
    if(!track)throw std::runtime_error("missing track selector");
    j->CallVoidMethod(self,track,stage);playingCue=stage;
    if(j->ExceptionCheck())throw std::runtime_error("music selection failed");
    auto slot=j->GetMethodID(cls,"chooseSlot","(IIIIIZ)V");
    if(!slot)throw std::runtime_error("missing slot selector");
    roster22::Loadout classic;classic.reset(0);
    j->CallVoidMethod(self,slot,stage,g.hero,g.weaponId(),g.armorId(),g.skillId(),
                      jboolean(stage==0&&classic.sameEquipment(g)));
    if(j->ExceptionCheck())throw std::runtime_error("slot selection failed");
    auto completed=j->GetMethodID(cls,"completed","(ZZ)I");
    if(!completed)throw std::runtime_error("missing chapter record");
    for(int i=0;i<2;++i){
        next->clearMask[i]=j->CallIntMethod(self,completed,jboolean(validating),jboolean(i));
        if(j->ExceptionCheck())throw std::runtime_error("chapter history unavailable");
    }
    auto best=j->GetMethodID(cls,"readBest","(ZZ)I");
    auto load=j->GetMethodID(cls,"readPouch","(ZZ)Ljava/lang/String;");
    if(!best||!load)throw std::runtime_error("missing slot reader");
    next->personalBest=j->CallIntMethod(self,best,jboolean(validating),jboolean(hard));
    if(j->ExceptionCheck())throw std::runtime_error("read best failed");
    auto data=(jstring)j->CallObjectMethod(self,load,jboolean(validating),jboolean(hard));
    if(!data||j->ExceptionCheck())throw std::runtime_error("read pouch failed");
    auto text=j->GetStringUTFChars(data,nullptr);
    if(!text)throw std::runtime_error("pouch utf8");
    next->writable=next->pouch.decode(text);
    j->ReleaseStringUTFChars(data,text);
    // P27 R6: derive category 6/7/8 skill levels from the existing P21 raw
    // item counts loaded above (no new save key, legacy saves keep working).
    syncSkillProficiency(*next);
    next->preview=next->gear;
    j->DeleteLocalRef(data);j->DeleteLocalRef(cls);
    if(screen && (stage!=game->stageIndex||g.hero!=game->gear.hero||hard!=game->hard))
        screen.reset();
    game=std::move(next);
#ifdef HOD_TRIAL
    trial23::enter(*game);
    LOG("trial begin stage=%d hero=%d hard=%d",stage+1,g.hero,hard);
#endif
    if(!screen)screen=std::make_unique<Renderer>(j,self,assets,*game);
    samples=previous=start=0;motion.tick=-2;
}
#include "room.inc"
#ifdef HOD_CAMPAIGN
#include "../campaign/device.inc"
#endif
void problem(JNIEnv* env,const std::exception& ex){
    LOG("error: %s",ex.what());
    if(!env->ExceptionCheck())env->ThrowNew(env->FindClass("java/lang/IllegalStateException"),ex.what());
}
}
extern "C" JNIEXPORT void JNICALL Java_dev_audrey_hod_native19_Game_open(JNIEnv* j,jobject self,jobject mgr){
    try{
        assets=AAssetManager_fromJava(j,mgr);
        screen.reset();
        if(!game){
#ifdef HOD_CAMPAIGN
            checkRoutes(j,self);restart(j,self);game->tick(unpack(0,Pause));
#elif defined(HOD_TOUR)
            auto setup=trial23::load(1);restart(j,self,false,1,&setup);
#elif defined(HOD_TRIAL)
            roster22::Loadout setup;
            setup.reset(1);restart(j,self,true,1,&setup);
#elif defined(HOD_HARD)
            restart(j,self,true);
#else
            restart(j,self);
#endif
        }
        else renderSetup(j,self);
    }catch(const std::exception& e){problem(j,e);}
}
extern "C" JNIEXPORT void JNICALL Java_dev_audrey_hod_native19_Game_joinRoom(JNIEnv* j,jobject self,jboolean host,jstring ip,jstring code,jint players){
    try{
        if(online||!game||!game->paused||validating)return;
        auto str=[&](jstring input){
            auto chars=j->GetStringUTFChars(input,nullptr);
            if(!chars)throw std::runtime_error("room input");
            std::string out(chars);j->ReleaseStringUTFChars(input,chars);return out;
        };
        lan24::Config cfg;
        auto cls=j->GetObjectClass(self);
        auto path=j->GetMethodID(cls,"settlementPath","()Ljava/lang/String;");
        auto journal=(jstring)j->CallObjectMethod(self,path);
        j->DeleteLocalRef(cls);
        if(!journal||j->ExceptionCheck())return;
        cfg.ledger=str(journal);
        j->DeleteLocalRef(journal);
        cfg.host=host;cfg.players=players;cfg.ip=str(ip);cfg.code=str(code);
        cfg.stage=game->nextStage;cfg.hard=game->nextHard;cfg.gear=game->preview;cfg.gear.cooldown=0;
        roomBest=0;roomZoom=game->zoom;online=true;usingRoomTextures=false;
        queue19.clear();clock19.resume();
        if(!lobby.start(std::move(cfg))){announce(j,self,Phase::Failed,lobby.reason());leave(j,self);}
    }catch(const std::exception& e){problem(j,e);}
}
extern "C" JNIEXPORT void JNICALL Java_dev_audrey_hod_native19_Game_recoverRoom(JNIEnv* j,jobject self,jboolean host,jstring ip,jstring code){
    try{
        if(online||!game||!game->paused||validating)return;
        auto str=[&](jstring input){
            auto chars=j->GetStringUTFChars(input,nullptr);
            if(!chars)throw std::runtime_error("room recovery input");
            std::string out(chars);j->ReleaseStringUTFChars(input,chars);return out;
        };
        lan24::Config cfg;
        auto cls=j->GetObjectClass(self);
        auto path=j->GetMethodID(cls,"settlementPath","()Ljava/lang/String;");
        auto journal=(jstring)j->CallObjectMethod(self,path);
        j->DeleteLocalRef(cls);
        if(!journal||j->ExceptionCheck())return;
        cfg.ledger=str(journal);
        j->DeleteLocalRef(journal);
        cfg.recoverWindowMs=60000;cfg.recover=true;cfg.host=host;cfg.ip=str(ip);cfg.code=str(code);
        roomBest=0;roomZoom=game->zoom;online=true;usingRoomTextures=false;
        recovering19=true;
        queue19.clear();clock19.resume();
        if(!lobby.start(std::move(cfg))){announce(j,self,Phase::Failed,lobby.reason());leave(j,self);}
    }catch(const std::exception& e){problem(j,e);}
}
extern "C" JNIEXPORT void JNICALL Java_dev_audrey_hod_native19_Game_leaveRoom(JNIEnv* j,jobject self){
    try{leave(j,self);}catch(const std::exception& e){problem(j,e);}
}
extern "C" JNIEXPORT void JNICALL Java_dev_audrey_hod_native19_Game_submit(JNIEnv*,jobject,jlong stamp,jint mask,jint pressed){
    if(stamp<=0)queue19.clear();
    else queue19.push(stamp,unsigned(mask),unsigned(pressed));
}
extern "C" JNIEXPORT jint JNICALL Java_dev_audrey_hod_native19_Game_draw(JNIEnv* j,jobject self,jint w,jint h,jlong now,jint buttons,jboolean fresh,jlong stick,jlong callback,jint hz,jboolean option){
    try{
        if(!screen||!game)return 0;
#ifdef HOD_CAMPAIGN
        screen->gallery(*game,w,h);return 65536;
#endif
        if(fresh){clock19.resume();start=0;lastFrame=0;motion.tick=-2;}
        if(online){
            int result=paintRoom(j,self,w,h,now,buttons,stick,hz,option);
            if(result>=0)return result;
        }
        int64_t enter=nowNs();
#ifdef HOD_SURVEY
        if(!game->frozen()&&game->ticks>=314){
            int next=game->gear.hero+1;
            LOG("survey chapter=%d hero=%d tick=%d casts=%d mp=%d hp=%d error=%x",
                game->stageIndex+1,next-1,game->ticks,game->spells.serial,game->mp,game->hp,glGetError());
            if(next==12){game->tick(unpack(0,Pause));LOG("survey complete");}
            else{
                roster22::Loadout loadout;loadout.reset(next);
                restart(j,self,next%2,next%11,&loadout);
                now=nowNs();lastFrame=0;clock19.resume();
            }
        }
#endif
#ifdef HOD_TRIAL
        static int64_t clearTime=0;
        if(game->cleared&&game->stageIndex<10&&clearTime&&now-clearTime>1050000000LL){
            int next=game->stageIndex+1;
#ifdef HOD_TOUR
            auto setup=trial23::load(next);restart(j,self,false,next,&setup);
#else
            roster22::Loadout setup;setup.reset(next);
            restart(j,self,next%2,next,&setup);
#endif
            now=nowNs();lastFrame=0;clock19.resume();clearTime=0;
        }
#endif
        unsigned press=0;
        bool wasFrozen=game->frozen();
        if(wasFrozen){
            auto input=queue19.through(now);press=input.pressed;
            if(game->cleared&&game->stageIndex<10&&(input.pressed&Skill)){
                restart(j,self,game->hard,game->stageIndex+1,&game->gear);
                now=nowNs();lastFrame=0;
            }else if(game->retry(input)){
                restart(j,self,game->nextHard,game->nextStage,game->paused?&game->preview:&game->gear);
                now=nowNs();lastFrame=0;
            }
            else game->wake(input);
            clock19.resume();clock19.last=now;
            start=0;
        }else{
            clock19.update(now,queue19,[&](Input in){
#ifdef HOD_REPLAY
                size_t i=game->ticks;
                if(i<std::size(tape))in=unpack(tape[i],tape[i]&~(i?tape[i-1]:0));
#endif
#ifdef HOD_SURVEY
                int t=game->ticks;
                unsigned key=t==28?Skill:t==112?Jump:t==136?Strike:t==190?Zoom:t==236?Zoom:t==274?Zoom:0u;
                in=unpack(key|(t>=74&&t<142?128:0),key);
#endif
#ifdef HOD_TRIAL
                if(game->ended())return;
#ifdef HOD_TOUR
                in=trial23::replay(*game);
#else
                in=trial23::input(*game);
#endif
#endif
                press|=in.pressed;
                if(hz>60)motion.before(*game);
                game->tick(in);
                // P27 R6: chest rewards/pickups update Play::pouch inside the
                // tick; sync the owned-copy skill tier before the next Skill cast.
                syncSkillProficiency(*game);
            });
        }
        if(game->cleared&&!game->best){
            auto method=j->GetMethodID(j->GetObjectClass(self),"recordClear","(IIIIZZLjava/lang/String;)I");
            if(!method)throw std::runtime_error("missing score store");
            auto encoded=game->pouch.encode();
            auto saved=game->writable?j->NewStringUTF(encoded.c_str()):nullptr;
            if(j->ExceptionCheck())throw std::runtime_error("pouch encoding failed");
            game->best=j->CallIntMethod(self,method,game->ticks,game->score,game->props.opened,
                           jint(game->bag.mask()),jboolean(validating),jboolean(game->hard),saved);
            if(saved)j->DeleteLocalRef(saved);
#ifdef HOD_TRIAL
            clearTime=now;
            LOG("trial end stage=%d t=%d hp=%d form=%d casts=%d bolts=%d reward=%d saved=%d",game->stageIndex+1,
                game->ticks,game->hp,game->raid.form,game->spells.serial,game->raid.fired,game->completion.awards[0],game->best);
#endif
            if(j->ExceptionCheck())throw std::runtime_error("score store failed");
        }
        int64_t simulated=nowNs();
        const auto& p=*game;
        int cue=p.stageIndex+(p.fighting()&&!p.defeated()?11:0);
        if(cue!=playingCue&&!p.ended()){
            auto cls=j->GetObjectClass(self);
            auto method=j->GetMethodID(cls,"selectTrack","(I)V");
            if(!method)throw std::runtime_error("missing battle track selector");
            j->CallVoidMethod(self,method,cue);j->DeleteLocalRef(cls);
            if(j->ExceptionCheck())throw std::runtime_error("battle track failed");
            playingCue=cue;
        }
#ifdef HOD_COMPARE
        static bool verified=false;
        if(!verified){
            verified=true;
            Play view=p;
            for(int level:{0,1,2}){
                view.zoom=level;view.camera();
                screen->compare(view,w,h,buttons,stick,motion,hz,option);
            }
        }
#endif
        if(p.paused)screen->syncGear(j,self,p.preview);
        if(p.cleared&&p.completion.awards[0]>0)screen->syncGear(j,self,p.gear,p.completion.awards[0]);
        screen->paint(p,w,h,buttons,stick,motion,motion.fraction(p,clock19.scaled,hz),hz,option);
        int64_t submitted=nowNs();
        if(!wasFrozen && lastFrame && (now-lastFrame>25000000 || submitted-now>25000000)){
            LOG("gap_us=%lld ui_lag_us=%lld queue_us=%lld step_us=%lld submit_us=%lld tick=%d",
                (long long)((now-lastFrame)/1000),(long long)((callback-now)/1000),
                (long long)((enter-callback)/1000),(long long)((simulated-enter)/1000),
                (long long)((submitted-simulated)/1000),p.ticks);
        }
        lastFrame=now;
        if(!start){samples=0;start=now;previous=p.ticks;}
        ++samples;
        bool frozen=p.frozen();
#ifdef HOD_TRIAL
        auto fault=glGetError();
        if(fault!=GL_NO_ERROR)LOG("trial gl failure %x",fault);
        if(p.cleared&&p.stageIndex<10)frozen=false;
        if(!wasFrozen&&p.cleared)LOG("trial painted chapter=%d err=%x",p.stageIndex+1,fault);
#endif
        if(now-start>=5000000000LL||press||game->events) {
            LOG("elapsed_ms=%lld frames=%d steps=%d tick=%d pos=%.1f,%.1f hp=%d hits=%d zoom=%d action=%d events=%u pause=%d target=%d boss=%d floor_y=%.0f cleared=%d hard=%d guards=%zu page=%d bag=%d stage=%d hero=%d weapon=%d armor=%d skill=%d mp=%d cd=%d casts=%d field=%zu",
                (long long)((now-start)/1000000),samples,p.ticks-previous,p.ticks,p.foot.x,p.foot.y,p.hp,p.score,p.zoom,p.anim,p.events,frozen,hz,p.bossHp(),p.stageIndex?p.raid.y:p.boss.y,p.cleared,p.hard,p.guards.size(),p.journal?p.page.tab:-1,p.pouch.total(),p.stageIndex+1,p.gear.hero,p.gear.weaponId(),p.gear.armorId(),p.gear.skillId(),p.mp,p.gear.cooldown,p.spells.serial,p.field.objects.size());
            if(now-start>=5000000000LL){start=now;samples=0;previous=p.ticks;}
        }
        return int(std::exchange(game->events,0u))|(p.cleared&&p.stageIndex<10?1048576:0)|(p.journal?524288:0)|(p.paused?262144:0)|(frozen?65536:0)|(queue19.queued()?131072:0);
    }catch(const std::exception& e){problem(j,e);return 65536;}
}
extern "C" JNIEXPORT void JNICALL Java_dev_audrey_hod_native19_Game_close(JNIEnv*,jobject){
    lobby.stop();online=usingRoomTextures=false;announced=Phase::Idle;
    screen.reset();game.reset();clock19.resume();queue19.clear();
}
