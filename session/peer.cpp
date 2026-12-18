#include "peer.hpp"
#include <sys/socket.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <poll.h>
#include <cerrno>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <rex/system/xam/gameplay_datagram.h>
namespace p22::net {
using namespace rex::system::xam;
namespace {
void ensure(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
}
struct LocalPeer::Impl {
    int fd,role;
    std::unique_ptr<GameplayDatagramCipher> cipher;
    Bytes cached;
    uint32_t last=0;
    bool started=false;
    Impl(int socket,int participant):fd(socket),role(participant){
        ensure(fd>=3&&(role==0||role==1),"peer parameters");
        int type=0;socklen_t n=sizeof(type);
        ensure(!getsockopt(fd,SOL_SOCKET,SO_TYPE,&type,&n)&&type==SOCK_DGRAM,"requires UDP");
        sockaddr_in endpoints[2]{};
        for(int i=0;i<2;++i){
            auto& ep=endpoints[i];n=sizeof(ep);
            auto* addr=reinterpret_cast<sockaddr*>(&ep);
            int rc=i?getpeername(fd,addr,&n):getsockname(fd,addr,&n);
            ensure(rc==0&&n==sizeof(ep)&&ep.sin_family==AF_INET&&ep.sin_port&&
                   ep.sin_addr.s_addr==htonl(INADDR_LOOPBACK),"loopback only");
        }
        ensure(endpoints[0].sin_port!=endpoints[1].sin_port,"self peer");
        GameplayTrafficKey key{};GameplayLinkId link{};
        ensure(bool(std::cin.read(reinterpret_cast<char*>(key.data()),key.size())),"key input");
        ensure(bool(std::cin.read(reinterpret_cast<char*>(link.data()),link.size())),"link input");
        cipher=GameplayDatagramCipher::Create(key,link,uint8_t(role));
        ensure(bool(cipher),"cipher init");
    }
    void sendPacket(LocalPeer& stats,Bytes packet,bool resend){
        // Never reuse the previous ciphertext or nonce for retransmission.
        auto wire=cipher->Seal(packet);
        ensure(wire&&wire->size()==packet.size()+48,"seal");
        auto send=[&]{
            ensure(::send(fd,wire->data(),wire->size(),0)==ssize_t(wire->size()),"send failed");++stats.sent;
        };
        uint32_t seq=sync20::get32(packet,0);
        if(resend)++stats.retried;
        if(!resend&&seq>=1&&seq%7==uint32_t(1+role)){++stats.dropped;return;}
        if(!resend&&seq%7==4){wire->back()^=1;send();wire->back()^=1;}
        send();
        if(!resend&&seq%7==3)send();
    }
    std::optional<Bytes> receive(LocalPeer& stats,int timeout){
        pollfd f{fd,POLLIN,0};int n;
        do{n=poll(&f,1,timeout);}while(n<0&&errno==EINTR);
        if(n==0)return std::nullopt;
        ensure(n==1&&(f.revents&POLLIN),"peer closed");
        std::array<uint8_t,1200> wire{};Bytes raw;
        auto size=::recv(fd,wire.data(),wire.size(),0);
        ensure(size>0,"recv");
        if(!cipher->Open(View(wire).first(size_t(size)),raw)){
            ++stats.rejected;return Bytes{};
        }
        ++stats.opened;
        ensure(raw.size()>=4,"short application datagram");return raw;
    }
};
LocalPeer::LocalPeer(int fd,int role):link_(std::make_unique<Impl>(fd,role)){}
LocalPeer::~LocalPeer()=default;
Bytes LocalPeer::exchange(uint32_t seq,const Bytes& outgoing,bool final){
    auto& p=*link_;ensure(seq==(p.started?p.last+1:0)&&outgoing.size()<=1100,"out of sequence");
    Bytes msg;sync20::put32(msg,seq);msg.insert(msg.end(),outgoing.begin(),outgoing.end());
    // The initiator repeats a request on timeout. The responder can send its
    // cached answer to an earlier request, without re-running gameplay.
    if(!p.role)p.sendPacket(*this,msg,false);
    for(int tries=0;tries<180;++tries){
        auto data=p.receive(*this,p.role?12:6);
        if(!data){if(!p.role)p.sendPacket(*this,msg,true);continue;}
        if(data->empty())continue;
        auto received=sync20::get32(*data,0);
        if(received!=seq){
            if(p.role&&p.started&&received==p.last)p.sendPacket(*this,p.cached,true);
            continue;
        }
        if(p.role)p.sendPacket(*this,msg,false);
        p.cached=msg;p.last=seq;p.started=true;
        // Give the final answer a bounded retransmission interval.
        if(final&&p.role){
            for(int i=0;i<20;++i){
                auto retry=p.receive(*this,20);if(!retry)break;
                if(!retry->empty()&&sync20::get32(*retry,0)==seq)p.sendPacket(*this,p.cached,true);
            }
        }
        return Bytes(data->begin()+4,data->end());
    }
    throw std::runtime_error("peer timeout");
}
}
