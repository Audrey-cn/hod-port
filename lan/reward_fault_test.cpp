// Reward fault fixture: duplicate settlement and persistence-retry merge.
// Uses a loaded stage only to create a legal gold chest; no gameplay pass is
// claimed from this unit test (personal rewards are validated by probe/party).
#include "../campaign/scene.hpp"
#include "../lan/view.hpp"
#include "../lan/settlement.hpp"
#include <cstdio>
#include <iostream>
using namespace native19;
int main(){
    auto p=journey::start(3,false,journey::standard(3));
    int gold=-1;
    const auto& chests=p.bag.chests();
    for(size_t i=0;i<chests.size();++i)if(chests[i].type==4){gold=int(i);break;}
    if(gold<0){std::cout<<"reward fault missing gold chest\n";return 1;}
    auto chest=chests[gold];
    if(!p.bag.open(int(chest.x),int(chest.y))){std::cout<<"reward fault open failed\n";return 1;}
    reward23::Settlement s;
    if(!s.seal(1000,0,gold,2)){std::cout<<"reward fault seal failed\n";return 1;}
    p21::Pouch earned;
    s.award(0,earned,p.bag,p.gear,p.seed());
    int once=earned.total(),award=s.awards[0];
    bool awardOk=award>0&&once==1;
    s.award(0,earned,p.bag,p.gear,p.seed());
    bool duplicateOk=earned.total()==once&&s.awards[0]==award&&s.claimed==1;
    p21::Pouch viaPlay;
    p.completion=reward23::Settlement{};
    p.completion.seal(1000,0,gold,2);
    p.settleShare(0,viaPlay,p.gear);
    p.settleShare(0,viaPlay,p.gear);
    duplicateOk=duplicateOk&&viaPlay.total()==1&&p.completion.claimed==1;
    // Simulate Android saveRoom retry. Re-running merged with the same earned
    // pouch on top of already-persisted data would add it again; room.inc
    // caches the merged payload per completion so the retry reuses enc1.
    p21::Pouch stored,again;
    auto enc1=lan24::merged(stored,earned).encode();
    bool decoded=again.decode(enc1);
    auto enc2=lan24::merged(again,earned).encode();
    bool rawMergeDuplicate=decoded&&enc2!=enc1;
    // Persistent ledger duplicate application and reconciliation:
    // committed record applies exactly once; a second apply is refused.
    const std::string seatPath="private/reward_ledger_seat.ledger";
    const std::string peerPath="private/reward_ledger_peer.ledger";
    lan24::SettlementRecord base;
    base.session=12345;base.stage=3;base.hard=false;base.ticks=2691;base.digest=0x220eULL;
    base.members=6;base.claimed=63;base.awards={852004,262336,196717,393221,851968,196651};
    lan24::SettlementLedger local{seatPath,{}};
    local.prepare(base);local.commit();
    bool firstApply=local.applyOnce();
    bool secondApply=local.applyOnce();
    bool ledgerReloaded=lan24::readSettlementFile(seatPath,base);
    bool duplicateBlocked=firstApply&&!secondApply&&ledgerReloaded&&
        base.state==lan24::SettlementRecord::Applied;
    // Prepared seat (Commit message lost) reconciles once from a committed peer.
    lan24::SettlementLedger pending{peerPath,{}};
    pending.prepare(base);
    lan24::SettlementRecord peer=base;peer.state=lan24::SettlementRecord::Applied;
    bool conflict=false;
    int firstReconcile=lan24::reconcileSettlement(pending,std::span<const lan24::SettlementRecord>(&peer,1),conflict,true);
    int secondReconcile=lan24::reconcileSettlement(pending,std::span<const lan24::SettlementRecord>(&peer,1),conflict,true);
    bool reconcileOk=firstReconcile==1&&secondReconcile==2&&pending.rec.state==lan24::SettlementRecord::Applied&&!conflict;
    std::remove(seatPath.c_str());std::remove(peerPath.c_str());
    std::cout<<"reward_fault award_ok="<<awardOk
             <<" duplicate_award_same_result="<<duplicateOk
             <<" settled_total="<<viaPlay.total()
             <<" raw_merge_retry_duplicates="<<rawMergeDuplicate
             <<" save_payload_cache=room.inc"
             <<" ledger_duplicate_blocked="<<duplicateBlocked
             <<" ledger_reconcile_once="<<reconcileOk<<"\n";
    return awardOk&&duplicateOk&&duplicateBlocked&&reconcileOk?0:1;
}
