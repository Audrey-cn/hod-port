#include "room.hpp"
#include "../session/native.hpp"
#include "../session/wire.hpp"
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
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
constexpr uint32_t revision=0x1a0002; // Bump on any simulation or wire change.
constexpr int delay=2;
constexpr auto ioTimeout=6s,loadTimeout=30s;
struct Failure {const char* text; State state=State::Failed;};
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
enum Kind:uint8_t {Hello=1,Invite,Reject,Ready,Keys,Victory,Loss,Receipt,Lobby};
// Six canonical profiles use 568 bytes. Ready adds an eight-byte digest.
constexpr size_t maxPayload=28+90*maxPlayers+8;
struct Packet {uint8_t kind;Bytes body;};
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
struct Group {
    std::vector<Link> links;
    int slot;
    int count;
    void broadcast(Kind kind,View bytes,Deadline end)const{
        for(auto link:links)link.write(kind,bytes,end);
    }
    void barrier(Kind kind,View own,Deadline end,const char* error)const{
        if(count==2)return links.front().compare(kind,own,end,error);
        if(slot)return links.front().compare(kind,own,end,error);
        // No client receives a successful result before *all* peers
        // have submitted the matching proof. This includes Receipt.
        for(auto link:links){
            auto part=link.read(end);
            check(part.kind==kind&&std::ranges::equal(part.body,own),error);
        }
        broadcast(kind,own,end);
    }
    Batch turn(uint32_t id,const Turn& t,Deadline sent={})const{
        bool posted=sent!=Deadline{};
        auto deadline=(posted?sent:Clock::now())+ioTimeout;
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
            if(!posted)link.write(Keys,own,deadline);
            auto incoming=link.read(deadline);
            verify(incoming,own.size());
            frame[slot^1]=decode(incoming.body,16);
        }else if(!slot){
            own.reserve(16+8*count);
            int next=1;
            for(auto link:links){
                auto incoming=link.read(deadline);
                verify(incoming,24);
                frame[next++]=decode(incoming.body,16);
                own.insert(own.end(),incoming.body.begin()+16,incoming.body.end());
            }
            broadcast(Keys,own,deadline);
        }else{
            auto link=links.front();
            if(!posted)link.write(Keys,own,deadline);
            auto incoming=link.read(deadline);
            verify(incoming,16+8*count);
            for(int i=0;i<count;++i)frame[i]=decode(incoming.body,16+i*8);
            check(frame[slot].down==t.keys.down&&frame[slot].pressed==t.keys.pressed,"本机操作与广播不符");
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

    // All fields below are confined to the game thread.
    std::unique_ptr<native19::Coop> scene;
    uint32_t scheduled=0;
    unsigned edges=0;
    bool finishing=false;

    explicit Impl(Config c):cfg(std::move(c)),seat(cfg.host?0:1){}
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
        if(status!=State::Failed&&status!=State::Closed){error=e.text;status=e.state;}
        signal.notify_one();
    }
    void set(State s){
        std::lock_guard lock(mutex);
        if(stopping||status==State::Failed)throw Cancelled{};
        status=s;
    }
    bool start(){
        try{
            check(cfg.code.size()==6&&std::all_of(cfg.code.begin(),cfg.code.end(),[](char c){return c>='0'&&c<='9';}),"请输入六位房间码");
            check(cfg.port>=1024,"端口无效");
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
        struct Pending {Turn turn; Deadline sent;};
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
                check(flight.size()<=size_t(delay),"待确认帧过多");
                flight.push_back({t,Clock::now()});
                link.write(Keys,t.bytes(id),flight.back().sent+ioTimeout);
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
                auto batch=group.turn(id,p.turn,p.sent);
                deliver(batch,p.sent);
                flight.pop_front();
            }
        }
    }
    void deliver(const Batch& batch,Deadline start){
        auto us=elapsedUs(start);
        std::lock_guard lock(mutex);
        profile.networkUs+=us;++profile.turns;
        profile.slowestTurn=std::max(profile.slowestTurn,us);
        check(received.size()<=delay,"输入缓冲溢出");
        received.push_back(batch);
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
            received.resize(delay);status=State::Playing;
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
                group.barrier(t.kind,body,Clock::now()+ioTimeout,"结算结果不同步");
                group.barrier(Receipt,body,Clock::now()+ioTimeout,"仍有队友未确认结算");
                set(t.kind==Victory?State::Cleared:State::Defeated);
                return;
            }
            auto start=Clock::now();
            auto batch=group.turn(agreed.session,t);
            deliver(batch,start);
        }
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
            scene=std::move(game);ready=std::move(body);
            status=State::Ready;assetsReady=!defer;
            signal.notify_one();return true;
        }catch(Failure e){fail(e);}
        catch(...){fail({"无法载入本局地图或装备"});}
        return false;
    }

    bool step(Input input){
        if(!scene||finishing)return false;
        try{
            Batch inputs{};
            auto& world=scene->world;
            uint32_t next=world.ticks+1;
            {
                std::lock_guard lock(mutex);
                if(status!=State::Playing)return false;
                edges|=input.pressed;
                if(scheduled<next){
                    check(scheduled+1==next&&requests.size()<=delay,"本机帧序异常");
                    // Fingerprint the last committed tick every half second.
                    // The frame number is always checked, even between hashes.
                    uint64_t hash=world.ticks%30==0?scene->digest():0;
                    requests.push_back(Turn{next+delay,hash,native19::unpack(sanitize(input.down),sanitize(edges))});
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
            auto simStart=Clock::now();
            scene->advance(std::span(inputs).first(scene->size()));
            auto cost=elapsedUs(simStart);
            // Only the game thread touches these three fields.
            profile.physicsUs+=cost;++profile.updates;
            profile.slowestUpdate=std::max(profile.slowestUpdate,cost);
            check(uint32_t(world.ticks)==next,"共享世界时钟异常");
            int count=int(scene->size());
            bool alive=false;
            for(int i=0;i<count;++i)alive|=scene->player(i).hp>0;
            if(world.cleared||next>=sync20::maxTicks||!alive){
                check(!world.cleared||(world.completion.claimed==(1u<<count)-1&&world.completion.members==count&&
                      world.completion.owner>=0&&world.completion.owner<count&&
                      world.completion.frame==world.ticks),"联机结算不完整");
                finishing=true;
                std::lock_guard lock(mutex);
                requests.push_back(Turn{next,scene->digest(),{},world.cleared?Victory:Loss});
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
State Room::state()const{
    if(!p)return State::Idle;
    std::lock_guard lock(p->mutex);return p->status;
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
}
