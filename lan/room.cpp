#include "room.hpp"
#include "../session/native.hpp"
#include "../session/wire.hpp"
#include "settlement.hpp"
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <thread>

namespace lan24 {
namespace {
using namespace p22::net;
using namespace std::chrono_literals;
using sync20::get32;
using sync20::put32;
using Clock=std::chrono::steady_clock;
using Deadline=Clock::time_point;
using native19::Input;
constexpr uint32_t revision=0x1b0003; // R5: changed boss decisions and party interruptions.
constexpr int delay=2;
constexpr auto ioTimeout=6s,loadTimeout=30s;
struct Failure {std::string text; State state=State::Failed;};
struct Cancelled {};
void check(bool ok,const char* message){if(!ok)throw Failure{message};}
void putHash(Bytes& b,uint64_t v){put32(b,v>>32);put32(b,v);}
struct Fd {
    int n=-1;
    Fd()=default;
    explicit Fd(int fd):n(fd){}
    Fd(const Fd&)=delete;
    Fd& operator=(const Fd&)=delete;
    Fd(Fd&& f)noexcept:n(std::exchange(f.n,-1)){}
    Fd& operator=(Fd&& f)noexcept{
        if(this!=&f){
            if(n>=0)close(n);
            n=std::exchange(f.n,-1);
        }
        return *this;
    }
    ~Fd(){if(n>=0)close(n);}
    void configure(){
        check(n>=0&&fcntl(n,F_SETFL,O_NONBLOCK)==0&&fcntl(n,F_SETFD,FD_CLOEXEC)==0,"无法创建局域网套接字");
        int yes=1;
        check(!setsockopt(n,IPPROTO_TCP,TCP_NODELAY,&yes,sizeof(yes)),"不支持低延迟连接");
#ifdef SO_NOSIGPIPE
        check(!setsockopt(n,SOL_SOCKET,SO_NOSIGPIPE,&yes,sizeof(yes)),"无法配置局域网连接");
#endif
    }
};
bool local(in_addr ip){
    auto a=ntohl(ip.s_addr);
    return a>>24==10||a>>20==0xac1||a>>16==0xc0a8||a>>16==0xa9fe||a==0x7f000001;
}
in_addr parse(const std::string& ip){
    in_addr a{};
    check(ip.find('\0')==std::string::npos&&inet_pton(AF_INET,ip.c_str(),&a)==1&&local(a),"请输入局域网 IPv4 地址");
    return a;
}
// The cancellation pipe stays open through worker.join(). No descriptor
// belonging to the network worker is closed or reused by the game thread.
void waitFor(int fd,int cancel,short events,Deadline deadline){
    for(;;){
        auto remaining=std::chrono::ceil<std::chrono::milliseconds>(deadline-Clock::now()).count();
        check(remaining>0,"等待局域网连接超时");
        pollfd p[]={{cancel,POLLIN,0},{fd,events,0}};
        int rc=poll(p,2,int(remaining));
        if(rc<0&&errno==EINTR)continue;
        check(rc>=0,"局域网连接中断");
        if(p[0].revents)throw Cancelled{};
        if(p[1].revents)return;
    }
}
void transfer(int fd,int cancel,bool sendData,uint8_t* bytes,size_t length,Deadline deadline){
    while(length){
        // Nonblocking fast path avoids two redundant polls on a queued packet.
        if(Clock::now()>=deadline)throw Failure{"等待局域网连接超时"};
#ifdef MSG_NOSIGNAL
        constexpr int flags=MSG_NOSIGNAL;
#else
        constexpr int flags=0;
#endif
#ifdef LAN24_FRAGMENT
        // Stress exact-length reads and writes using deliberately tiny chunks.
        size_t request=std::min<size_t>(length,3);
#else
        size_t request=length;
#endif
        auto n=sendData?send(fd,bytes,request,flags):recv(fd,bytes,request,0);
        if(n<0&&errno==EINTR)continue;
        if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK)){
            waitFor(fd,cancel,sendData?POLLOUT:POLLIN,deadline);
            continue;
        }
        if(n<=0)throw Failure{"对方已离开房间",State::Closed};
        bytes+=n;length-=size_t(n);
    }
}
enum Kind:uint8_t {Hello=1,Invite,Reject,Ready,Keys,Victory,Loss,Receipt,Lobby,Commit,Resume,ResumeAccept,ResumeReject};
// R4 reconnect proof: code(6) revision(4) session(4) seat(1) state(1) stage(4)
// hard(1) ticks(4) digest(8) members(1) claimed(1) awards(24) = 59 bytes.
// Six canonical profiles use 568 bytes. Ready adds an eight-byte digest.
constexpr size_t maxPayload=28+90*maxPlayers+8;
struct Packet {uint8_t kind=0;Bytes body;};
constexpr size_t proofSize=59;
Bytes encodeRecovery(const SettlementRecord& r,const std::string& code){
    check(code.size()==6,"房间码无效");
    Bytes b;b.reserve(8+proofSize);
    b.insert(b.end(),code.begin(),code.end());
    put32(b,revision);put32(b,r.session);
    b.push_back(uint8_t(r.seat));b.push_back(uint8_t(r.state));
    put32(b,uint32_t(r.stage));b.push_back(uint8_t(r.hard));
    put32(b,r.ticks);putHash(b,r.digest);
    b.push_back(uint8_t(r.members));b.push_back(uint8_t(r.claimed));
    for(int i=0;i<6;++i)put32(b,uint32_t(int32_t(r.awards[i])));
    return b;
}
bool decodeRecovery(const Packet& p,const std::string& code,SettlementRecord& out,std::string& reason){
    if(p.kind!=Resume&&p.kind!=ResumeAccept){reason="重连消息类型无效";return false;}
    if(p.body.size()!=proofSize){reason="重连消息长度无效";return false;}
    View v(p.body);
    if(!std::equal(code.begin(),code.end(),p.body.begin())){reason="房间码不匹配";return false;}
    if(get32(v,6)!=revision){reason="协议版本不匹配";return false;}
    SettlementRecord r;
    r.session=get32(v,10);
    r.seat=int(p.body[14]);r.state=SettlementRecord::State(p.body[15]);
    r.stage=int(get32(v,16));r.hard=p.body[20]!=0;
    r.ticks=get32(v,21);
    r.digest=(uint64_t(get32(v,25))<<32)|get32(v,29);
    r.members=int(p.body[33]);r.claimed=p.body[34];
    for(int i=0;i<6;++i)r.awards[i]=int(int32_t(get32(v,size_t(35+4*i))));
    if(!r.session){reason="会话无效";return false;}
    if(r.seat<0||r.seat>=maxPlayers||r.members<2||r.members>maxPlayers||r.claimed>=64u||
       r.stage<0||r.stage>=int(std::size(world22::worlds))||
       (unsigned(r.state)>SettlementRecord::Applied)){reason="重连记录字段无效";return false;}
    for(int i=0;i<6;++i)if(r.awards[i]<-1)return false;
    out=r;return true;
}

struct Link {
    int fd,cancel;
    void write(uint8_t kind,View payload,Deadline end)const {
        Bytes out{'L','N',1,kind};
        check(payload.size()<=maxPayload,"发送数据过长");
        put32(out,payload.size());out.insert(out.end(),payload.begin(),payload.end());
        transfer(fd,cancel,true,out.data(),out.size(),end);
    }
    Packet read(Deadline end)const {
        std::array<uint8_t,8> h{};
        transfer(fd,cancel,false,h.data(),h.size(),end);
        check(h[0]=='L'&&h[1]=='N'&&h[2]==1,"对方协议版本不匹配");
        auto n=get32(h,4);check(n<=maxPayload&&(h[3]!=Hello||n==124),"收到无效数据长度");
        Packet p{h[3],Bytes(n)};
        transfer(fd,cancel,false,p.body.data(),n,end);return p;
    }
    void compare(uint8_t kind,View localData,Deadline end,const char* error)const{
        write(kind,localData,end);
        auto other=read(end);
        check(other.kind==kind&&std::ranges::equal(other.body,localData),error);
    }
};
struct Turn {
    uint32_t index=0;
    uint64_t proof=0;
    Input keys{};
    Kind kind=Keys;
    Deadline sampled{};
    Bytes bytes(uint32_t id)const{
        Bytes body;body.reserve(24);
        put32(body,id);put32(body,index);putHash(body,proof);
        put32(body,keys.down);put32(body,keys.pressed);
        return body;
    }
};
unsigned sanitize(unsigned mask){
    mask&=8147u;  // no pause, reset or menu commands online
    if((mask&192)==192)mask&=~192u;
    if((mask&768)==768)mask&=~768u;
    return mask;
}
// Keep one peer-to-peer, full-duplex link in a two-player game. For a
// larger group the host gathers all clients' samples and broadcasts one
// canonical frame. A socket owns exactly one seat; clients cannot submit
// another player's keys. Every process simulates all players locally.
using Batch=std::array<Input,maxPlayers>;
uint64_t usecs(Deadline a,Deadline b){
    return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(b-a).count());
}
struct LinkStat {
    uint32_t writeUs=0,readUs=0;
    std::array<uint32_t,maxPlayers> arriveUs{};
    std::array<uint32_t,maxPlayers> seatReadUs{};
    std::array<uint8_t,maxPlayers> present{};
};
struct Delivered {
    uint32_t queuedUs=0,writeUs=0,readUs=0,waitUs=0,turn=0;
    uint8_t localSeat=0;
    bool hostSeats=false;
    LinkStat stat{};
};
struct Group {
    std::vector<Link> links;
    int slot;
    int count;
    // Parallel nonblocking write to every link. One slow/blocked seat cannot
    // delay bytes destined for the remaining seats; the call still completes
    // only after every link has accepted the complete frame.
    void broadcast(Kind kind,View bytes,Deadline end)const{
        if(links.empty())return;
        Bytes out{'L','N',1,uint8_t(kind)};
        check(bytes.size()<=maxPayload,"发送数据过长");
        put32(out,uint32_t(bytes.size()));
        out.insert(out.end(),bytes.begin(),bytes.end());
#ifdef MSG_NOSIGNAL
        constexpr int flags=MSG_NOSIGNAL;
#else
        constexpr int flags=0;
#endif
        std::vector<size_t> pending(links.size()), offset(links.size(),0);
        for(size_t i=0;i<pending.size();++i)pending[i]=i;
        while(!pending.empty()){
            std::array<pollfd,maxPlayers+1> wait{};
            wait[0]={links.front().cancel,POLLIN,0};
            for(size_t j=0;j<pending.size();++j)wait[j+1]={links[pending[j]].fd,POLLOUT,0};
            auto remaining=std::chrono::ceil<std::chrono::milliseconds>(end-Clock::now()).count();
            check(remaining>0,"等待局域网连接超时");
            int rc=poll(wait.data(),int(pending.size()+1),int(remaining));
            if(rc<0&&errno==EINTR)continue;
            check(rc>=0,"局域网连接中断");
            if(wait[0].revents)throw Cancelled{};
            std::vector<size_t> keep;
            keep.reserve(pending.size());
            for(size_t j=0;j<pending.size();++j){
                auto i=pending[j];
                if(!(wait[j+1].revents&(POLLOUT|POLLHUP|POLLERR))){keep.push_back(i);continue;}
                auto fd=links[i].fd;
                auto& at=offset[i];
                while(at<out.size()){
                    auto n=send(fd,out.data()+at,out.size()-at,flags);
                    if(n<0&&errno==EINTR)continue;
                    if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK))break;
                    if(n<=0)throw Failure{"对方已离开房间",State::Closed};
                    at+=size_t(n);
                }
                if(at<out.size())keep.push_back(i);
            }
            pending.swap(keep);
        }
    }
    // Parallel gather of one complete LN frame from every link. Preserves
    // per-seat first-byte/completion timestamps and leaves any subsequent
    // pipelined frames in the socket buffer.
    std::vector<Packet> gather(Deadline deadline,Deadline turnStart,LinkStat* stat=nullptr)const{
        std::vector<Packet> out(links.size());
        struct Part {Bytes data;uint32_t expect=0;Deadline first{};};
        std::vector<Part> parts(links.size());
        std::vector<size_t> remaining(links.size());
        for(size_t i=0;i<remaining.size();++i)remaining[i]=i;
        while(!remaining.empty()){
            std::array<pollfd,maxPlayers+1> wait{};
            wait[0]={links.front().cancel,POLLIN,0};
            for(size_t j=0;j<remaining.size();++j)wait[j+1]={links[remaining[j]].fd,POLLIN,0};
            auto ms=std::chrono::ceil<std::chrono::milliseconds>(deadline-Clock::now()).count();
            check(ms>0,"等待局域网连接超时");
            int rc=poll(wait.data(),int(remaining.size()+1),int(ms));
            if(rc<0&&errno==EINTR)continue;
            check(rc>=0,"局域网连接中断");
            if(wait[0].revents)throw Cancelled{};
            std::vector<size_t> keep;
            keep.reserve(remaining.size());
            for(size_t j=0;j<remaining.size();++j){
                auto i=remaining[j];
                auto& part=parts[i];
                if(wait[j+1].revents&(POLLIN|POLLHUP|POLLERR)){
                    auto fd=links[i].fd;
                    for(;;){
                        if(part.expect==0&&part.data.size()==8){
                            check(part.data[0]=='L'&&part.data[1]=='N'&&part.data[2]==1,"对方协议版本不匹配");
                            auto n=get32(sync20::View(part.data.data(),8),4);
                            check(n<=maxPayload&&(part.data[3]!=Hello||n==124),"收到无效数据长度");
                            part.expect=uint32_t(8+n);
                            if(n==0)break;
                            continue;
                        }
                        size_t want=part.expect?part.expect-part.data.size():8-part.data.size();
                        if(!want)break;
                        uint8_t tmp[256];
                        auto n=recv(fd,tmp,std::min(want,sizeof(tmp)),0);
                        if(n<0&&errno==EINTR)continue;
                        if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK))break;
                        if(n<0)throw Failure{"局域网连接中断"};
                        if(n==0)throw Failure{"对方已离开房间",State::Closed};
                        if(part.first==Deadline{})part.first=Clock::now();
                        part.data.insert(part.data.end(),tmp,tmp+n);
                    }
                }
                if(part.expect==0||part.data.size()<part.expect){keep.push_back(i);continue;}
                auto r1=Clock::now();
                auto r0=part.first==Deadline{}?r1:part.first;
                out[i]=Packet{part.data[3],Bytes(part.data.begin()+8,part.data.end())};
                if(stat){
                    int seat=int(i)+1;
                    stat->present[seat]=1;
                    stat->arriveUs[seat]=uint32_t(usecs(turnStart,r1));
                    stat->seatReadUs[seat]=uint32_t(usecs(r0,r1));
                    stat->readUs=std::max(stat->seatReadUs[seat],stat->readUs);
                }
            }
            remaining.swap(keep);
        }
        return out;
    }
    void barrier(Kind kind,View own,Deadline end,const char* error)const{
        if(count==2)return links.front().compare(kind,own,end,error);
        if(slot)return links.front().compare(kind,own,end,error);
        // No client receives a successful result before *all* peers
        // have submitted the matching proof. This includes Receipt and Commit.
        auto packets=gather(end,Clock::now());
        for(auto& part:packets)
            check(part.kind==kind&&std::ranges::equal(part.body,own),error);
        broadcast(kind,own,end);
    }
    Batch turn(uint32_t id,const Turn& t,Deadline sent={},LinkStat* stat=nullptr)const{
        bool posted=sent!=Deadline{};
        auto deadline=(posted?sent:Clock::now())+ioTimeout;
        auto turnStart=Clock::now();
        auto own=t.bytes(id);
        auto verify=[&](const Packet& remote,size_t size){
            check(remote.kind==Keys&&remote.body.size()==size&&
                std::equal(own.begin(),own.begin()+16,remote.body.begin()),"帧序或游戏状态不一致");
        };
        auto decode=[](View v,int offset){
            auto down=get32(v,offset),pressed=get32(v,offset+4);
            check(sanitize(down)==down&&sanitize(pressed)==pressed,"收到无效操作");
            return native19::unpack(down,pressed);
        };
        Batch frame{};
        frame[slot]=t.keys;
        if(count==2){
            auto link=links.front();
            if(!posted){
                auto w0=Clock::now();link.write(Keys,own,deadline);
                if(stat)stat->writeUs+=uint32_t(usecs(w0,Clock::now()));
            }
            auto r0=Clock::now();auto incoming=link.read(deadline);auto r1=Clock::now();
            verify(incoming,own.size());
            frame[slot^1]=decode(incoming.body,16);
            if(stat){
                int remote=slot^1;
                stat->present[remote]=1;
                stat->arriveUs[remote]=uint32_t(usecs(turnStart,r1));
                stat->seatReadUs[remote]=uint32_t(usecs(r0,r1));
                stat->readUs=std::max(stat->readUs,stat->seatReadUs[remote]);
            }
        }else if(!slot){
            own.reserve(16+8*count);
            auto packets=gather(deadline,turnStart,stat);
            for(int seat=1;seat<count;++seat){
                auto& incoming=packets[seat-1];
                verify(incoming,24);
                frame[seat]=decode(incoming.body,16);
                own.insert(own.end(),incoming.body.begin()+16,incoming.body.end());
            }
            auto w0=Clock::now();
            broadcast(Keys,own,deadline);
            if(stat)stat->writeUs+=uint32_t(usecs(w0,Clock::now()));
        }else{
            auto link=links.front();
            if(!posted){
                auto w0=Clock::now();link.write(Keys,own,deadline);
                if(stat)stat->writeUs+=uint32_t(usecs(w0,Clock::now()));
            }
            auto r0=Clock::now();auto incoming=link.read(deadline);auto r1=Clock::now();
            verify(incoming,16+8*count);
            for(int i=0;i<count;++i)frame[i]=decode(incoming.body,16+i*8);
            check(frame[slot].down==t.keys.down&&frame[slot].pressed==t.keys.pressed,"本机操作与广播不符");
            if(stat)stat->readUs=std::max(stat->readUs,uint32_t(usecs(r0,r1)));
        }
        return frame;
    }
};
}

struct Room::Impl {
    Config cfg;
    int seat=0,joined=0,target=0;
    Fd cancelRead,cancelWrite,wakeRead,wakeWrite;
    Timing profile{};
    Deadline emptySince{};
    static uint32_t elapsedUs(Deadline a){
        return uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-a).count());
    }
    std::thread thread;
    std::mutex mutex;
    std::condition_variable signal;
    State status=State::Idle;
    std::string error;
    Party party{};
    Bytes ready;
    bool assetsReady=false;
    std::deque<Turn> requests;
    std::deque<Batch> received;
    bool stopping=false;
    // P0: a transport failure during Playing is deferred until the game thread
    // has consumed every canonical batch already delivered (up to
    // lastDelivered). All seats therefore stop on the same last agreed tick
    // instead of racing state polling against one queued batch.
    bool pendingFailure=false;
    std::string pendingError;
    State pendingState=State::Failed;
    uint32_t lastDelivered=0;
    Deadline lastStep{};
    SettlementLedger ledger;
    SettlementRecord settlement;
    std::string localSlot;
    int recoveredCount=0,duplicateCount=0,rejectedCount=0;
    std::array<uint8_t,maxPlayers> seatSeen{};
    bool recoveryAppliedNow=false;

    // All fields below are confined to the game thread.
    std::unique_ptr<native19::Coop> scene;
    uint32_t scheduled=0;
    unsigned edges=0;
    std::atomic<bool> finishing{false};

    explicit Impl(Config c):cfg(std::move(c)),seat(cfg.host?0:1){
        if(cfg.ledger.empty()){
            if(const char* env=std::getenv("HOD_LEDGER"))cfg.ledger=env;
        }
    }
    ~Impl(){stop();}
    void stop(){
        if(!thread.joinable())return;
        {
            std::lock_guard lock(mutex);stopping=true;
        }
        signal.notify_one();
        uint8_t flag=1;
        while(write(cancelWrite.n,&flag,1)<0&&errno==EINTR){}
        thread.join();
    }
    void fail(Failure e){
        std::lock_guard lock(mutex);
        if(status==State::Failed||status==State::Closed)return;
        pendingFailure=true;pendingError=e.text;pendingState=e.state;
        if(status!=State::Playing||finishing.load()){
            error=e.text;status=e.state;
        }
        signal.notify_one();
    }
    void set(State s){
        std::lock_guard lock(mutex);
        if(stopping||status==State::Failed)throw Cancelled{};
        status=s;
    }
    void markSettlementCommitted(){
        std::lock_guard lock(mutex);
        if(settlement.state!=SettlementRecord::Prepared)return;
        settlement.state=SettlementRecord::Committed;
        if(!cfg.ledger.empty()){
            ledger.path=cfg.ledger;ledger.rec=settlement;ledger.commit();
        }
    }
    bool startRecover(){
        check(!cfg.ledger.empty(),"缺少结算日志");
        ledger={};ledger.path=cfg.ledger;
        check(ledger.loadAll()&&!ledger.history.empty(),"无法读取结算日志");
        // Pick the newest unresolved completion first so an unclaimed older
        // game can still be recovered after a later game has been played;
        // otherwise the newest applied completion is the idempotent target.
        int pick=-1;
        const auto& journal=ledger.history;
        for(int i=int(journal.size());i>0;--i){
            auto st=journal[size_t(i-1)].state;
            if(st==SettlementRecord::Prepared||st==SettlementRecord::Committed){pick=i-1;break;}
        }
        if(pick<0)for(int i=int(journal.size());i>0;--i){
            if(journal[size_t(i-1)].state==SettlementRecord::Applied){pick=i-1;break;}
        }
        if(pick<0)pick=int(journal.size())-1;
        settlement=journal[size_t(pick)];
        ledger.rec=settlement;
        check(settlement.state==SettlementRecord::Prepared||settlement.state==SettlementRecord::Committed||
              settlement.state==SettlementRecord::Applied,"结算日志状态无效");
        check(settlement.session&&settlement.members>=2&&settlement.members<=maxPlayers,"结算日志无效");
        check(!settlement.earned.empty()&&settlement.earned.rfind("P21/",0)==0,
              "结算日志缺少未确认结果（旧版日志）");
        if(cfg.host)check(settlement.seat==0,"结算日志房主身份不符");
        else{
            check(settlement.seat>=1&&settlement.seat<settlement.members,"结算日志席位无效");
            parse(cfg.ip);
        }
        int fds[2];
        check(!pipe(fds),"无法启动重连线程");
        cancelRead.n=fds[0];cancelWrite.n=fds[1];
        for(int fd:fds)check(!fcntl(fd,F_SETFD,FD_CLOEXEC),"初始化失败");
        status=State::Connecting;
        thread=std::thread([this]{
            try{cfg.host?hostRecover():guestRecover();}
            catch(Cancelled&){}
            catch(Failure e){fail(e);}
            catch(...){fail({"重连传输错误"});}
        });
        return true;
    }
    bool start(){
        try{
            check(cfg.code.size()==6&&std::all_of(cfg.code.begin(),cfg.code.end(),[](char c){return c>='0'&&c<='9';}),"请输入六位房间码");
            check(cfg.port>=1024,"端口无效");
            if(cfg.recover)return startRecover();
            if(cfg.host){
                check(cfg.players>=2&&cfg.players<=maxPlayers,"人数须为 2 至 6 人");
                joined=1;target=cfg.players;
            }
            if(cfg.host)check(cfg.stage>=0&&size_t(cfg.stage)<std::size(world22::worlds),"无效章节");
            if(!cfg.host||!cfg.ip.empty())parse(cfg.ip);
            if(!cfg.peerIp.empty())parse(cfg.peerIp);
            roster22::Loadout validated;
            check(restore(describe(cfg.gear),validated),"角色配置不可用");
            int fds[2];
            check(!pipe(fds),"无法启动联机线程");
            cancelRead.n=fds[0];cancelWrite.n=fds[1];
            for(int fd:fds)check(!fcntl(fd,F_SETFD,FD_CLOEXEC),"初始化失败");
            if(!cfg.host){
                int wake[2];check(!pipe(wake),"无法启动输入队列");
                wakeRead.n=wake[0];wakeWrite.n=wake[1];
                for(int fd:wake)check(!fcntl(fd,F_SETFD,FD_CLOEXEC)&&!fcntl(fd,F_SETFL,O_NONBLOCK),"初始化失败");
            }
            status=State::Connecting;
            thread=std::thread([this]{
                try{run();}
                catch(Cancelled&){}
                catch(Failure e){fail(e);}
                catch(...){fail({"局域网传输错误"});}
            });
            return true;
        }catch(Failure e){fail(e);}
        catch(...){fail({"无法启动联机"});}
        return false;
    }

    // A trusted LAN only. Codes prevent accidental joins; they are not
    // credentials and the transport does not encrypt its traffic.
    using Peers=std::vector<Fd>;
    void lobbyProgress(int mine,int n,int cap,State phase){
        std::lock_guard lock(mutex);
        if(stopping||status==State::Failed)throw Cancelled{};
        seat=mine;joined=n;target=cap;status=phase;
    }
    void host(Fd listener,sockaddr_in address,Party& agreed,Peers& peers){
        int yes=1;
        setsockopt(listener.n,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof(yes));
        check(!bind(listener.n,reinterpret_cast<sockaddr*>(&address),sizeof(address))&&
              !listen(listener.n,maxPlayers),"无法创建房间，端口可能已被占用");
        auto deadline=Clock::now()+120s;
        unsigned rejects=0;
        auto allowed=cfg.peerIp.empty()?in_addr{}:parse(cfg.peerIp);
        agreed={arc4random()|1u,revision,roster22::contentHash,uint16_t(cfg.stage),cfg.hard,uint8_t(cfg.players)};
        agreed.players[0]=describe(cfg.gear);
        auto remove=[&](size_t index){
            peers.erase(peers.begin()+index);
            for(size_t i=index+1;i<peers.size()+1;++i)agreed.players[i]=agreed.players[i+1];
            agreed.players[peers.size()+1]={};
        };
        auto notify=[&]{
            // A player may leave while others are joining. Compact and
            // republish the seat order before sending the sealed Party.
            for(;;){
                int n=int(peers.size())+1;
                lobbyProgress(0,n,cfg.players,State::Listening);
                size_t i=0;
                for(;i<peers.size();++i){
                    Bytes update;
                    put32(update,agreed.session);
                    update.push_back(uint8_t(i+1));update.push_back(uint8_t(n));update.push_back(agreed.count);
                    try{
                        Link{peers[i].n,cancelRead.n}.write(Lobby,update,std::min(deadline,Clock::now()+1s));
                    }catch(Failure&){remove(i);break;}
                }
                if(n==int(peers.size())+1)return;
            }
        };
        notify();
        while(peers.size()+1<agreed.count){
            auto remaining=std::chrono::ceil<std::chrono::milliseconds>(deadline-Clock::now()).count();
            check(remaining>0,"等待队友加入超时");
            std::array<pollfd,maxPlayers+1> wait{};
            wait[0]={cancelRead.n,POLLIN,0};wait[1]={listener.n,POLLIN,0};
            for(size_t i=0;i<peers.size();++i)wait[i+2]={peers[i].n,POLLIN,0};
            int rc=poll(wait.data(),peers.size()+2,int(remaining));
            if(rc<0&&errno==EINTR)continue;
            check(rc>=0,"等待队友失败");
            if(wait[0].revents)throw Cancelled{};
            auto n=peers.size();
            // Before Invite a guest may only wait passively or disconnect.
            for(size_t i=n;i>0;--i)if(wait[i+1].revents)remove(i-1);
            if(n!=peers.size())notify();
            if(!wait[1].revents)continue;
            sockaddr_in from{};socklen_t len=sizeof(from);
            Fd peer(accept(listener.n,reinterpret_cast<sockaddr*>(&from),&len));
            if(peer.n<0&&(errno==EINTR||errno==EAGAIN||errno==EWOULDBLOCK||errno==ECONNABORTED))continue;
            check(peer.n>=0,"无法接入玩家");
            if(!local(from.sin_addr)||(allowed.s_addr&&allowed.s_addr!=from.sin_addr.s_addr))continue;
            peer.configure();
            Link link{peer.n,cancelRead.n};
            try{
                auto hello=link.read(std::min(deadline,Clock::now()+4s));
                check(hello.kind==Hello&&hello.body.size()>6&&
                      std::equal(cfg.code.begin(),cfg.code.end(),hello.body.begin()),"房间码不匹配");
                auto profile=decodeParty(View(hello.body).subspan(6));
                roster22::Loadout verified;
                check(profile&&profile->count==1&&profile->revision==revision&&
                      profile->content==roster22::contentHash&&restore(profile->players[0],verified),"角色或版本不匹配");
                peers.emplace_back(std::move(peer));
                agreed.players[peers.size()]=profile->players[0];
            }catch(Failure&){
                try{link.write(Reject,{},Clock::now()+100ms);}catch(Failure&){}
                check(++rejects<8,"接入失败次数过多，请重建房间");
                continue;
            }
            notify();
        }
        auto roster=encodeParty(agreed);
        auto end=Clock::now()+ioTimeout;
        for(auto& peer:peers)Link{peer.n,cancelRead.n}.write(Invite,roster,end);
    }
    void join(Fd peer,sockaddr_in address,Party& agreed,Peers& peers){
        auto end=Clock::now()+ioTimeout;
        if(connect(peer.n,reinterpret_cast<sockaddr*>(&address),sizeof(address))){
            check(errno==EINPROGRESS||errno==EINTR,"无法连接房主");
            waitFor(peer.n,cancelRead.n,POLLOUT,end);
            int err=0;socklen_t len=sizeof(err);
            check(!getsockopt(peer.n,SOL_SOCKET,SO_ERROR,&err,&len)&&!err,"找不到房间，请核对 IP 和网络");
        }
        set(State::Handshake);
        Link link{peer.n,cancelRead.n};
        Party mine{arc4random()|1u,revision,roster22::contentHash,0,false,1};
        mine.players[0]=describe(cfg.gear);
        auto profile=encodeParty(mine);
        profile.insert(profile.begin(),cfg.code.begin(),cfg.code.end());
        link.write(Hello,profile,end);
        uint32_t session=0;
        auto lobbyEnd=Clock::now()+130s;
        auto reply=link.read(end);
        while(reply.kind==Lobby){
            check(reply.body.size()==7,"房间进度无效");
            auto id=get32(reply.body,0);
            int self=reply.body[4],n=reply.body[5],cap=reply.body[6];
            check(id&&self>=1&&self<n&&n<=cap&&cap<=maxPlayers&&
                  (!session||(id==session&&cap==target)),"房间席位不符");
            session=id;
            lobbyProgress(self,n,cap,State::Handshake);
            reply=link.read(lobbyEnd);
        }
        check(reply.kind==Invite&&session,"房间码或版本不匹配");
        auto proposal=decodeParty(reply.body);
        std::array<roster22::Loadout,maxPlayers> slots{};
        check(proposal&&proposal->revision==revision&&proposal->count==target&&target==joined&&
              proposal->session==session&&proposal->content==roster22::contentHash&&
              proposal->stage<std::size(world22::worlds)&&proposal->players[seat]==mine.players[0]&&
              restore(*proposal,slots),"章节或角色配置不一致");
        agreed=*proposal;
        peers.emplace_back(std::move(peer));
    }
    template<class Predicate>
    void await(std::unique_lock<std::mutex>& lock,const Group& group,Deadline deadline,Predicate done){
        while(!stopping&&status!=State::Failed&&!done()){
            check(Clock::now()<deadline,"等待本机游戏超时");
            if(signal.wait_until(lock,std::min(deadline,Clock::now()+250ms))==std::cv_status::timeout){
                for(auto& link:group.links){
                    uint8_t b;
                    auto n=recv(link.fd,&b,1,MSG_PEEK);
                    if(!n||(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR))
                        throw Failure{"队友已离开房间",State::Closed};
                }
            }
        }
        if(stopping||status==State::Failed)throw Cancelled{};
    }
    // A guest never waits for frame N to be acknowledged before sending
    // N+1. Both originate in step(), so this changes neither input delay nor
    // proof ordering. Socket ownership stays entirely on this worker.
    void client(const Group& group,uint32_t id){
        auto link=group.links.front();
        struct Pending {Turn turn; Deadline sent; uint32_t queuedUs=0,writeUs=0;};
        std::deque<Pending> flight;
        for(;;){
            std::unique_lock lock(mutex);
            if(flight.empty()){
                await(lock,group,Clock::now()+ioTimeout,[this]{return !requests.empty();});
                if(requests.front().kind!=Keys)return;
            }
            while(!requests.empty()&&requests.front().kind==Keys){
                auto t=requests.front();requests.pop_front();
                lock.unlock();
                auto wakeAt=Clock::now();
                uint32_t queuedUs=t.sampled==Deadline{}?0u:uint32_t(usecs(t.sampled,wakeAt));
                check(flight.size()<=size_t(delay),"待确认帧过多");
                auto sentAt=Clock::now();
                flight.push_back({t,sentAt,queuedUs,0});
                auto w0=Clock::now();
                link.write(Keys,t.bytes(id),flight.back().sent+ioTimeout);
                flight.back().writeUs=uint32_t(usecs(w0,Clock::now()));
                lock.lock();
                profile.deepest=std::max(profile.deepest,uint32_t(flight.size()));
            }
            lock.unlock();
            auto& p=flight.front();
            auto ms=std::chrono::ceil<std::chrono::milliseconds>(p.sent+ioTimeout-Clock::now()).count();
            check(ms>0,"等待帧确认超时");
            pollfd fds[]={{cancelRead.n,POLLIN,0},{wakeRead.n,POLLIN,0},{link.fd,POLLIN,0}};
            auto n=poll(fds,3,int(ms));
            if(n<0&&errno==EINTR)continue;
            check(n>=0,"局域网连接中断");
            if(fds[0].revents)throw Cancelled{};
            if(fds[1].revents){
                unsigned char buf[64];
                while(read(wakeRead.n,buf,sizeof(buf))>0){}
            }
            if(fds[2].revents){
                LinkStat st;
                auto batch=group.turn(id,p.turn,p.sent,&st);
                Delivered d;
                d.queuedUs=p.queuedUs;d.writeUs=p.writeUs;d.readUs=st.readUs;
                d.turn=p.turn.index;d.localSeat=uint8_t(group.slot);d.hostSeats=false;
                deliver(batch,p.sent,d);
                flight.pop_front();
            }
        }
    }
    void deliver(const Batch& batch,Deadline start,const Delivered& d){
        auto us=elapsedUs(start);
        std::lock_guard lock(mutex);
        profile.networkUs+=us;++profile.turns;
        profile.slowestTurn=std::max(profile.slowestTurn,us);
        profile.wakeUs+=d.queuedUs;
        profile.slowestWake=std::max(profile.slowestWake,d.queuedUs);
        profile.writeUs+=d.writeUs;
        profile.slowestWrite=std::max(profile.slowestWrite,d.writeUs);
        profile.readUs+=d.readUs;
        profile.slowestRead=std::max(profile.slowestRead,d.readUs);
        if(d.hostSeats){
            for(int i=1;i<maxPlayers;++i)if(d.stat.present[i]){
                auto& s=profile.seats[i];
                ++s.turns;
                s.arriveUs+=d.stat.arriveUs[i];
                s.readUs+=d.stat.seatReadUs[i];
                s.slowestArrive=std::max(s.slowestArrive,d.stat.arriveUs[i]);
                s.slowestRead=std::max(s.slowestRead,d.stat.seatReadUs[i]);
            }
        }
        if(cfg.trace){
            auto row=[&](uint8_t stage,int seat,uint32_t value){
                profile.trace.push_back(TraceRow{d.turn,stage,uint8_t(seat),value});
            };
            row(TraceWake,d.localSeat,d.queuedUs);
            row(TraceWrite,d.localSeat,d.writeUs);
            row(TraceRead,d.localSeat,d.readUs);
            row(TraceWait,d.localSeat,uint32_t(us));
            if(d.hostSeats)for(int i=1;i<maxPlayers;++i)if(d.stat.present[i]){
                row(TraceArrive,i,d.stat.arriveUs[i]);
                row(TraceRead,i,d.stat.seatReadUs[i]);
            }
        }
        check(received.size()<=delay,"输入缓冲溢出");
        received.push_back(batch);
        lastDelivered=std::max(lastDelivered,d.turn);
        signal.notify_all();
    }
    void run(){
        Fd socketFd(socket(AF_INET,SOCK_STREAM,0));
        socketFd.configure();
        sockaddr_in address{};
        address.sin_family=AF_INET;address.sin_port=htons(cfg.port);
        address.sin_addr=cfg.ip.empty()?in_addr{}:parse(cfg.ip);
        Party agreed;
        Peers peers;peers.reserve(maxPlayers-1);
        if(cfg.host)host(std::move(socketFd),address,agreed,peers);
        else join(std::move(socketFd),address,agreed,peers);
        Group group{{},seat,agreed.count};
        for(auto& peer:peers)group.links.push_back({peer.n,cancelRead.n});
        auto deadline=Clock::now()+loadTimeout;
        {
            std::unique_lock lock(mutex);
            party=agreed;status=State::Loading;
            await(lock,group,deadline,[this]{return assetsReady&&!ready.empty();});
        }
        group.barrier(Ready,ready,deadline,"地图、装备或版本不一致");
        // Two zero-input startup frames amortize LAN latency. Every committed
        // tick sends exactly one future input. Both sides therefore send the
        // same number of packets even when one render loop stalls at victory.
        {
            std::lock_guard lock(mutex);
            received.resize(delay);status=State::Playing;lastStep=Clock::now();
        }
#ifndef HOD_SERIAL_GUEST
        if(seat)client(group,agreed.session);
#endif
        for(;;){
            Turn t;
            {
                std::unique_lock lock(mutex);
                await(lock,group,Clock::now()+ioTimeout,[this]{return !requests.empty();});
                t=requests.front();requests.pop_front();
            }
            if(t.kind!=Keys){
                auto body=t.bytes(agreed.session);
                // Three terminal barriers: result agreement, receipt handoff,
                // then commit. No seat reports Cleared until the commit barrier
                // has been acknowledged by every peer; a receipt broadcast
                // interrupted for one seat therefore aborts all seats instead
                // of persisting a partial subset. The final commit broadcast
                // itself remains a last-message failure window.
                group.barrier(t.kind,body,Clock::now()+ioTimeout,"结算结果不同步");
                group.barrier(Receipt,body,Clock::now()+ioTimeout,"仍有队友未确认结算");
                group.barrier(Commit,body,Clock::now()+ioTimeout,"终局确认中断");
                if(t.kind==Victory)markSettlementCommitted();
                set(t.kind==Victory?State::Cleared:State::Defeated);
                return;
            }
            auto start=Clock::now();
            uint32_t queuedUs=t.sampled==Deadline{}?0u:uint32_t(usecs(t.sampled,start));
            LinkStat st;
            auto batch=group.turn(agreed.session,t,{},&st);
            Delivered d;
            d.queuedUs=queuedUs;d.writeUs=st.writeUs;d.readUs=st.readUs;
            d.turn=t.index;d.localSeat=0;d.hostSeats=true;d.stat=st;
            deliver(batch,start,d);
        }
    }

    void sendReject(Link& link,const std::string& reason){
        try{
            Bytes body(reason.begin(),reason.end());
            link.write(ResumeReject,body,Clock::now()+1s);
        }catch(Failure&){}
    }
    void hostRecover(){
        Fd listener(socket(AF_INET,SOCK_STREAM,0));
        listener.configure();
        int yes=1;
        setsockopt(listener.n,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof(yes));
        sockaddr_in address{};
        address.sin_family=AF_INET;address.sin_port=htons(cfg.port);
        address.sin_addr=cfg.ip.empty()?in_addr{}:parse(cfg.ip);
        check(!bind(listener.n,reinterpret_cast<sockaddr*>(&address),sizeof(address))&&
              !listen(listener.n,maxPlayers),"无法启动重连接口，端口可能已被占用");
        {
            std::lock_guard lock(mutex);
            if(stopping)throw Cancelled{};
            status=State::Recovering;
            recoveredCount=1; // this host seat is present with its own journal
        }
        auto totalDeadline=Clock::now()+std::chrono::milliseconds(cfg.recoverWindowMs);
        Clock::time_point allAt{};
        // Count unique seats per completion while serving any persisted
        // completion in this seat's journal (so a later game does not hide an
        // older unclaimed completion's commit proof).
        struct SeenEntry {SettlementRecord key; std::array<uint8_t,maxPlayers> seats{};};
        std::vector<SeenEntry> seen;
        {
            SeenEntry entry;entry.key=settlement;entry.seats[0]=1;
            seen.push_back(entry);
        }
        for(;;){
            {
                std::lock_guard lock(mutex);
                if(stopping||status==State::Failed)throw Cancelled{};
            }
            auto now=Clock::now();
            int members=0;bool all=false;
            {
                std::lock_guard lock(mutex);
                members=settlement.members;
                all=recoveredCount>=members;
            }
            if(all&&allAt==Clock::time_point{})allAt=now;
            if(all&&now-allAt>=std::chrono::milliseconds(cfg.recoverHoldMs))break;
            if(now>=totalDeadline&&!all)break;
            if(now>=totalDeadline&&all)break;
            auto waitUntil=std::min(totalDeadline,now+100ms);
            if(all)waitUntil=std::min(waitUntil,allAt+std::chrono::milliseconds(cfg.recoverHoldMs));
            auto remaining=std::chrono::ceil<std::chrono::milliseconds>(waitUntil-Clock::now()).count();
            if(remaining<=0)continue;
            pollfd p[]={{cancelRead.n,POLLIN,0},{listener.n,POLLIN,0}};
            int rc=poll(p,2,int(remaining));
            if(rc<0&&errno==EINTR)continue;
            check(rc>=0,"等待队友重连失败");
            if(p[0].revents)throw Cancelled{};
            if(!(p[1].revents&POLLIN))continue;
            sockaddr_in from{};socklen_t len=sizeof(from);
            Fd peer(accept(listener.n,reinterpret_cast<sockaddr*>(&from),&len));
            if(peer.n<0&&(errno==EINTR||errno==EAGAIN||errno==EWOULDBLOCK||errno==ECONNABORTED))continue;
            check(peer.n>=0,"无法接入重连玩家");
            if(!local(from.sin_addr))continue;
            peer.configure();
            Link link{peer.n,cancelRead.n};
            std::string reject;
            SettlementRecord proof{};
            try{
                auto packet=link.read(std::min(totalDeadline,Clock::now()+4s));
                check(packet.kind==Resume,"重连请求无效");
                SettlementRecord peerRec{};
                if(!decodeRecovery(packet,cfg.code,peerRec,reject))throw Failure{reject};
                SettlementRecord matched{};
                bool found=false,sameSession=false;
                {
                    std::lock_guard lock(mutex);
                    for(const auto& r:ledger.history){
                        if(r.session!=peerRec.session)continue;
                        sameSession=true;
                        if(SettlementRecord::sameCompletion(r,peerRec)){matched=r;found=true;break;}
                    }
                }
                if(!found){
                    reject=sameSession?"错局拒绝：结算结果不一致":"错局拒绝：房间会话不一致";
                    throw Failure{reject};
                }
                if(matched.seat!=0){reject="重连记录身份不符";throw Failure{reject};}
                if(peerRec.seat<1||peerRec.seat>=matched.members){reject="重连席位无效";throw Failure{reject};}
                if(matched.state!=SettlementRecord::Prepared&&matched.state!=SettlementRecord::Committed&&
                   matched.state!=SettlementRecord::Applied){reject="本机结算日志状态无效";throw Failure{reject};}
                if(peerRec.state!=SettlementRecord::Prepared&&peerRec.state!=SettlementRecord::Committed&&
                   peerRec.state!=SettlementRecord::Applied){reject="对方结算状态无效";throw Failure{reject};}
                bool adopt=false;
                if(matched.state==SettlementRecord::Prepared){
                    if(peerRec.state==SettlementRecord::Prepared){reject="尚未确认提交";throw Failure{reject};}
                    adopt=true;
                }
                {
                    std::lock_guard lock(mutex);
                    ledger.path=cfg.ledger;
                    if(adopt){
                        SettlementRecord updated=matched;updated.state=SettlementRecord::Committed;
                        ledger.rec=updated;
                        if(!ledger.save()){
                            ledger.rec=settlement;
                            reject="无法写入结算日志";throw Failure{reject};
                        }
                        matched=updated;
                        ledger.loadAll();
                        if(SettlementRecord::sameCompletion(settlement,matched))settlement=matched;
                        ledger.rec=settlement;
                    }else{
                        ledger.rec=settlement;
                    }
                    int idx=-1;
                    for(size_t i=0;i<seen.size();++i)
                        if(SettlementRecord::sameCompletion(seen[i].key,matched)){idx=int(i);break;}
                    if(idx<0){
                        SeenEntry entry;entry.key=matched;seen.push_back(entry);
                        idx=int(seen.size())-1;
                    }
                    auto& seats=seen[size_t(idx)].seats;
                    if(!seats[peerRec.seat]){
                        seats[peerRec.seat]=1;
                        if(SettlementRecord::sameCompletion(seen[size_t(idx)].key,settlement)){
                            int count=0;
                            for(int i=0;i<maxPlayers;++i)count+=seats[i];
                            recoveredCount=count;
                        }
                    }else ++duplicateCount;
                    proof=matched;
                }
                Bytes reply=encodeRecovery(proof,cfg.code);
                link.write(ResumeAccept,reply,std::min(totalDeadline,Clock::now()+4s));
            }catch(Failure&){
                {
                    std::lock_guard lock(mutex);++rejectedCount;
                }
                sendReject(link,reject.empty()?"重连拒绝":reject);
            }catch(...){
                {
                    std::lock_guard lock(mutex);++rejectedCount;
                }
                sendReject(link,"重连失败");
            }
        }
        std::lock_guard lock(mutex);
        if(stopping)throw Cancelled{};
        if(settlement.state==SettlementRecord::Committed||settlement.state==SettlementRecord::Applied){
            status=State::Cleared;
        }else{
            error="重连后仍未确认提交";status=State::Failed;
        }
        signal.notify_all();
    }
    void guestRecover(){
        Fd fd(socket(AF_INET,SOCK_STREAM,0));fd.configure();
        sockaddr_in address{};
        address.sin_family=AF_INET;address.sin_port=htons(cfg.port);
        address.sin_addr=parse(cfg.ip);
        auto deadline=Clock::now()+6s;
        if(connect(fd.n,reinterpret_cast<sockaddr*>(&address),sizeof(address))){
            check(errno==EINPROGRESS||errno==EINTR,"无法连接房主");
            waitFor(fd.n,cancelRead.n,POLLOUT,deadline);
            int err=0;socklen_t len=sizeof(err);
            check(!getsockopt(fd.n,SOL_SOCKET,SO_ERROR,&err,&len)&&!err,"找不到房主重连接口");
        }
        {
            std::lock_guard lock(mutex);
            if(stopping)throw Cancelled{};
            status=State::Recovering;
        }
        Link link{fd.n,cancelRead.n};
        SettlementRecord own{};
        {
            std::lock_guard lock(mutex);
            own=settlement;
        }
        check(own.session&&own.seat>=1&&own.seat<own.members,"结算日志无效");
        auto request=encodeRecovery(own,cfg.code);
        link.write(Resume,request,deadline);
        auto reply=link.read(deadline);
        if(reply.kind==ResumeReject){
            std::string msg(reply.body.begin(),reply.body.end());
            throw Failure{"重连拒绝："+(msg.empty()?"未知原因":msg),State::Failed};
        }
        check(reply.kind==ResumeAccept,"重连回复无效");
        SettlementRecord proof{};std::string reason;
        check(decodeRecovery(reply,cfg.code,proof,reason),reason.c_str());
        std::lock_guard lock(mutex);
        if(stopping)throw Cancelled{};
        if(proof.session!=own.session||!SettlementRecord::sameCompletion(own,proof))
            throw Failure{"错局拒绝：结算结果不一致"};
        if(proof.seat!=0)throw Failure{"重连房主身份不符"};
        if(proof.state!=SettlementRecord::Committed&&proof.state!=SettlementRecord::Applied)
            throw Failure{"对方尚未确认提交"};
        if(own.state==SettlementRecord::Prepared){
            settlement.state=SettlementRecord::Committed;
            ledger.path=cfg.ledger;ledger.rec=settlement;
            check(ledger.save(),"无法写入结算日志");
            recoveryAppliedNow=false;
        }else if(own.state==SettlementRecord::Committed){
            recoveryAppliedNow=false;
        }else if(own.state==SettlementRecord::Applied){
            recoveryAppliedNow=true; // duplicate reconnect, already applied
            ++duplicateCount;
        }else throw Failure{"结算日志状态无效"};
        recoveredCount=1;
        status=State::Cleared;
        signal.notify_all();
    }

    bool load(stage18::Bytes setData,stage18::Bytes hit,bool defer){
        Party agreed;
        {
            std::lock_guard lock(mutex);
            if(status!=State::Loading)return false;
            agreed=party;
        }
        try{
            std::array<roster22::Loadout,maxPlayers> gear{};
            check(restore(agreed,gear),"角色数据不一致");
            auto manifest=startParty(agreed.session,agreed.stage,agreed.hard,setData,hit,
                                     std::span(gear).first(agreed.count),Simulation::Shared);
            manifest.revision=revision;
            Bytes body=encodeParty(manifest);
            auto game=std::make_unique<native19::Coop>(native19::Play(setData,hit,agreed.hard,agreed.stage,gear[0].hero));
            for(int i=1;i<agreed.count;++i)game->join(gear[i].hero);
            game->world.seats=agreed.count;
            for(int i=0;i<agreed.count;++i)game->player(i).gear=game->player(i).preview=gear[i];
            putHash(body,game->digest());
            std::lock_guard lock(mutex);
            if(status!=State::Loading)return false;
            // Freeze the local save identity before moves or cooldowns change it.
            auto identity=gear[seat];identity.cooldown=0;
            roster22::Loadout def;def.reset(0);
            localSlot=!agreed.stage&&def.digest()==identity.digest()?"0":
                "_p22_"+std::to_string(agreed.stage)+"_"+std::to_string(identity.hero)+"_"+
                std::to_string(identity.weaponId())+"_"+std::to_string(identity.armorId())+"_"+std::to_string(identity.skillId());
            scene=std::move(game);ready=std::move(body);
            status=State::Ready;assetsReady=!defer;
            signal.notify_one();return true;
        }catch(Failure e){fail(e);}
        catch(...){fail({"无法载入本局地图或装备"});}
        return false;
    }

    bool step(Input input){
        if(!scene)return false;
        try{
            Batch inputs{};
            auto& world=scene->world;
            uint32_t next=world.ticks+1;
            bool draining=false;
            {
                std::lock_guard lock(mutex);
                lastStep=Clock::now();
                if(finishing.load()){
                    if(pendingFailure){error=pendingError;status=pendingState;signal.notify_all();pendingFailure=false;}
                    return false;
                }
                if(status!=State::Playing)return false;
                if(pendingFailure){
                    if(received.empty()||uint32_t(world.ticks)>=lastDelivered){
                        error=pendingError;status=pendingState;signal.notify_all();pendingFailure=false;
                        return false;
                    }
                    inputs=received.front();received.pop_front();
                    draining=true;
                }else{
                    edges|=input.pressed;
                    if(scheduled<next){
                        check(scheduled+1==next&&requests.size()<=delay,"本机帧序异常");
                        // Fingerprint the last committed tick every half second.
                        // The frame number is always checked, even between hashes.
                        uint64_t hash=world.ticks%30==0?scene->digest():0;
                        Turn request{next+delay,hash,native19::unpack(sanitize(input.down),sanitize(edges))};
                        request.sampled=Clock::now();
                        requests.push_back(request);
                        edges=0;scheduled=next;signal.notify_one();
#ifndef HOD_SERIAL_GUEST
                        if(seat){
                            unsigned char byte=1;
                            while(write(wakeWrite.n,&byte,1)<0){
                                if(errno==EINTR)continue;
                                check(errno==EAGAIN||errno==EWOULDBLOCK,"输入信号异常");break;
                            }
                        }
#endif
                    }
                    if(received.empty()){
                        if(emptySince==Deadline{}){++profile.starved;emptySince=Clock::now();}
                        return false;
                    }
                    if(emptySince!=Deadline{}){
                        auto us=elapsedUs(emptySince);profile.emptyUs+=us;
                        profile.longestGap=std::max(profile.longestGap,us);emptySince={};
                    }
                    inputs=received.front();received.pop_front();
                }
            }
            auto simStart=Clock::now();
            scene->advance(std::span(inputs).first(scene->size()));
            auto cost=elapsedUs(simStart);
            {
                std::lock_guard lock(mutex);
                profile.physicsUs+=cost;++profile.updates;
                profile.slowestUpdate=std::max(profile.slowestUpdate,cost);
                if(cfg.trace)profile.trace.push_back(TraceRow{uint32_t(world.ticks),TraceSim,uint8_t(seat),cost});
            }
            check(uint32_t(world.ticks)==next,"共享世界时钟异常");
            if(draining){
                std::lock_guard lock(mutex);
                if(pendingFailure&&(received.empty()||uint32_t(world.ticks)>=lastDelivered)){
                    error=pendingError;status=pendingState;signal.notify_all();pendingFailure=false;
                }
                return true;
            }
            int count=int(scene->size());
            bool alive=false;
            for(int i=0;i<count;++i)alive|=scene->player(i).hp>0;
            if(world.cleared||next>=sync20::maxTicks||!alive){
                check(!world.cleared||(world.completion.claimed==(1u<<count)-1&&world.completion.members==count&&
                      world.completion.owner>=0&&world.completion.owner<count&&
                      world.completion.frame==world.ticks),"联机结算不完整");
                finishing.store(true);
                uint64_t digest=scene->digest();
                Turn end{next,digest,{},world.cleared?Victory:Loss};
                end.sampled=Clock::now();
                std::lock_guard lock(mutex);
                if(world.cleared){
                    SettlementRecord rec;
                    rec.session=party.session;rec.stage=party.stage;rec.hard=party.hard;
                    rec.ticks=uint32_t(world.ticks);rec.digest=digest;
                    rec.members=world.completion.members;rec.claimed=world.completion.claimed;
                    rec.awards=world.completion.awards;rec.state=SettlementRecord::Prepared;
                    rec.localSlot=localSlot;rec.seat=seat;rec.score=world.score;rec.opened=world.props.opened;
                    rec.lootMask=world.bag.mask();
                    rec.earned=scene->player(seat).pouch.encode();
                    settlement=rec;
                    if(!cfg.ledger.empty()){
                        ledger.path=cfg.ledger;ledger.prepare(rec);
                    }
                }
                requests.push_back(end);
                signal.notify_one();
            }
            return true;
        }catch(Failure e){fail(e);}
        catch(...){fail({"无法继续本局"});}
        return false;
    }
};

Room::Room()=default;
Room::~Room()=default;
bool Room::start(Config c){stop();p=std::make_unique<Impl>(std::move(c));return p->start();}
void Room::stop(){p.reset();}
void Room::abort(const std::string& reason){
    if(!p)return;
    std::lock_guard lock(p->mutex);
    if(p->status!=State::Playing&&p->status!=State::Ready&&p->status!=State::Loading)return;
    p->error=reason;p->status=State::Failed;p->signal.notify_one();
}
State Room::state()const{
    if(!p)return State::Idle;
    std::lock_guard lock(p->mutex);
    // A game loop that stopped calling step (e.g. timed-out idle test or
    // backgrounded UI) must still observe a transport failure promptly; an
    // active loop drains queued canonical batches within a frame or two.
    if(p->pendingFailure&&p->status==State::Playing&&
       (p->lastStep==Deadline{}||Clock::now()-p->lastStep>std::chrono::milliseconds(1000))){
        p->error=p->pendingError;p->status=p->pendingState;p->pendingFailure=false;
    }
    return p->status;
}
std::string Room::reason()const{
    if(!p)return {};
    std::lock_guard lock(p->mutex);return p->error;
}
int Room::slot()const{
    if(!p)return 0;
    std::lock_guard lock(p->mutex);
    return p->seat;
}
int Room::capacity()const{
    if(!p)return 0;
    std::lock_guard lock(p->mutex);
    return p->target;
}
Timing Room::timing()const{
    if(!p)return {};
    std::lock_guard lock(p->mutex);
    return p->profile;
}
int Room::connected()const{
    if(!p)return 0;
    std::lock_guard lock(p->mutex);
    if(p->status==State::Closed||p->status==State::Failed)return 0;
    return p->joined;
}
int Room::stage()const{
    if(!p)return 0;
    std::lock_guard lock(p->mutex);
    return p->party.session?p->party.stage:p->cfg.stage;
}
bool Room::hard()const{
    if(!p)return false;
    std::lock_guard lock(p->mutex);
    return p->party.session?p->party.hard:p->cfg.hard;
}
bool Room::load(stage18::Bytes set,stage18::Bytes hit,bool defer){return p&&p->load(set,hit,defer);}
bool Room::presentable(){
    if(!p)return false;
    std::lock_guard lock(p->mutex);
    if(p->status!=State::Ready||p->assetsReady||p->ready.empty())return false;
    p->assetsReady=true;p->signal.notify_one();
    return true;
}
native19::Coop* Room::game(){return p?p->scene.get():nullptr;}
bool Room::step(native19::Input input){return p&&p->step(input);}
bool Room::awaitInput(uint32_t timeoutUs){
    if(!p)return false;
    std::unique_lock lock(p->mutex);
    if(p->stopping||p->status==State::Failed||p->status==State::Closed)return false;
    if(!p->received.empty())return true;
    // Callers gate this short wait to a bounded burst backlog (not the full
    // slow-link queue), so waiting for the next canonical batch never turns a
    // steady slow link into extra CPU burn.
    p->signal.wait_for(lock,std::chrono::microseconds(timeoutUs),[this]{
        return !p->received.empty()||p->stopping||p->status==State::Failed||p->status==State::Closed;
    });
    return !p->received.empty();
}
bool Room::inputOpen() const{
    if(!p)return false;
    std::lock_guard lock(p->mutex);
    return p->status==State::Playing&&!p->finishing.load()&&!p->pendingFailure;
}
bool Room::settlement(SettlementRecord& out)const{
    if(!p)return false;
    std::lock_guard lock(p->mutex);
    if(p->settlement.state==SettlementRecord::None)return false;
    out=p->settlement;return true;
}
int Room::recovered() const{
    if(!p)return 0;
    std::lock_guard lock(p->mutex);return p->recoveredCount;
}
int Room::recoveryDuplicates() const{
    if(!p)return 0;
    std::lock_guard lock(p->mutex);return p->duplicateCount;
}
int Room::recoveryRejected() const{
    if(!p)return 0;
    std::lock_guard lock(p->mutex);return p->rejectedCount;
}
bool Room::applySettlementReward(){
    if(!p)return false;
    std::lock_guard lock(p->mutex);
    if(p->settlement.state!=SettlementRecord::Committed)return false;
    if(!p->cfg.ledger.empty()){
        p->ledger.path=p->cfg.ledger;p->ledger.rec=p->settlement;
        if(!p->ledger.applyOnce())return false;
    }
    p->settlement.state=SettlementRecord::Applied;
    return true;
}
}
