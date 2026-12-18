// Desktop interop client. No relay, no saved credentials or loot.
#include "pace.hpp"
#include "settlement.hpp"
#include "view.hpp"
#include "../campaign/scene.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <array>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <poll.h>
#include <termios.h>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace lan24;
using namespace std::chrono_literals;
namespace {
using Clock=std::chrono::steady_clock;
uint32_t pct(std::vector<uint32_t> v,double p){
    if(v.empty())return 0;
    std::sort(v.begin(),v.end());
    size_t n=size_t(std::ceil(p*v.size()));
    return v[n?std::min(n-1,v.size()-1):0];
}
uint32_t usOf(Clock::time_point a,Clock::time_point b){
    auto d=std::chrono::duration_cast<std::chrono::microseconds>(b-a).count();
    return d<0?0u:d>0xffffffffll?0xffffffffu:uint32_t(d);
}
volatile std::sig_atomic_t quit=0;
void interrupt(int){quit=1;}
const char* name(State s){
    constexpr const char* names[]{"idle","listening","connecting","handshake","loading","ready","playing","cleared","defeated","closed","failed","recovering"};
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

// R4/R5 desktop real per-seat storage. LAN_STORE points at this process's
// own private directory; clients never read another seat's files. The clear
// file keeps an append history of applied completion keys (so a later game
// never hides an earlier applied completion), and a pending intent makes the
// pouch/clear update crash-idempotent between inventory write and clear append.
std::string storeDir;
bool readText(const std::string& path,std::string& out){
    std::ifstream f(path,std::ios::binary);if(!f)return false;
    out.assign((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
    return true;
}
bool writeText(const std::string& path,const std::string& text){
    auto tmp=path+".tmp";
    {
        std::ofstream f(tmp,std::ios::trunc|std::ios::binary);
        if(!f)return false;
        f.write(text.data(),std::streamsize(text.size()));f.flush();
        if(!f)return false;
    }
    return std::rename(tmp.c_str(),path.c_str())==0;
}
uint64_t hashText(const std::string& text){
    uint64_t hash=0xcbf29ce484222325ULL;
    for(unsigned char c:text){hash^=c;hash*=0x100000001b3ULL;}
    return hash;
}
std::string clearRecord(const SettlementRecord& r){
    return "session="+std::to_string(r.session)+"\ndigest="+std::to_string(r.digest)+
           "\nticks="+std::to_string(r.ticks)+"\nstage="+std::to_string(r.stage)+
           "\nmembers="+std::to_string(r.members)+"\n";
}
struct ClearBlock {
    uint32_t session=0;uint64_t digest=0;uint32_t ticks=0;int stage=-1,members=0;
};
bool parseClearBlocks(const std::string& text,std::vector<ClearBlock>& out){
    out.clear();
    ClearBlock cur;bool has=false;
    size_t pos=0;
    while(pos<=text.size()){
        size_t end=text.find('\n',pos);
        std::string line=text.substr(pos,end==std::string::npos?std::string::npos:end-pos);
        pos=end==std::string::npos?text.size()+1:end+1;
        if(line.empty()){
            if(has){out.push_back(cur);cur=ClearBlock{};has=false;}
            continue;
        }
        auto eq=line.find('=');if(eq==std::string::npos)continue;
        auto key=line.substr(0,eq),val=line.substr(eq+1);
        if(key=="session"&&has){out.push_back(cur);cur=ClearBlock{};has=false;}
        try{
            if(key=="session"){cur.session=uint32_t(std::stoul(val));has=true;}
            else if(key=="digest"){cur.digest=std::stoull(val);has=true;}
            else if(key=="ticks"){cur.ticks=uint32_t(std::stoul(val));has=true;}
            else if(key=="stage"){cur.stage=std::stoi(val);has=true;}
            else if(key=="members"){cur.members=std::stoi(val);has=true;}
        }catch(...){return false;}
    }
    return true;
}
bool blockMatches(const ClearBlock& b,const SettlementRecord& r){
    return b.session==r.session&&b.digest==r.digest&&b.ticks==r.ticks&&
           b.stage==r.stage&&b.members==r.members;
}
bool clearMatches(const SettlementRecord& r,SettlementRecord* parsed=nullptr){
    if(storeDir.empty())return false;
    std::string text;
    if(!readText(storeDir+"/clear",text))return false;
    std::vector<ClearBlock> blocks;
    if(!parseClearBlocks(text,blocks))return false;
    for(const auto& b:blocks){
        if(!blockMatches(b,r))continue;
        if(parsed){
            SettlementRecord tmp=r;tmp.state=lan24::SettlementRecord::Applied;
            tmp.session=b.session;tmp.digest=b.digest;tmp.ticks=b.ticks;
            tmp.stage=b.stage;tmp.members=b.members;
            *parsed=tmp;
        }
        return true;
    }
    return false;
}
bool appendClear(const SettlementRecord& r){
    std::string text;
    if(!readText(storeDir+"/clear",text))text.clear();
    std::vector<ClearBlock> blocks;
    if(!parseClearBlocks(text,blocks))return false;
    for(const auto& b:blocks)if(blockMatches(b,r))return true;
    auto block=clearRecord(r);
    if(!text.empty()){
        if(text.back()!='\n')text+='\n';
        text+='\n';
    }
    text+=block;
    return writeText(storeDir+"/clear",text);
}
struct PendingApply {
    uint32_t session=0;uint64_t digest=0;uint32_t ticks=0;int stage=-1,members=0;
    uint64_t beforeHash=0,afterHash=0;
    std::string payload;
};
std::string encodePending(const PendingApply& p){
    return "HOD_PENDING 1\nsession="+std::to_string(p.session)+
           "\ndigest="+std::to_string(p.digest)+"\nticks="+std::to_string(p.ticks)+
           "\nstage="+std::to_string(p.stage)+"\nmembers="+std::to_string(p.members)+
           "\nbefore="+std::to_string(p.beforeHash)+"\nafter="+std::to_string(p.afterHash)+
           "\npayload="+p.payload+"\n";
}
bool parsePending(const std::string& text,PendingApply& p){
    if(text.rfind("HOD_PENDING 1\n",0)!=0)return false;
    bool ok=false;
    size_t pos=0;
    while(pos<text.size()){
        size_t end=text.find('\n',pos);
        std::string line=text.substr(pos,end==std::string::npos?std::string::npos:end-pos);
        pos=end==std::string::npos?text.size():end+1;
        auto eq=line.find('=');if(eq==std::string::npos)continue;
        auto key=line.substr(0,eq),val=line.substr(eq+1);
        try{
            if(key=="session")p.session=uint32_t(std::stoul(val));
            else if(key=="digest")p.digest=std::stoull(val);
            else if(key=="ticks")p.ticks=uint32_t(std::stoul(val));
            else if(key=="stage")p.stage=std::stoi(val);
            else if(key=="members")p.members=std::stoi(val);
            else if(key=="before")p.beforeHash=std::stoull(val);
            else if(key=="after")p.afterHash=std::stoull(val);
            else if(key=="payload"){p.payload=val;ok=true;}
        }catch(...){return false;}
    }
    return ok&&!p.payload.empty();
}
bool finishPendingApply(){
    const std::string pendingPath=storeDir+"/pending";
    std::string text;
    if(!readText(pendingPath,text))return true;
    PendingApply p;
    if(!parsePending(text,p))return false;
    std::string pouch="P21/";
    readText(storeDir+"/pouch",pouch);
    auto current=hashText(pouch);
    SettlementRecord key;key.session=p.session;key.digest=p.digest;key.ticks=p.ticks;
    key.stage=p.stage;key.members=p.members;
    if(current==p.afterHash){
        if(!appendClear(key))return false;
    }else if(current==p.beforeHash){
        if(!writeText(storeDir+"/pouch",p.payload))return false;
        if(!appendClear(key))return false;
    }else return false;
    std::remove(pendingPath.c_str());
    return true;
}
bool applyLocalReward(Room& room){
    SettlementRecord rec;
    if(!room.settlement(rec))return true;
    if(rec.state==SettlementRecord::Applied)return true;
    if(rec.state!=SettlementRecord::Committed)return false;
    if(storeDir.empty())return room.applySettlementReward();
    std::error_code ec;
    std::filesystem::create_directories(storeDir,ec);
    if(ec)return false;
    if(!finishPendingApply())return false;
    bool already=clearMatches(rec);
    if(!already){
        std::string raw="P21/";
        if(readText(storeDir+"/pouch",raw)){}
        p21::Pouch stored,earned;
        if(!stored.decode(raw))return false;
        if(!earned.decode(rec.earned))return false;
        auto encoded=lan24::merged(stored,earned).encode();
        PendingApply p;
        p.session=rec.session;p.digest=rec.digest;p.ticks=rec.ticks;
        p.stage=rec.stage;p.members=rec.members;
        p.beforeHash=hashText(raw);p.afterHash=hashText(encoded);p.payload=encoded;
        const std::string pendingPath=storeDir+"/pending";
        if(!writeText(pendingPath,encodePending(p)))return false;
        if(!writeText(storeDir+"/pouch",encoded))return false;
        // Fault-injection hook for R6 crash-after-pouch-restart verification
        // (desktop test client only; never set in normal runs).
        if(const char* crash=std::getenv("LAN_CRASH_AFTER_POUCH");crash&&std::string_view(crash)=="1")
            std::_Exit(137);
        if(!appendClear(rec))return false;
        std::remove(pendingPath.c_str());
        std::string back;
        if(!readText(storeDir+"/pouch",back)||back!=encoded)return false;
        if(!clearMatches(rec))return false;
    }else{
        // Crash between inventory write and journal acknowledgment: verify the
        // readback again and only acknowledge, never merge a second time.
        std::string back;
        if(!readText(storeDir+"/pouch",back))return false;
        p21::Pouch parsed;
        if(!parsed.decode(back))return false;
        if(!clearMatches(rec))return false;
    }
    return room.applySettlementReward();
}
void printStore(const char* phase,const Room& room,int fallbackSeat){
    SettlementRecord rec;
    bool has=room.settlement(rec);
    int seat=has?rec.seat:fallbackSeat;
    std::string pouch="P21/",clear;
    if(!storeDir.empty()){readText(storeDir+"/pouch",pouch);readText(storeDir+"/clear",clear);}
    p21::Pouch parsed;bool valid=parsed.decode(pouch);
    uint64_t hash=0xcbf29ce484222325ULL;
    for(unsigned char c:pouch){hash^=c;hash*=0x100000001b3ULL;}
    bool storeClear=has&&clearMatches(rec);
    int award=has&&seat>=0&&seat<6?rec.awards[seat]:-1;
    std::cout<<"store phase="<<phase<<" seat="<<seat
             <<" ledger="<<(has?lan24::settlementStateName(uint8_t(rec.state)):"none")
             <<" applied="<<(has&&rec.state==lan24::SettlementRecord::Applied?1:0)
             <<" clear="<<(storeClear?1:0)
             <<" pouch_total="<<(valid?parsed.total():-1)
             <<" pouch_hash="<<std::hex<<hash<<std::dec
             <<" pouch="<<pouch
             <<" award_id="<<award<<" award_count="<<(valid?parsed.count(award):-1)
             <<" session="<<(has?rec.session:0)
             <<" digest="<<std::hex<<(has?rec.digest:0)<<std::dec
             <<" stage="<<(has?rec.stage:-1)
             <<" ticks="<<(has?rec.ticks:0)
             <<" earned="<<(has?rec.earned:"")
             <<std::endl;
}
}
int main(int argc,char** argv)try{
    if(argc<4||(std::string_view(argv[1])!="host"&&std::string_view(argv[1])!="join")){
        std::cerr<<"usage: bash lan/mac.sh host|join <peer-private-ipv4> <six-digit-code> [chapter 1..11] [--players 2..6] [--hero 0..11] [--exercise | --route FILE | --input FILE]\n";
        return 2;
    }
    ch1::Tape tape;
    int players=2,chapter=1,hero=0;
    bool exercise=false,custom=false,recover=false;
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
        else if(option=="--recover")recover=true;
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
    config.trace=std::getenv("LAN_TRACE")!=nullptr;
    config.recover=recover;
    if(const char* store=std::getenv("LAN_STORE"))storeDir=store;
    if(const char* v=std::getenv("LAN_RECOVER_WINDOW_MS"))config.recoverWindowMs=uint32_t(number(v,0,600000));
    if(const char* v=std::getenv("LAN_RECOVER_HOLD_MS"))config.recoverHoldMs=uint32_t(number(v,0,600000));
    if(const char* ledger=std::getenv("LAN_LEDGER"))config.ledger=ledger;
    if(const char* port=std::getenv("LAN_PORT"))config.port=uint16_t(number(port,1024,65535));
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
    bool timed=false;Clock::time_point beginClock{},lastLoop{},lastTick{};
    std::deque<Clock::time_point> sampledTimes;
    std::vector<uint32_t> tickGaps,displayGaps,sampleAges;
    std::vector<Clock::time_point> tickTimes;
    uint64_t overloadUs=0;uint32_t overloadEvents=0,overloadFrames=0;Clock::time_point overloadStart{};
    bool overloadActive=false;
    auto reportPerf=[&]{
        if(!room.game()||!timed)return;
        uint64_t slowest60=0;
        for(size_t i=60;i<tickTimes.size();++i)slowest60=std::max(slowest60,uint64_t(usOf(tickTimes[i-60],tickTimes[i])));
        auto m=room.timing();
        std::cout<<"perf slowest60_us="<<slowest60
                 <<" p99_tick_us="<<pct(tickGaps,0.99)
                 <<" max_tick_us="<<(tickGaps.empty()?0:*std::max_element(tickGaps.begin(),tickGaps.end()))
                 <<" sample_age_p99_ms="<<(pct(sampleAges,0.99)/1000)
                 <<" max_sample_age_ms="<<(sampleAges.empty()?0:*std::max_element(sampleAges.begin(),sampleAges.end())/1000)
                 <<" display_frames="<<displayGaps.size()
                 <<" p99_display_us="<<pct(displayGaps,0.99)
                 <<" max_display_us="<<(displayGaps.empty()?0:*std::max_element(displayGaps.begin(),displayGaps.end()))
                 <<" wake_us="<<m.wakeUs<<" wake_max="<<m.slowestWake
                 <<" write_us="<<m.writeUs<<" write_max="<<m.slowestWrite
                 <<" read_us="<<m.readUs<<" read_max="<<m.slowestRead
                 <<" overload_events="<<overloadEvents<<" overload_frames="<<overloadFrames
                 <<" overload_ms="<<((overloadUs+(overloadActive?uint64_t(usOf(overloadStart,Clock::now())):0))/1000)
                 <<" rejected="<<pace.rejected<<" pace_cap="<<Pace::capacity
                 <<" adaptive="<<int(pace.adaptive)<<" adaptive_holds="<<pace.adaptive_holds<<std::endl;
        for(int i=1;i<6;++i){
            const auto& st=m.seats[i];
            if(st.turns)std::cout<<"perf seat="<<i<<" turns="<<st.turns<<" arrive_avg_us="<<st.arriveUs/st.turns
                                  <<" arrive_max_us="<<st.slowestArrive<<" read_max_us="<<st.slowestRead<<std::endl;
        }
        std::vector<uint32_t> wake,write,rd,wait,sim;
        int local=room.slot();
        for(auto& row:m.trace){
            if(row.seat!=local)continue;
            if(row.stage==TraceWake)wake.push_back(row.us);
            else if(row.stage==TraceWrite)write.push_back(row.us);
            else if(row.stage==TraceRead)rd.push_back(row.us);
            else if(row.stage==TraceWait)wait.push_back(row.us);
            else if(row.stage==TraceSim)sim.push_back(row.us);
        }
        std::cout<<"perf seat="<<local<<" wake_p99="<<pct(wake,0.99)
                 <<" write_p99="<<pct(write,0.99)<<" read_p99="<<pct(rd,0.99)
                 <<" wait_p99="<<pct(wait,0.99)<<" sim_p99="<<pct(sim,0.99)
                 <<" sim_max="<<(sim.empty()?0:*std::max_element(sim.begin(),sim.end()))<<std::endl;
    };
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
        if(config.recover){
            auto label=std::getenv("LAN_STORE_LABEL");
            const char* phase=label?label:"recovery";
            if(state==State::Recovering||state==State::Connecting||state==State::Ready||state==State::Playing){
                // Wait for the terminal decision. An early write races the
                // state snapshot and misreports first delivery as a duplicate.
                std::this_thread::sleep_for(1ms);
                continue;
            }
            if(state==State::Cleared){
                SettlementRecord sr;
                bool wasApplied=room.settlement(sr)&&sr.state==SettlementRecord::Applied;
                if(!applyLocalReward(room)){
                    std::cout<<"state=failed recover_result=failed reason=存入本席背包失败"
                             <<" recovered="<<room.recovered()<<" duplicates="<<room.recoveryDuplicates()
                             <<" rejected="<<room.recoveryRejected()<<std::endl;
                    printStore(phase,room,room.slot());
                    return 1;
                }
                bool nowApplied=room.settlement(sr)&&sr.state==SettlementRecord::Applied;
                std::cout<<"state=cleared recover_applied_now="<<((!wasApplied&&nowApplied)?1:0)
                         <<" already="<<(wasApplied?1:0)
                         <<" recovered="<<room.recovered()
                         <<" duplicates="<<room.recoveryDuplicates()
                         <<" rejected="<<room.recoveryRejected()<<std::endl;
                printStore(phase,room,room.slot());
                return 0;
            }
            if(state==State::Failed||state==State::Closed){
                std::cout<<"state="<<name(state)<<" recover_result=failed reason="<<room.reason()
                         <<" recovered="<<room.recovered()
                         <<" duplicates="<<room.recoveryDuplicates()
                         <<" rejected="<<room.recoveryRejected()<<std::endl;
                printStore(phase,room,room.slot());
                return 1;
            }
            std::this_thread::sleep_for(1ms);
            continue;
        }
        if(state==State::Playing){
            auto loopNow=Clock::now();
            if(!timed){timed=true;beginClock=loopNow;lastLoop=loopNow;next=loopNow;}
            else if(loopNow>lastLoop){displayGaps.push_back(usOf(lastLoop,loopNow));lastLoop=loopNow;}
            // Bounded backpressure: when Pace reaches capacity, stop generating
            // samples until the backlog drains completely; edges/ticks stay in
            // the input source and are not dropped.
            if(pace.full()&&!overloadActive){overloadActive=true;++overloadEvents;overloadStart=loopNow;}
            if(overloadActive&&pace.samples.empty()){overloadUs+=usOf(overloadStart,loopNow);overloadActive=false;}
            auto sampleOne=[&]{
                auto input=keyboard.sample();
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
                if(!pace.push(input))throw std::runtime_error("pace rejected");
                sampledTimes.push_back(Clock::now());
                if(room.game()->world.ticks<60)firstDebt=pace.peak;
            };
            if(!overloadActive&&pace.canSample(room)) sampleOne();
            else if(pace.full()||overloadActive) ++overloadFrames;
            auto frameStart=Clock::now();
            uint32_t awaitSpentUs=0;
            for(int burst=0;burst<12&&!pace.samples.empty();++burst){
                if(burst>=6&&usOf(frameStart,Clock::now())>=8000u)break;
                auto before=pace.samples.size();
                bool advanced=false;
                for(int attempt=0;attempt<2;++attempt){
                    if(pace.advance(room)){advanced=true;break;}
                    auto elapsed=usOf(frameStart,Clock::now());
                    if(attempt==0&&awaitSpentUs<2500u&&elapsed<8000u&&!overloadActive&&pace.samples.size()>=3&&pace.samples.size()<=32){
                        auto budget=std::min<uint32_t>({1500u,8000u-elapsed,2500u-awaitSpentUs});
                        auto w0=Clock::now();
                        bool ready=room.awaitInput(budget);
                        awaitSpentUs+=usOf(w0,Clock::now());
                        if(ready)continue;
                    }
                    break;
                }
                if(!advanced)break;
                auto nowTick=Clock::now();
                if(before!=pace.samples.size()){
                    sampleAges.push_back(usOf(sampledTimes.front(),nowTick));
                    sampledTimes.pop_front();
                }
                if(lastTick!=Clock::time_point{})tickGaps.push_back(usOf(lastTick,nowTick));
                lastTick=nowTick;tickTimes.push_back(nowTick);
                if(room.game()->world.ticks%60==0)report(room);
                if(!overloadActive&&pace.adaptive&&pace.samples.empty()&&room.inputOpen())
                    sampleOne();
            }
            auto endLoop=Clock::now();
            if(overloadActive&&pace.samples.empty()){overloadUs+=usOf(overloadStart,endLoop);overloadActive=false;}
        }else if(state==State::Loading){
            if(!tape.empty()&&(room.stage()!=config.stage||room.hard()))return 2;
            std::cout<<"chapter="<<room.stage()+1<<" hard="<<room.hard()<<std::endl;
            std::string key=world22::worlds[room.stage()].key;
            auto set=ch1::asset((key+(room.hard()?"_set_hard.dat":"_set.dat")).c_str());
            auto hit=ch1::asset((key+"_hit.hit2").c_str());
            room.load(set,hit);
        }else if(state==State::Failed||state==State::Closed||state==State::Cleared||state==State::Defeated){
            if(state==State::Cleared){
                if(!applyLocalReward(room)){
                    std::cout<<"state=failed store apply failed"<<std::endl;
                    return 1;
                }
            }
            if(room.game()){
                report(room);
                reportPerf();
                SettlementRecord sr;
                if(room.settlement(sr))
                    std::cout<<"ledger state="<<settlementStateName(uint8_t(sr.state))
                             <<" session="<<sr.session<<" stage="<<sr.stage+1
                             <<" ticks="<<sr.ticks<<" digest="<<std::hex<<sr.digest<<std::dec
                             <<" claimed="<<sr.claimed<<" awards=";
                if(room.settlement(sr)){for(int i=0;i<sr.members;++i)std::cout<<(i?",":"")<<sr.awards[i];std::cout<<std::endl;}
                auto m=room.timing();
                std::cout<<"timing ticks="<<m.updates<<" turns="<<m.turns<<" gaps="<<m.starved
                         <<" empty_us="<<m.emptyUs<<" max_gap_us="<<m.longestGap<<" sim_us="<<m.physicsUs
                         <<" max_sim_us="<<m.slowestUpdate<<" net_us="<<m.networkUs<<" max_turn_us="<<m.slowestTurn
                         <<" first_debt="<<firstDebt<<" peak_debt="<<pace.peak<<" inflight="<<m.deepest<<std::endl;
            }
            {
                auto label=std::getenv("LAN_STORE_LABEL");
                printStore(label?label:"final",room,seat);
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
