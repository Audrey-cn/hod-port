// Desktop interop client. No relay, no saved credentials or loot.
#include "pace.hpp"
#include "../campaign/scene.hpp"
#include <array>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <poll.h>
#include <termios.h>
#include <thread>
#include <unistd.h>

using namespace lan24;
using namespace std::chrono_literals;
namespace {
using Clock=std::chrono::steady_clock;
volatile std::sig_atomic_t quit=0;
void interrupt(int){quit=1;}
const char* name(State s){
    constexpr const char* names[]{"idle","listening","connecting","handshake","loading","ready","playing","cleared","defeated","closed","failed"};
    return names[int(s)];
}
struct Keyboard {
    termios saved{};
    bool restore=false;
    int directions[4]{};
    Keyboard(){
        if(!isatty(STDIN_FILENO)||tcgetattr(STDIN_FILENO,&saved))return;
        termios mode=saved;mode.c_lflag&=~(ECHO|ICANON);
        mode.c_cc[VMIN]=0;mode.c_cc[VTIME]=0;
        restore=!tcsetattr(STDIN_FILENO,TCSANOW,&mode);
    }
    ~Keyboard(){if(restore)tcsetattr(STDIN_FILENO,TCSANOW,&saved);}
    native19::Input sample(){
        using namespace native19;
        unsigned edge=0;
        pollfd p{STDIN_FILENO,POLLIN,0};
        if(poll(&p,1,0)>0&&(p.revents&POLLIN)){
            char buf[32];
            auto n=read(STDIN_FILENO,buf,sizeof(buf));
            for(int i=0;i<n;i++){
                switch(buf[i]|32){
                case 'a':directions[0]=16;directions[1]=0;break;
                case 'd':directions[1]=16;directions[0]=0;break;
                case 's':directions[2]=16;directions[3]=0;break;
                case 'w':directions[3]=16;directions[2]=0;break;
                case 'e':case 'b':edge|=Interact;break;
                    case 'r':edge|=4096u;break;
                case 'j':edge|=Strike;break;
                case 'k':case ' ':edge|=Jump;break;
                case 'l':edge|=Skill;break;
                case 'i':edge|=Dash;break;
                case 'q':quit=1;break;
                }
            }
        }
        unsigned mask=edge;
        for(unsigned i=0;i<4;++i)if(directions[i]>0){--directions[i];mask|=64u<<i;}
        return unpack(mask,edge);
    }
};
void report(Room& room){
    auto& game=*room.game();
    std::cout<<"tick="<<game.world.ticks<<" digest="<<std::hex<<game.digest()<<std::dec;
    for(int i=0;i<int(game.size());++i){
        auto& player=game.player(i);
        std::cout<<" p"<<i<<"="<<player.gear.hero<<"@"<<int(player.foot.x)<<","<<int(player.foot.y)
                 <<"/hp"<<player.hp<<"/mp"<<player.mp<<"/swing"<<player.swing;
        auto& l=game.links[i];
        if(l.active)std::cout<<"/dual"<<l.action<<"+"<<l.partner<<"/left"<<l.active;
        if(l.spirit)std::cout<<"/spirit";
        if(player.water)std::cout<<"/water"<<player.water;
    }
    if(game.world.cleared){
        auto& c=game.world.completion;
        std::cout<<" owner="<<c.owner<<" awards=";
        for(int i=0;i<c.members;++i)std::cout<<(i?",":"")<<c.awards[i];
    }
    std::cout<<std::endl;
}
}
int main(int argc,char** argv)try{
    if(argc<4||(std::string_view(argv[1])!="host"&&std::string_view(argv[1])!="join")){
        std::cerr<<"usage: bash lan/mac.sh host|join <peer-private-ipv4> <six-digit-code> [chapter 1..11] [--players 2..6] [--hero 0..11] [--exercise | --route FILE | --input FILE]\n";
        return 2;
    }
    ch1::Tape tape;
    int players=2,chapter=1,hero=0;
    bool exercise=false,custom=false;
    int seconds=0;
    auto number=[](const char* s,int lo,int hi){
        char* end=nullptr;long n=std::strtol(s,&end,10);
        if(!*s||*end||n<lo||n>hi)throw std::runtime_error("argument outside range");
        return int(n);
    };
    for(int i=4;i<argc;++i){
        std::string_view option(argv[i]);
        if(option=="--limit"&&i+1<argc)seconds=number(argv[++i],1,7200);
        else if(option=="--exercise")exercise=true;
        else if(option=="--players"&&i+1<argc)players=number(argv[++i],2,6);
        else if(option=="--hero"&&i+1<argc)hero=number(argv[++i],0,11);
        else if((option=="--route"||option=="--input")&&i+1<argc){
            custom=option=="--input";
            std::ifstream file(argv[++i]);
            if(!file||(tape=ch1::read(file)).empty())throw std::runtime_error("route file unavailable");
        }else if(i==4)chapter=number(argv[i],1,11);
        else return 2;
    }
    if(!tape.empty()&&(exercise||(!custom&&hero)))return 2;
    std::signal(SIGTERM,interrupt);std::signal(SIGINT,interrupt);
    Config config;
    config.host=std::string_view(argv[1])=="host";
    if(config.host){
        config.peerIp=argv[2];
        if(config.peerIp=="127.0.0.1")config.ip=config.peerIp;
    }else config.ip=argv[2];
    if(!*argv[2])return 2;
    config.code=argv[3];
    config.stage=chapter-1;
    config.players=players;
    if(!config.gear.reset(hero))return 2;
    if(!tape.empty()&&!custom&&config.stage){
        auto g=journey::standard(config.stage);
        if(!config.gear.restore(g.hero,g.weapon,g.armor,g.skill))return 2;
    }
    Room room;
    if(!room.start(config)){std::cerr<<room.reason()<<std::endl;return 2;}
    Keyboard keyboard;
    // A live participant may stay for the full 30-minute game clock.
    std::cout<<"limit="<<seconds<<"s port="<<config.port
             <<" keys=WASD J:strike K:jump L:skill I:dash E/B:interact R:dual Q:quit exercise="<<exercise<<std::endl;
    auto start=Clock::now(),next=start;
    State previous=State::Idle;
    unsigned sample=0;Pace pace;int issued=0,firstDebt=0;
    int occupied=-1,seat=-1;
    while(!quit&&(!seconds||Clock::now()<start+std::chrono::seconds(seconds))){
        auto state=room.state();
        if(room.connected()!=occupied||room.slot()!=seat){
            occupied=room.connected();seat=room.slot();
            std::cout<<"lobby="<<occupied<<"/"<<room.capacity()<<" local_slot="<<seat<<std::endl;
        }
        if(state!=previous){
            std::cout<<"state="<<name(state)<<" "<<room.reason()<<std::endl;
            previous=state;
        }
        auto input=keyboard.sample();
        if(state==State::Playing){
            if(exercise){
                unsigned t=(sample++ + 17u*room.slot())%300;
                unsigned buttons=t==20?native19::Strike:t==80?native19::Jump:t==140?native19::Skill:0;
                unsigned move=t>=170&&t<188?128:t>=210&&t<228?64:0;
                input=native19::unpack(input.down|buttons|move,input.pressed|buttons);
            }
            if(!tape.empty()){
                int t=issued++;
                unsigned mask=t<int(tape.size())?tape[t]:0u;
                unsigned prev=t&&t<=int(tape.size())?tape[t-1]:0u;
                input=native19::unpack(mask,mask&~prev);
            }
            pace.push(input);
            if(room.game()->world.ticks<60)firstDebt=pace.peak;
            for(int burst=0;burst<3&&pace.advance(room);++burst){
                if(room.game()->world.ticks%60==0)report(room);
            }
        }else if(state==State::Loading){
            if(!tape.empty()&&(room.stage()!=config.stage||room.hard()))return 2;
            std::cout<<"chapter="<<room.stage()+1<<" hard="<<room.hard()<<std::endl;
            std::string key=world22::worlds[room.stage()].key;
            auto set=ch1::asset((key+(room.hard()?"_set_hard.dat":"_set.dat")).c_str());
            auto hit=ch1::asset((key+"_hit.hit2").c_str());
            room.load(set,hit);
        }else if(state==State::Failed||state==State::Closed||state==State::Cleared||state==State::Defeated){
            if(room.game()){
                report(room);
                auto m=room.timing();
                std::cout<<"timing ticks="<<m.updates<<" turns="<<m.turns<<" gaps="<<m.starved
                         <<" empty_us="<<m.emptyUs<<" max_gap_us="<<m.longestGap<<" sim_us="<<m.physicsUs
                         <<" max_sim_us="<<m.slowestUpdate<<" net_us="<<m.networkUs<<" max_turn_us="<<m.slowestTurn
                         <<" first_debt="<<firstDebt<<" peak_debt="<<pace.peak<<" inflight="<<m.deepest<<std::endl;
            }
            return state==State::Cleared?0:1;
        }
        next+=std::chrono::nanoseconds(1000000000/60);
        if(state!=State::Playing&&next+100ms<Clock::now())next=Clock::now();
        std::this_thread::sleep_until(next);
    }
    if(room.game())report(room);
    room.stop();
    std::cout<<(quit?"local exit":"time limit")<<std::endl;
    return quit?0:3;
}catch(const std::exception& e){
    std::cerr<<"asset or simulation error: "<<e.what()<<std::endl;return 1;
}
