// Offline reconciliation helper: reads per-seat persisted journals and runs
// idempotent recovery, reporting instant vs recovered committed counts.
#include "settlement.hpp"
#include <iostream>
#include <vector>
int main(int argc,char** argv){
    if(argc<2)return 2;
    std::vector<std::string> paths(argv+1,argv+argc);
    std::vector<lan24::SettlementRecord> recs(paths.size());
    int loaded=0,prepared=0,committed=0,applied=0,aborted=0;
    for(size_t i=0;i<paths.size();++i){
        if(!lan24::readSettlementFile(paths[i],recs[i]))continue;
        ++loaded;
        if(recs[i].state==lan24::SettlementRecord::Prepared)++prepared;
        if(recs[i].state==lan24::SettlementRecord::Committed)++committed;
        if(recs[i].state==lan24::SettlementRecord::Applied)++applied;
        if(recs[i].state==lan24::SettlementRecord::Aborted)++aborted;
    }
    std::cout<<"instant loaded="<<loaded<<" prepared="<<prepared<<" committed="<<committed
             <<" applied="<<applied<<" aborted="<<aborted<<std::endl;
    int newlyApplied=0,conflicts=0,pending=0,already=0,abortedNow=0;
    bool allPeers=false;
    if(loaded>0){
        allPeers=true;
        for(size_t i=0;i<paths.size();++i)if(recs[i].state==lan24::SettlementRecord::None)allPeers=false;
        int members=0;for(size_t i=0;i<paths.size();++i)if(recs[i].state!=lan24::SettlementRecord::None)members=recs[i].members;
        if(loaded<members)allPeers=false;
    }
    for(size_t i=0;i<paths.size();++i){
        if(recs[i].state==lan24::SettlementRecord::None)continue;
        lan24::SettlementLedger led{paths[i],recs[i]};
        bool conflict=false;
        std::vector<lan24::SettlementRecord> peers;
        for(size_t j=0;j<recs.size();++j)if(j!=i)peers.push_back(recs[j]);
        int r=lan24::reconcileSettlement(led,peers,conflict,allPeers);
        if(r==1)++newlyApplied; else if(r==2)++already; else if(r==3)++conflicts; else if(r==4)++abortedNow; else ++pending;
    }
    std::cout<<"after_reconnect applied_now="<<newlyApplied<<" already="<<already
             <<" pending="<<pending<<" conflicts="<<conflicts<<" aborted_now="<<abortedNow<<std::endl;
    // Second pass over re-read files must be a no-op (idempotent duplicate check).
    std::vector<lan24::SettlementRecord> recs2(paths.size());
    int applied2=0,new2=0,prep2=0,aborted2=0;
    for(size_t i=0;i<paths.size();++i){
        if(!lan24::readSettlementFile(paths[i],recs2[i]))continue;
        if(recs2[i].state==lan24::SettlementRecord::Applied)++applied2;
        if(recs2[i].state==lan24::SettlementRecord::Prepared)++prep2;
        if(recs2[i].state==lan24::SettlementRecord::Aborted)++aborted2;
        lan24::SettlementLedger led{paths[i],recs2[i]};
        bool conflict=false;std::vector<lan24::SettlementRecord> peers;
        for(size_t j=0;j<recs2.size();++j)if(j!=i)peers.push_back(recs2[j]);
        if(lan24::reconcileSettlement(led,peers,conflict,allPeers)==1)++new2;
    }
    std::cout<<"recheck applied="<<applied2<<" prepared="<<prep2<<" aborted="<<aborted2
             <<" new_applied="<<new2<<" duplicate_applied="<<(new2==0?0:1)<<std::endl;
    return conflicts?1:0;
}
