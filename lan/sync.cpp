// Independent-process sync and wait measurement harness. Uses the production
// Room API; no world/health/position writes. One sample is taken per 60 Hz
// display clock, up to three queued samples are advanced per display frame.
#include "pace.hpp"
#include "../campaign/scene.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <thread>
#include <vector>
using namespace lan24;
using namespace std::chrono_literals;
using Clock=std::chrono::steady_clock;
namespace {
uint64_t usBetween(Clock::time_point a,Clock::time_point b){
    return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(b-a).count());
}
uint32_t pct(std::vector<uint32_t> v,double p){
    if(v.empty())return 0;
    std::sort(v.begin(),v.end());
    size_t n=size_t(std::ceil(p*v.size()));
    return v[n?std::min(n-1,v.size()-1):0];
}
unsigned schedule(int seat,int idx,unsigned& edge,bool late){
    // press at p1, release at p1+1, press again at p2=p1+40. Soma's attack is
    // 29 logic ticks, so an uncoalesced pair produces exactly two swings.
    int p1=40+seat*3,p2=p1+40;
    bool hit=idx==p1||idx==p2;
    if(late){
        int l1=800+seat*3,l2=l1+40;
        hit=hit||idx==l1||idx==l2;
    }
    unsigned down=hit?native19::Strike:0u;
    edge=hit?native19::Strike:0u;
    return down;
}
}
int main(int argc,char** argv)try{
    if(argc<7)return 1;
    int seat=std::atoi(argv[1]),port=std::atoi(argv[2]),target=std::atoi(argv[3]);
    int stallMs=std::atoi(argv[4]),stallSeat=std::atoi(argv[5]);
    int stallAt=std::atoi(argv[6]);
    bool late=std::getenv("SYNC_LATE")!=nullptr;
    bool tickTrace=std::getenv("SYNC_TICK_TRACE")!=nullptr;
    // R4 display-budgeted catch-up: always allow the verified 6-sample
    // catch-up, and up to 12 when the extra steps fit inside 8 ms of this
    // display frame. Still exactly one logical sample per simulation tick.
    int burstCap=12;
    if(const char* v=std::getenv("SYNC_BURST"))burstCap=std::max(1,std::atoi(v));
    constexpr uint64_t burstBudgetUs=8000;
    std::array<int,6> seatHz{};seatHz.fill(60);
    int skewSeat=-1,skewAt=-1,skewMs=0;
    if(const char* v=std::getenv("SYNC_HZ")){
        std::string list(v);size_t pos=0;int i=0;
        while(i<6){
            size_t comma=list.find(',',pos);
            std::string part=list.substr(pos,comma==std::string::npos?std::string::npos:comma-pos);
            if(!part.empty())seatHz[i]=std::max(1,std::atoi(part.c_str()));
            if(comma==std::string::npos){if(i==0)seatHz.fill(seatHz[0]);break;}
            pos=comma+1;++i;
        }
    }
    if(const char* v=std::getenv("SYNC_SKEW_SEAT"))skewSeat=std::atoi(v);
    if(const char* v=std::getenv("SYNC_SKEW_AT"))skewAt=std::atoi(v);
    if(const char* v=std::getenv("SYNC_SKEW_MS"))skewMs=std::atoi(v);
    Config cfg;
    cfg.host=seat==0;cfg.players=6;cfg.ip=cfg.peerIp="127.0.0.1";cfg.stage=3;
    cfg.code="476219";cfg.port=uint16_t(port);cfg.trace=true;
    Room room;
    if(!room.start(cfg))throw std::runtime_error("start");
    auto next=Clock::now(),begin=next,limit=next+60s;
    bool ready=false,stalled=false,skewed=false;int announced=0,issued=0;
    Pace pace;std::deque<Clock::time_point> sampled;
    std::vector<Clock::time_point> sampleGenerated;
    std::vector<uint32_t> tickGapUs,sampleAgeUs,applyAgeUs;
    std::vector<Clock::time_point> tickTimes;
    int maxDebt=0;
    Clock::time_point maxDebtAt{},clearedAfterPeak{};
    uint64_t blockedTotalUs=0,maxBlockedWindowUs=0;
    Clock::time_point blockedStart{};
    bool blocked=false;
    uint64_t overloadUs=0;uint32_t overloadEvents=0,overloadFrames=0;
    Clock::time_point overloadStart{};
    bool overloadActive=false;
    while(Clock::now()<limit){
        auto st=room.state();
        if(st==State::Failed||st==State::Closed){
            auto m=room.timing();
            std::cout<<"aborted seat="<<seat<<" state="<<int(st)<<" tick="<<(room.game()?room.game()->world.ticks:0)
                     <<" reason="<<room.reason()<<" turns="<<m.turns<<std::endl;
            return 0;
        }
        if(cfg.host&&room.connected()>announced){
            announced=room.connected();std::cout<<"joined "<<announced<<std::endl;
        }
        if(st==State::Loading){
            std::string k=world22::worlds[3].key;
            if(!room.load(ch1::asset((k+"_set.dat").c_str()),ch1::asset((k+"_hit.hit2").c_str())))
                throw std::runtime_error("load");
        }
        if(st!=State::Playing){std::this_thread::sleep_for(1ms);continue;}
        if(!ready){next=begin=Clock::now();ready=true;}
        // Explicit bounded backpressure: when Pace reaches capacity, enter
        // overload hold and stop generating samples until the backlog drains
        // completely; no edge, sample or simulation tick is dropped. Holding
        // to empty lets the queued samples catch up at the display burst rate
        // instead of leaving a permanent full-queue latency offset.
        if(room.slot()>=0&&pace.full()&&!overloadActive){
            overloadActive=true;++overloadEvents;overloadStart=Clock::now();
        }
        if(overloadActive&&pace.samples.empty()){
            overloadUs+=usBetween(overloadStart,Clock::now());overloadActive=false;
        }
        auto sampleOne=[&]{
            if(stallMs>0&&!stalled&&issued==stallAt&&room.slot()==stallSeat){
                stalled=true;
                std::this_thread::sleep_for(std::chrono::milliseconds(stallMs));
            }
            if(skewMs>0&&!skewed&&issued==skewAt&&room.slot()==skewSeat){
                skewed=true;
                std::this_thread::sleep_for(std::chrono::milliseconds(skewMs));
            }
            unsigned edge=0;
            unsigned down=schedule(room.slot(),issued,edge,late);
            if(!pace.push(native19::unpack(down,edge)))throw std::runtime_error("pace rejected");
            auto now=Clock::now();
            sampleGenerated.push_back(now);
            ++issued;
            sampled.push_back(now);
        };
        if(!overloadActive&&pace.canSample(room)) sampleOne();
        else if(pace.full()||overloadActive) ++overloadFrames;
        auto frameStart=Clock::now();
        uint64_t awaitSpentUs=0;
        for(int burst=0;burst<burstCap&&!pace.samples.empty();++burst){
            if(burst>=6&&usBetween(frameStart,Clock::now())>=burstBudgetUs)break;
            auto before=pace.samples.size();
            auto t0=Clock::now();
            bool advanced=false;
            for(int attempt=0;attempt<2;++attempt){
                if(pace.advance(room)){advanced=true;break;}
                auto elapsed=usBetween(frameStart,Clock::now());
                if(attempt==0&&awaitSpentUs<2500&&elapsed<burstBudgetUs&&!overloadActive&&pace.samples.size()>=3&&pace.samples.size()<=32){
                    auto budget=std::min<uint64_t>({1500,burstBudgetUs-elapsed,2500-awaitSpentUs});
                    auto w0=Clock::now();
                    bool ready=room.awaitInput(uint32_t(budget));
                    awaitSpentUs+=usBetween(w0,Clock::now());
                    if(ready)continue;
                }
                break;
            }
            if(!advanced){
                // The first queued sample was not consumed. Its edge is kept
                // once; retry happens on the next display slot.
                if(!blocked){blocked=true;blockedStart=t0;}
                break;
            }
            auto t1=Clock::now();
            if(before!=pace.samples.size()){
                auto s=sampled.front();sampled.pop_front();
                sampleAgeUs.push_back(uint32_t(usBetween(s,t1)));
            }
            int tick=room.game()->world.ticks;
            if(tick>=3&&size_t(tick-3)<sampleGenerated.size())
                applyAgeUs.push_back(uint32_t(usBetween(sampleGenerated[size_t(tick-3)],t1)));
            if(tickTrace)std::cout<<"TRACE seat="<<seat<<" tick="<<tick<<" t_ms="<<(usBetween(begin,t1)/1000)
                                   <<" pace="<<pace.samples.size()<<" burst="<<burst<<std::endl;
            if(!tickTimes.empty())tickGapUs.push_back(uint32_t(usBetween(tickTimes.back(),t1)));
            tickTimes.push_back(t1);
            if(pace.peak>maxDebt)maxDebt=pace.peak;
            if(maxDebt>0&&int(pace.samples.size())>=maxDebt){maxDebtAt=t1;clearedAfterPeak={};}
            if(pace.samples.empty()&&maxDebtAt!=Clock::time_point{}&&clearedAfterPeak==Clock::time_point{})
                clearedAfterPeak=t1;
            if(tick<target&&!overloadActive&&pace.adaptive&&pace.samples.empty()){
                // Adaptive mode keeps one freshly sampled lookahead so the
                // next canonical turn request is scheduled in this same
                // display frame (normal/burst behavior unchanged).
                sampleOne();
            }
            if(tick==target){
                auto elapsed=std::chrono::duration<double>(t1-begin).count();
                auto m=room.timing();
                uint64_t slowest60=0;
                for(size_t i=60;i<tickTimes.size();++i)
                    slowest60=std::max(slowest60,usBetween(tickTimes[i-60],tickTimes[i]));
                double drainMs=clearedAfterPeak==Clock::time_point{}?0.0:
                    std::chrono::duration<double,std::milli>(clearedAfterPeak-maxDebtAt).count();
                std::vector<uint32_t> ages=sampleAgeUs;
                uint32_t maxAge=ages.empty()?0:*std::max_element(ages.begin(),ages.end());
                std::ostringstream sw;
                for(int i=0;i<6;++i)sw<<(i?",":"")<<room.game()->player(i).swing;
                std::cout<<"result seat="<<room.slot()
                         <<" ticks="<<tick<<" digest="<<std::hex<<room.game()->digest()<<std::dec
                         <<" swings="<<sw.str()<<" seconds="<<elapsed
                         <<" speed="<<(target-1)/(60*elapsed)
                         <<" gaps="<<m.starved<<" empty_us="<<m.emptyUs
                         <<" max_gap_us="<<m.longestGap<<" turns="<<m.turns
                         <<" sim_us="<<m.physicsUs<<" max_sim_us="<<m.slowestUpdate
                         <<" net_us="<<m.networkUs<<" max_turn_us="<<m.slowestTurn
                         <<" peak_debt="<<pace.peak<<" max_seen_debt="<<maxDebt
                         <<" p99_tick_us="<<pct(tickGapUs,0.99)
                         <<" max_tick_us="<<(tickGapUs.empty()?0:*std::max_element(tickGapUs.begin(),tickGapUs.end()))
                         <<" slowest60_us="<<slowest60
                         <<" sample_age_p99_ms="<<(pct(ages,0.99)/1000)
                         <<" max_sample_age_ms="<<(maxAge/1000)
                         <<" apply_age_p99_ms="<<(pct(applyAgeUs,0.99)/1000)
                         <<" max_apply_age_ms="<<(applyAgeUs.empty()?0:*std::max_element(applyAgeUs.begin(),applyAgeUs.end())/1000)
                         <<" drain_after_peak_ms="<<drainMs
                         <<" blocked_total_ms="<<(blockedTotalUs/1000)
                         <<" max_blocked_ms="<<(maxBlockedWindowUs/1000)
                         <<" overload_events="<<overloadEvents
                         <<" overload_frames="<<overloadFrames
                         <<" overload_ms="<<((overloadUs+(overloadActive?uint64_t(usBetween(overloadStart,Clock::now())):0))/1000)
                         <<" rejected="<<pace.rejected<<" pace_cap="<<Pace::capacity
                         <<" adaptive="<<int(pace.adaptive)<<" adaptive_holds="<<pace.adaptive_holds
                         <<std::endl;
                std::vector<uint32_t> wake,write,rd,wait,sim;
                std::array<std::vector<uint32_t>,6> arrive,seatRead;
                int local=room.slot();
                for(const auto& row:m.trace){
                    if(row.seat==local){
                        if(row.stage==TraceWake)wake.push_back(row.us);
                        else if(row.stage==TraceWrite)write.push_back(row.us);
                        else if(row.stage==TraceRead)rd.push_back(row.us);
                        else if(row.stage==TraceWait)wait.push_back(row.us);
                        else if(row.stage==TraceSim)sim.push_back(row.us);
                    }
                    if(row.stage==TraceArrive&&row.seat>=1&&row.seat<6)arrive[row.seat].push_back(row.us);
                    if(row.stage==TraceRead&&row.seat>=1&&row.seat<6)seatRead[row.seat].push_back(row.us);
                }
                auto mmax=[](const std::vector<uint32_t>& v){return v.empty()?0:*std::max_element(v.begin(),v.end());};
                std::cout<<"stages seat="<<local
                         <<" wake_us="<<m.wakeUs<<" wake_max="<<m.slowestWake<<" wake_p99="<<pct(wake,0.99)
                         <<" write_us="<<m.writeUs<<" write_max="<<m.slowestWrite<<" write_p99="<<pct(write,0.99)
                         <<" read_us="<<m.readUs<<" read_max="<<m.slowestRead<<" read_p99="<<pct(rd,0.99)
                         <<" wait_us="<<m.networkUs<<" wait_max="<<m.slowestTurn<<" wait_p99="<<pct(wait,0.99)
                         <<" sim_p99="<<pct(sim,0.99)<<" sim_max="<<mmax(sim);
                for(int i=1;i<6;++i){
                    const auto& s=m.seats[i];
                    if(!s.turns)continue;
                    std::cout<<" s"<<i<<"_arrive_avg="<<(s.arriveUs/s.turns)
                             <<" s"<<i<<"_arrive_max="<<s.slowestArrive
                             <<" s"<<i<<"_arrive_p99="<<pct(arrive[i],0.99)
                             <<" s"<<i<<"_read_max="<<s.slowestRead;
                }
                std::cout<<std::endl;
                std::this_thread::sleep_for(200ms);
                return 0;
            }
        }
        auto end=Clock::now();
        if(pace.samples.empty()){
            if(blocked){
                auto dt=usBetween(blockedStart,end);
                blockedTotalUs+=dt;maxBlockedWindowUs=std::max(maxBlockedWindowUs,dt);
                blocked=false;
            }
        }
        int hz=seatHz[room.slot()];
        next+=hz==60?16666667ns:std::chrono::nanoseconds(1000000000LL/hz);
        std::this_thread::sleep_until(next);
    }
    return 2;
}catch(const std::exception& e){
    std::cerr<<"sync error seat="<<(argc>2?argv[1]:"?")<<" "<<e.what()<<std::endl;return 3;
}
