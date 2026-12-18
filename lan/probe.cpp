// Host-only integration probe. Uses exactly the production Room API, without
// JNI or a simulated wire. Teleport/finishing damage occur only in this file.
#include "room.hpp"
#include <chrono>
#include <iostream>
#include <thread>
using namespace lan24;
using namespace native19;
using namespace std::chrono_literals;
namespace {
using Time=std::chrono::steady_clock;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Battle {
    topology19::Body prize{},waiting{},outside{};
    int dualTick=0,bonusHits=0,hp=0;
    std::array<int,2> before{};
    explicit Battle(Play& w){
        auto chest=std::find_if(w.props.list.begin(),w.props.list.end(),[](auto& o){
            return o.kind==stage20::Kind::Chest&&o.type==4;
        });
        require(chest!=w.props.list.end(),"missing gold");
        prize={chest->x,chest->y+32,0,0,true};outside=w.foot;
        require(w.props.findTarget(prize,false)!=chest-w.props.list.begin(),"premature gold");
        auto& boss=w.raid;
        if(w.stageIndex){
            require(!boss.inRoom(w.map,outside.x,outside.y)&&boss.inRoom(w.map,prize.x,prize.y),"arena placement");
            waiting=prize;
            for(int x=boss.arena.left+20;x<boss.arena.right-16;x+=16){
                if(!boss.inRoom(w.map,x,prize.y)||w.map.wall(x,int(prize.y)-16))continue;
                if(std::abs(x-boss.x)>std::abs(waiting.x-boss.x))waiting.x=x;
            }
        }else waiting={w.boss.x-120,w.boss.y};
    }
    void place(Coop& game){
        auto& w=game.world;
        auto& raid=w.raid;
        auto& a=game.player(0);auto& b=game.player(1);
        int tick=w.ticks+1;
        hp=w.bossHp();
        before={a.pouch.total(),b.pouch.total()};
        if(tick>=11&&tick<=20&&!dualTick){
            float x=w.boss.x-40,y=w.boss.y-18;
            if(w.stageIndex){
                auto r=raid.target();
                if(r.w==0||r.h==0)r=raid.limb();
                x=raid.x-8;y=std::min(r.y+.5f*r.h+34,float(raid.arena.bottom));
                if(!raid.inRoom(w.map,x,y))y=raid.y;
            }
            a.foot=b.foot={x,y};a.dir=b.dir=1;
        }else{
            a.foot=outside;b.foot=w.defeated()?prize:waiting;
        }
    }
    void check(Coop& game){
        auto& w=game.world;
        auto& raid=w.raid;
        auto& a=game.player(0);auto& b=game.player(1);
        if(w.ticks==1)require(w.stageIndex?raid.engaged():w.boss.active,"guest did not trigger boss");
        if(!dualTick&&w.ticks>=10&&hp-w.bossHp()==a.gear.damage()+b.gear.damage()){
            require(a.swing==1&&b.swing==1,"same-frame sword claims");
            if(w.stageIndex)require(raid.melee.swings[0]==1&&raid.melee.swings[1]==1,"missing per-seat hits");
            dualTick=w.ticks;
        }
        if(w.ticks>20)require(dualTick,"missing simultaneous damage");
        if(dualTick&&w.ticks>=dualTick+6&&!w.defeated()){
            if(w.stageIndex&&raid.vulnerable()){
                if(raid.damage({0,0,float(w.map.width()),float(w.map.height())},raid.maxHp,1,-1))++bonusHits;
            }else if(!w.stageIndex&&w.boss.active){
                if(w.boss.strike({0,0,float(w.map.width()),float(w.map.height())},-1,w.boss.maxHp).hit)++bonusHits;
            }
        }
        if(!w.cleared)return;
        auto& co=w.completion;
        require(w.defeated()&&co.owner==1&&co.frame==w.ticks&&co.members==2&&co.claimed==3,"shared clear");
        require(co.index>=0&&w.bag.chests().at(co.index).type==4&&w.bag.chests().at(co.index).taken,"wrong chest");
        for(int i=0;i<2;++i){
            auto& bag=game.player(i).pouch;
            require(co.awards[i]>0&&bag.count(co.awards[i])>0&&bag.total()==before[i]+1,"missing personal reward");
            auto saved=bag.encode();w.settleShare(i,bag,game.player(i).gear);
            require(saved==bag.encode(),"duplicate settlement");
        }
    }
};
void invalid(){
    Room r;
    Config c;
    c.code="103881";
    for(auto invalid:{"","localhost","127.0.0.1.example","1.2.3.4","0.0.0.0","172.32.0.1","169.255.1.1","::1"}){
        c.ip=invalid;require(!r.start(c)&&r.state()==State::Failed,"public input accepted");
    }
    c.ip="127.0.0.1";
    for(auto code:{"","00000","1234567","00001a"}){c.code=code;require(!r.start(c),"malformed code");}
    c.code="000010";c.host=true;c.stage=11;require(!r.start(c),"unknown chapter");
    c.stage=0;c.port=55487;
    auto begin=Time::now();
    for(int i=0;i<40;i++){
        require(r.start(c),"restart");
        for(int j=0;j<200&&r.state()==State::Connecting;++j)std::this_thread::sleep_for(1ms);
        require(r.state()==State::Listening,"listener startup");r.stop();
        require(r.state()==State::Idle&&!r.game(),"failed to release");
    }
    require(Time::now()-begin<2s,"slow cancellation");
    std::cout<<"invalid=PASS restarts=40\n";
}
int run(bool host,int port,const std::string& mode,int stage,bool hard){
    bool fight=mode=="battle";
    Config c;
    c.host=host;c.port=uint16_t(port);c.ip="127.0.0.1";c.peerIp=c.ip;
    c.code=!host&&mode=="wrong"?"123400":"000178";
    c.stage=host?stage:(stage+1)%11;c.hard=host?hard:!hard;
    roster22::Loadout alt;
    if(!fight){require(alt.reset(1)&&alt.cycle(0,1)&&alt.cycle(1,1)&&alt.cycle(2,1),"custom gear");}
    if(!host)c.gear=alt;
    Room room;
    require(room.start(c)&&room.slot()==int(!host),"start role");
    auto limit=Time::now()+15s;
    bool announced=false,paused=false,stalled=false,edge=false;
    int placed=-1;
    std::unique_ptr<Battle> battle;
    while(Time::now()<limit){
        auto state=room.state();
        if(state==State::Listening&&!announced){std::cout<<"listening"<<std::endl;announced=true;}
        if(state==State::Loading){
            require(room.stage()==stage&&room.hard()==hard,"chapter authority");
            std::string key=world22::worlds[stage].key;
            auto set=ch1::asset((key+(hard?"_set_hard.dat":"_set.dat")).c_str());
            auto hit=ch1::asset((key+"_hit.hit2").c_str());
            if(!host&&mode=="content")set.push_back(0);
            require(room.load(set,hit),"load");
            require(!room.load(set,hit)&&room.game()->size()==2,"repeat load");
            require(room.game()->player(1).gear.digest()==alt.digest(),"gear authority");
            if(fight)battle=std::make_unique<Battle>(room.game()->world);
        }else if(state==State::Playing){
            auto& game=*room.game();
            auto& w=game.world;
            if(mode=="timeout"&&!host){std::this_thread::sleep_for(100ms);continue;}
            if(mode=="edges"&&host&&!paused){std::this_thread::sleep_for(160ms);paused=true;}
            if(fight&&placed!=w.ticks&&!w.cleared){placed=w.ticks;battle->place(game);}
            unsigned tap=0;
            if(fight&&w.ticks==0)tap=Strike;
            if(fight&&!host&&w.defeated())tap=Interact;
            if(mode=="edges"&&!host&&stalled&&!edge){tap=Strike;edge=true;}
            auto input=unpack(tap|Pause|Reset,tap|Pause|Reset);
            if(!room.step(input)){
                stalled=true;std::this_thread::sleep_for(60us);continue;
            }
            if(fight)battle->check(game);
            if(mode=="desync"&&!host&&w.ticks==4)++w.score;
            if(mode=="edges"&&w.ticks==60){
                require(game.player(0).swing==0&&game.player(1).swing==1&&(!room.slot()||edge),"lost or duplicate edge");
                std::cout<<"edge=1 digest="<<std::hex<<game.digest()<<std::dec<<std::endl;
                if(!host){room.stop();return 0;}
            }
            if(mode=="leave"&&host&&w.ticks==5){
                auto begin=Time::now();room.stop();
                require(Time::now()-begin<500ms&&!room.game(),"stop");std::cout<<"leave=1\n";return 0;
            }
            require(w.ticks<=1500,"battle did not finish");
        }else if(state==State::Cleared){
            require(bool(battle)&&battle->dualTick&&battle->bonusHits,"invalid receipt");
            auto& game=*room.game();auto& co=game.world.completion;
            require(!room.step({})&&co.claimed==3,"repeated receipt");
            std::cout<<"stage="<<stage<<" hard="<<hard<<" cleared=1 owner="<<co.owner<<" dual="<<battle->dualTick
                     <<" ticks="<<game.world.ticks<<" awards="<<co.awards[0]<<","<<co.awards[1]
                     <<" digest="<<std::hex<<game.digest()<<std::dec<<std::endl;
            return 0;
        }else if(state==State::Failed||state==State::Closed){
            int ticks=room.game()?room.game()->world.ticks:0;
            std::cout<<"end="<<int(state)<<" ticks="<<ticks<<" reason="<<room.reason()<<std::endl;
            require(!room.reason().empty(),"missing reason");
            if(mode=="wrong"||mode=="content")require(state==State::Failed&&!ticks,"wrong client accepted");
            else if(mode=="desync")require(state==State::Failed&&ticks>=30&&ticks<=33,"undetected state drift");
            else if(mode=="edges")require(host&&state==State::Closed&&ticks>=60,"interrupted before completion");
            else if(mode=="leave")require(!host&&state==State::Closed,"disconnect");
            else if(mode=="timeout")require(ticks<=2,"advanced on missing input");
            else require(false,"unexpected failure");
            return 0;
        }else std::this_thread::sleep_for(1ms);
    }
    throw std::runtime_error("test watchdog");
}
}
int main(int argc,char** argv)try{
    if(argc==2&&std::string_view(argv[1])=="validate"){invalid();return 0;}
    require(argc==6,"role port mode stage hard");
    return run(std::string_view(argv[1])=="host",std::atoi(argv[2]),argv[3],std::atoi(argv[4]),std::atoi(argv[5])!=0);
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
