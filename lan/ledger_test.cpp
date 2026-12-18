// R6 durable journal checks: multiple completions are preserved, a truncated
// tail never loses the complete records before it, the original bytes are
// preserved in a backup before rewriting, and a leftover truncated .tmp never
// affects the live ledger.
#include "settlement.hpp"
#include <cstdio>
#include <fstream>
#include <iostream>
using namespace lan24;
static SettlementRecord rec(uint32_t session,uint32_t ticks,int stage=3,uint32_t award=196651){
    SettlementRecord r;
    r.session=session;r.stage=stage;r.hard=false;r.ticks=ticks;r.digest=0xabc000+session;
    r.members=6;r.claimed=63;r.awards={852004,262336,196717,393221,851968,int(award)};
    r.seat=5;r.score=1;r.opened=1;r.lootMask=1;
    r.localSlot="_p22_3_1_51_551_1551";r.earned="P21/"+std::to_string(award)+"=1";
    return r;
}
static std::string slurp(const std::string& path){
    std::ifstream f(path,std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
}
int main(){
    const std::string path="private/r6_ledger_journal.ledger";
    const std::string tmp=path+".tmp";
    std::remove(path.c_str());std::remove(tmp.c_str());
    std::remove((path+".bak").c_str());std::remove((path+".bak.1").c_str());
    bool ok=true;
    auto fail=[&](const char* what){std::cerr<<"FAIL "<<what<<"\n";ok=false;};
    SettlementLedger led{path,{}};
    if(!led.prepare(rec(101,2691)))fail("prepare1");
    if(!led.commit())fail("commit1");
    if(!led.applyOnce())fail("apply1");
    // game2 prepared (unclaimed)
    if(!led.prepare(rec(102,2691,3,196652)))fail("prepare2");
    std::vector<SettlementRecord> all;
    if(!readSettlementJournal(path,all)||all.size()!=2||all[0].state!=SettlementRecord::Applied||all[1].state!=SettlementRecord::Prepared)
        fail("multi preserve");
    // Append truncated third record after two complete records.
    {
        std::string raw=slurp(path);
        raw+="HOD_SETTLE 2\nsession=103\nstage=3\nhard=0\nticks=2691\ndigest=1\n";
        std::ofstream f(path,std::ios::trunc|std::ios::binary);f<<raw;
    }
    if(!readSettlementJournal(path,all)||all.size()!=2||all[0].session!=101||all[1].session!=102)
        fail("truncated tail preserved complete prefix");
    SettlementLedger led2{path,{}};
    if(!led2.prepare(rec(104,2691,3,196653)))fail("prepare after truncated tail");
    std::string bak=slurp(path+".bak");
    if(bak.find("session=103")==std::string::npos)fail("corrupt original bytes backed up");
    if(!readSettlementJournal(path,all)||all.size()!=3||all[0].session!=101||all[1].session!=102||all[2].session!=104)
        fail("valid records plus new after repair");
    // Corrupt-only file must be preserved in a non-overlapping backup.
    {
        std::string junk="HOD_SETTLE 2\nsession=999\nbroken tail";
        std::ofstream f(path,std::ios::trunc|std::ios::binary);f<<junk;
    }
    SettlementLedger led3{path,{}};
    if(!led3.prepare(rec(105,2691,3,196654)))fail("prepare over corrupt-only");
    if(slurp(path+".bak.1").find("session=999")==std::string::npos)fail("corrupt-only original preserved");
    if(slurp(path+".bak").find("session=103")==std::string::npos)fail("earlier backup not overwritten");
    if(!readSettlementJournal(path,all)||all.size()!=1||all[0].session!=105)fail("new journal after corrupt-only");
    // Truncated leftover .tmp must not affect live ledger.
    {
        std::string raw=slurp(path);
        std::ofstream f(tmp,std::ios::trunc|std::ios::binary);f<<"HOD_SETTLE 2\nsession=888\npartial";
        SettlementLedger led4{path,{}};
        if(!led4.load()||led4.rec.session!=105)fail("tmp ignored on load");
        led4.rec.state=SettlementRecord::Prepared;
        if(!led4.commit()||led4.rec.state!=SettlementRecord::Committed)fail("save updates live ledger");
        if(slurp(path).find("session=888")!=std::string::npos)fail("tmp not merged into live ledger");
        if(slurp(path).find("session=105")==std::string::npos)fail("live ledger still valid after tmp overwrite");
    }
    std::remove(path.c_str());std::remove(tmp.c_str());
    std::remove((path+".bak").c_str());std::remove((path+".bak.1").c_str());
    std::cout<<"ledger_test journal_multi="<<(ok?1:0)<<" truncated_tail_preserved="<<(ok?1:0)
             <<" original_backup_unique="<<(ok?1:0)<<" tmp_isolated="<<(ok?1:0)<<"\n";
    return ok?0:1;
}
