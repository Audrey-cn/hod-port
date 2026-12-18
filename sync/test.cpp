#include "state.hpp"
#include <string_view>

namespace {
using namespace sync20;
using namespace std::literals;
void check(bool ok,std::string_view why){
    if(!ok)throw std::runtime_error(std::string(why));
}
void rewriteCrc(Bytes& b){
    b.resize(b.size()-trailer);
    put32(b,crc(b));
}
void protocolTests(){
    Session s{1,2,500};
    Inbox inbox(s);
    constexpr Mask left=64,right=128;
    auto packet=[&](Tick t,std::initializer_list<Mask> masks){return encode(s,t,masks);};
    auto expect=[&](const Bytes& bytes,Result result){
        check(inbox.receive(bytes)==result,"unexpected receiver decision");
    };
    auto data=packet(1,{left,right,1});
    for(size_t n=0;n<data.size();++n)
        check(inbox.receive(View(data).first(n))==Result::malformed,"truncated packet");
    expect(Bytes(maxPacket+1),Result::malformed);
    for(auto [index,value]:{std::pair{0,0},{2,2},{3,0},{3,13},{17,32},{17,192},{16,3},{16,128}}){
        auto invalid=data;
        invalid[index]=uint8_t(value);
        rewriteCrc(invalid);
        expect(invalid,Result::malformed);
    }
    for(uint32_t t:{0u,499u,0xffffffffu}){
        auto bad=data;
        bad.resize(12);
        put32(bad,t);
        bad.insert(bad.end(),data.begin()+16,data.end());
        rewriteCrc(bad);
        expect(bad,Result::malformed);
    }
    for(size_t pos:{4,8}){
        auto bad=data;bad[pos]^=1;rewriteCrc(bad);
        expect(bad,Result::foreign);
    }
    auto broken=data;broken[17]^=1;
    expect(broken,Result::damaged);
    expect(packet(128,{left,right}),Result::ahead);
    expect(packet(128,{left}),Result::accepted);
    expect(packet(2,{right,1}),Result::accepted);
    expect(packet(2,{right,1}),Result::duplicate);
    expect(packet(1,{left,left,1}),Result::conflict);
    check(!inbox.ready()&&inbox.expected()==1,"partial conflicting insert");
    expect(data,Result::accepted);
    check(inbox.take()==left,"tick 1");
    expect(packet(1,{right,right,1,2}),Result::accepted);
    check(inbox.take()==right&&inbox.take()==1&&inbox.take()==2,"overlap tail");
    expect(data,Result::stale);
    for(Tick i=5;i<=500;++i){
        if(i!=128)expect(packet(i,{left}),Result::accepted);
        check(inbox.take()==left,"slot wraparound");
    }
    check(!inbox.ready(),"window exhaustion");
    bool refused=false;
    try{(void)inbox.take();}catch(const std::logic_error&){refused=true;}
    check(refused,"missing frame consumed");
    std::cout<<"packet_bounds=ok stale=ok overlap=ok wrap=ok corruption=ok conflict=atomic\n";
}

struct Assets {
    bool hard=false;
    Bytes set=ch1::asset(hard?"stage00_00_set_hard.dat":"stage00_00_set.dat"),hit=ch1::asset("stage00_00_hit.hit2");
    Replica start() const {return {Play(set,hit,hard),0,{}};}
    Session session(Tick ticks) const {
        return {0xc1200001u,crc(set)^std::rotl(crc(hit),13),ticks};
    }
};

struct Stats {
    unsigned sent=0,lost=0,corrupt=0,duplicate=0,reordered=0,resend=0,stalls=0,peak=0,repairs=0;
};
struct Delivery {Tick due;Bytes packet;};

// Deterministic virtual rounds. The sender is told only the contiguous frontier.
// Dropped bytes are not put in the delivery queue. Resend encodes a fresh batch.
class Channel {
    Session session;
    std::span<const Mask> source;
    Tick sent=0,round=0,withoutProgress=0,retries=0;
    bool disturbed,drift,blackout;
    std::vector<Delivery> pending;
    void send(Tick first,Tick count,bool retry){
        std::array<Mask,maxBatch> masks{};
        for(Tick k=0;k<count;++k){
            Tick t=first+k;
            masks[k]=source[t-1];
            // A validly encoded, wrong command. CRC alone cannot detect this.
            if(drift&&(t==110||t==session.ticks))masks[k]=Mask(masks[k]&~(t==110?1u:1024u));
        }
        auto data=encode(session,first,std::span(masks).first(count));
        auto seq=++stats.sent;
        if(blackout||(disturbed&&!retry&&seq%7==1)){++stats.lost;return;}
        if(disturbed&&!retry&&seq%17==0)data[header+1]^=1;
        Tick delay=disturbed&&!retry?(seq*5)%8:0;
        pending.push_back({round+delay,data});
        if(disturbed&&!retry&&seq%9==0)pending.push_back({round+delay+2,data});
        check(pending.size()<=64,"delivery queue limit exceeded");
    }
public:
    Stats stats{};
    Channel(Session s,std::span<const Mask> masks,bool faults,bool mismatch=false,bool outage=false):
        session(s),source(masks),disturbed(faults),drift(mismatch),blackout(outage){
        check(source.size()==s.ticks,"source and session lengths differ");
    }
    bool poll(Inbox& inbox){
        ++round;
        Tick next=inbox.expected();
        Tick ahead=sent-(next-1);
        if(sent<session.ticks&&ahead<window){
            Tick n=std::min({session.ticks-sent,window-ahead,disturbed?1u+(round*7)%maxBatch:1u});
            send(sent+1,n,false);
            sent+=n;
        }
        if(withoutProgress>=8){
            if(retries>=4)return false;
            ++retries;++stats.resend;
            send(next,std::min(maxBatch,sent-next+1),true);
            withoutProgress=0;
        }
        std::erase_if(pending,[&](auto& d){
            if(d.due>round)return false;
            auto result=inbox.receive(d.packet);
            if(result==Result::duplicate||result==Result::stale)++stats.duplicate;
            else if(result==Result::damaged)++stats.corrupt;
            else if(result==Result::accepted){
                if(get32(d.packet,12)>next)++stats.reordered;
            }else throw std::runtime_error("unexpected datagram status");
            return true;
        });
        if(!inbox.ready()){++stats.stalls;++withoutProgress;}
        else {withoutProgress=0;retries=0;}
        return true;
    }
};

void boundaryTests(const Assets& assets,std::span<const Mask> tape){
    Session s=assets.session(Tick(tape.size()));
    Inbox blocked(s);Channel outage(s,tape,true,false,true);
    int rounds=0;
    while(outage.poll(blocked))check(++rounds<100,"unbounded retries");
    check(blocked.expected()==1&&!blocked.ready()&&outage.stats.resend==4,"gap must halt, not invent input");
    Replica a=assets.start(),b=assets.start();
    Recovery local(b);
    std::vector<Record> records;
    for(Tick i=0;i<checkpointInterval;++i){
        Mask m=tape[i];
        auto digest=a.apply(m);
        records.push_back({i+1,m,digest,a.chain.value});
        b.apply(m,i+1==110);
    }
    check(a.chain.value!=b.chain.value,"fault injection did not diverge");
    auto original=b.chain.value;
    auto truncated=std::span(records).first(records.size()-1);
    check(!local.repair(b,truncated),"accepted incomplete history");
    auto invalid=records;
    invalid.back().state^=1;
    check(!local.repair(b,invalid),"accepted bad state");
    invalid=records;invalid[7].tick=6;
    check(!local.repair(b,invalid),"accepted non-contiguous history");
    check(b.chain.value==original,"partial rollback committed");
    check(local.repair(b,records)&&b.chain.value==a.chain.value,"last recoverable tick");
    Mask m=tape[checkpointInterval];
    auto digest=a.apply(m);b.apply(m);
    records.push_back({checkpointInterval+1,m,digest,a.chain.value});
    check(!local.repair(b,records),"accepted expired history");
    std::cout<<"blackout=halt retries="<<outage.stats.resend<<" rollback="<<checkpointInterval
             <<" expired=halt bad_history=halt incomplete=halt\n";
}

uint64_t run(const Assets& assets,std::span<const Mask> tape,bool disturbed,bool drift){
    Session session=assets.session(Tick(tape.size()));
    auto a=assets.start(),b=assets.start();
    Inbox inbox(session);
    Channel channel(session,tape,disturbed,drift);
    auto& stats=channel.stats;
    Recovery recovery(b);
    std::vector<Record> history;
    history.reserve(checkpointInterval);
    Tick rounds=0;
    constexpr Tick budgets[]={3,1,8,2,12,5,1,9};
    int hits=0,collapses=0;
    while(a.tick()<session.ticks){
        check(++rounds<=session.ticks*16,"round limit");
        check(channel.poll(inbox),"retry limit");
        Tick budget=disturbed?budgets[rounds%std::size(budgets)]:1u;
        Tick batch=0;
        while(batch<budget&&inbox.ready()){
            Tick t=inbox.expected();
            check(a.tick()+1==t&&b.tick()+1==t,"lockstep frontier");
            Mask authoritative=tape[t-1],received=inbox.take();
            int bossHP=a.play.boss.hp;
            auto phase=a.play.boss.phase();
            auto state=a.apply(authoritative);
            auto actual=b.apply(received,drift&&t==167);
            check(a.tick()==t&&b.tick()==t,"missing step");
            if(a.play.boss.hp!=bossHP)++hits;
            if(phase!=a.play.boss.phase()&&a.play.boss.phase()==boss20::Boss::Phase::Falling)++collapses;
            history.push_back({t,authoritative,state,a.chain.value});
            if(received!=authoritative||state!=actual||a.chain.value!=b.chain.value){
                check(drift&&(t==110||t==167||t==session.ticks)&&state!=actual,"unplanned divergence");
                std::cout<<"divergence="<<t<<" cause="<<(received==authoritative?"edge":"mask")
                         <<" restore="<<recovery.at()<<" replay="<<history.size()<<'\n';
                check(recovery.repair(b,history),"unrecoverable state");
                ++stats.repairs;
            }
            check(a.tick()==b.tick()&&a.chain.value==b.chain.value,"unconfirmed tick");
            if(t%checkpointInterval==0){recovery.checkpoint(b);history.clear();}
            ++batch;
        }
        stats.peak=std::max(stats.peak,batch);
    }
    check(a.play.cleared&&b.play.cleared&&a.play.boss.defeated()&&b.play.boss.defeated()&&
          a.play.bag.mask()==b.play.bag.mask()&&a.play.hp==b.play.hp&&hits==120&&collapses==4,
          "completion mismatch");
    check(stats.repairs==(drift?3u:0u),"missed recovery");
    if(disturbed)check(stats.lost&&stats.corrupt&&stats.reordered&&stats.duplicate&&stats.stalls&&
                       stats.resend&&stats.peak>1,"channel coverage");
    std::cout<<(drift?"repaired":disturbed?"impaired":"single")
             <<" ticks="<<a.tick()<<" packets="<<stats.sent<<" lost="<<stats.lost
             <<" bad_crc="<<stats.corrupt<<" ahead="<<stats.reordered<<" duplicate_or_stale="<<stats.duplicate
             <<" gaps="<<stats.stalls<<" resend="<<stats.resend<<" max_batch="<<stats.peak
             <<" repairs="<<stats.repairs<<" hits="<<hits<<" collapses="<<collapses
             <<" hp="<<a.play.hp<<" cleared=2/2 digest="<<std::hex<<a.chain.value<<std::dec<<'\n';
    return a.chain.value;
}
}
int main() try{
    protocolTests();
    for(bool hard : {false,true}){
    std::ifstream input(hard?"../route/hard_clear.rle":"../route/clear.rle");
    check(bool(input),"missing route/clear.rle");
    auto raw=ch1::read(input);
    check(raw.size()==(hard?10086:10099),"bad reference route length");
    std::vector<Mask> tape(raw.begin(),raw.end());
    Assets assets{hard};
    boundaryTests(assets,tape);
    auto expected=run(assets,tape,false,false);
    check(run(assets,tape,true,false)==expected,"batch mismatch");
    check(run(assets,tape,true,true)==expected,"recovery mismatch");
    std::cout<<"offline single-player replicas: PASS\n";
    }
    return 0;
}catch(const std::exception& e){
    std::cerr<<"sync failed: "<<e.what()<<'\n';
    return 1;
}
