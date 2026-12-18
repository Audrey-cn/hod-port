// Transport exercise without a game. See replicas.cpp for the actual Play test.
#include "peer.hpp"
#include "profile.hpp"
#include "../roster/loadout.hpp"
#include <iostream>
using namespace p22::net;
void verify(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
int main(int argc,char** argv)try{
    verify(argc==7,"arguments");
    int role=std::stoi(argv[1]);
    LocalPeer peer(std::stoi(argv[2]),role);
    Party p{1,22,roster22::contentHash,0,false,6};
    bool mismatch=std::stoi(argv[6])!=0;
    std::array<roster22::Loadout,6> gear{};
    std::array<int,6> mp{};
    for(int i=0;i<6;++i){
        auto& g=gear[i];
        verify(g.reset(i*2),"hero");
        mp[i]=100;
        if(i==0)verify(g.cycle(0,1),"weapon cycle");
        p.players[i]=describe(g);
    }
    std::array<roster22::Loadout,maxPlayers> other{};
    verify(restore(p,other),"profile restore");
    auto before=other.front().digest();
    Party corrupt=p;
    corrupt.players[0]=describe(roster22::Loadout{});
    corrupt.players[5].skills[0]=UINT32_MAX;
    verify(!restore(corrupt,other)&&other.front().digest()==before,"invalid slot must be atomic");
    corrupt=p;
    corrupt.players[1].equipment[2]=777;
    verify(!restore(corrupt,other),"unexpected reserved field");
    corrupt=p;
    corrupt.players[3].profile^=1;
    verify(!restore(corrupt,other),"profile fingerprint");
    if(mismatch&&role)p.revision++;
    auto remote=decodeParty(peer.exchange(0,encodeParty(p)));
    if(mismatch){
        verify(remote&&*remote!=p,"party gate");
        std::cout<<"mismatch_rejected=1 steps=0\n";return 0;
    }
    verify(remote&&*remote==p,"party match");
    uint8_t owns=role?42:21;
    Lockstep state(p);HashWindow window;
    uint64_t chain=p.content;window.append(0,chain);
    for(uint32_t seq=1;seq<=20;++seq){
        const auto start=state.expected();
        Batch b{start,chain,owns,12};
        for(int i=0;i<6;++i)if(owns&(1u<<i))b.rows[i][i]=skill;
        auto data=b.encode(p);verify(insert(state,window,owns,data)==Result::accepted,"own");
        auto foreign=peer.exchange(seq,data);
        verify(insert(state,window,uint8_t(63^owns),foreign)==Result::accepted,"received");
        for(int n=0;n<12;++n){
            auto frame=state.take();
            for(int i=0;i<6;++i){
                gear[i].tick();
                if(frame.pressed[i]&skill)gear[i].cast(mp[i]);
                chain=(chain^gear[i].digest()^uint32_t(mp[i]))*0x100000001b3ULL;
            }
            window.append(frame.tick,chain);
        }
    }
    Bytes check;put64(check,chain);verify(peer.exchange(21,check,true)==check,"terminal");
    verify(peer.dropped&&peer.retried&&peer.rejected,"fault injection");
    std::cout<<"transport_only=1 players=6 steps=240 digest="<<std::hex<<chain<<std::dec
             <<" sent="<<peer.sent<<" opened="<<peer.opened<<" loss="<<peer.dropped
             <<" resends="<<peer.retried<<" rejected="<<peer.rejected<<"\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
