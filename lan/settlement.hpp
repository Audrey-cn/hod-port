#pragma once
// Persistent two-phase settlement journal with idempotent reconciliation.
// A seat prepares a record before exchanging terminal barriers, commits only
// after the Commit barrier succeeds, and applies its personal reward at most
// once. After a disconnect at the Commit message a prepared record remains;
// when peers reconnect with a matching committed record it is finalized by
// reconciliation. Without such a peer record it stays pending/aborted: this is
// not an atomic cross-device commit under a network partition.
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace lan24 {
struct SettlementRecord {
    uint32_t session=0;
    int stage=0,members=0;
    bool hard=false;
    uint32_t ticks=0;
    uint64_t digest=0;
    uint32_t claimed=0;
    std::array<int,6> awards{-1,-1,-1,-1,-1,-1};
    // R4: persist the unconfirmed local result before the terminal barriers so
    // a crashed/disconnected seat can apply the exact reward after a network
    // reconnect without re-simulating. seat is the seat identity in this room.
    int seat=0,score=0,opened=0;
    uint32_t lootMask=0;
    std::string earned,localSlot;
    enum State:uint8_t {None,Prepared,Committed,Applied,Aborted};
    State state=None;
    static bool sameCompletion(const SettlementRecord& a,const SettlementRecord& b){
        if(a.session!=b.session||a.stage!=b.stage||a.hard!=b.hard||a.ticks!=b.ticks||
           a.digest!=b.digest||a.claimed!=b.claimed||a.members!=b.members)return false;
        for(int i=0;i<6;++i)if(a.awards[i]!=b.awards[i])return false;
        return true;
    }
};
inline const char* settlementStateName(uint8_t state){
    static const char* names[]={"none","prepared","committed","applied","aborted"};
    return state>4?"?":names[state];
}
inline std::string encodeSettlement(const SettlementRecord& r){
    std::string s="HOD_SETTLE 2\nsession="+std::to_string(r.session)+"\nstage="+std::to_string(r.stage)+
        "\nhard="+std::to_string(int(r.hard))+"\nticks="+std::to_string(r.ticks)+
        "\ndigest="+std::to_string(r.digest)+"\nmembers="+std::to_string(r.members)+
        "\nclaimed="+std::to_string(r.claimed)+"\nstate=";
    s+=settlementStateName(uint8_t(r.state));s+="\nawards=";
    for(int i=0;i<6;++i){if(i)s+=",";s+=std::to_string(r.awards[i]);}
    s+="\nseat="+std::to_string(r.seat)+"\nscore="+std::to_string(r.score)+
        "\nopened="+std::to_string(r.opened)+"\nloot="+std::to_string(r.lootMask)+
        "\nslot="+r.localSlot+"\nearned="+r.earned+"\n";
    return s;
}
inline bool decodeSettlement(std::string_view text,SettlementRecord& r){
    SettlementRecord out;
    bool hasHeader=false,hasSession=false,hasStage=false,hasHard=false,hasTicks=false,hasDigest=false,hasMembers=false,hasClaimed=false,hasState=false,hasAwards=false;
    size_t pos=0;
    while(pos<text.size()){
        size_t end=text.find('\n',pos);
        std::string_view line=text.substr(pos,end==std::string_view::npos?std::string_view::npos:end-pos);
        pos=end==std::string_view::npos?text.size():end+1;
        if(line.empty())continue;
        if(line=="HOD_SETTLE 1"||line=="HOD_SETTLE 2"){hasHeader=true;continue;}
        size_t eq=line.find('=');
        if(eq==std::string_view::npos)return false;
        auto key=line.substr(0,eq),val=line.substr(eq+1);
        auto num=[&](uint64_t& v)->bool{
            if(val.empty())return false;uint64_t n=0;
            for(char c:val){if(c<'0'||c>'9')return false;n=n*10+uint64_t(c-'0');}
            v=n;return true;
        };
        uint64_t n=0;
        if(key=="session"){if(!num(n)||n>0xffffffffu)return false;out.session=uint32_t(n);hasSession=true;}
        else if(key=="stage"){if(!num(n)||n>10)return false;out.stage=int(n);hasStage=true;}
        else if(key=="hard"){if(!num(n)||n>1)return false;out.hard=n!=0;hasHard=true;}
        else if(key=="ticks"){if(!num(n))return false;out.ticks=uint32_t(n);hasTicks=true;}
        else if(key=="digest"){if(!num(n))return false;out.digest=n;hasDigest=true;}
        else if(key=="members"){if(!num(n)||n<2||n>6)return false;out.members=int(n);hasMembers=true;}
        else if(key=="claimed"){if(!num(n)||n>63)return false;out.claimed=uint32_t(n);hasClaimed=true;}
        else if(key=="state"){
            if(val=="none")out.state=SettlementRecord::None;
            else if(val=="prepared")out.state=SettlementRecord::Prepared;
            else if(val=="committed")out.state=SettlementRecord::Committed;
            else if(val=="applied")out.state=SettlementRecord::Applied;
            else if(val=="aborted")out.state=SettlementRecord::Aborted;
            else return false;
            hasState=true;
        }else if(key=="awards"){
            size_t p=0;int i=0;
            while(i<6){
                size_t comma=val.find(',',p);
                auto part=val.substr(p,comma==std::string_view::npos?std::string_view::npos:comma-p);
                char* e=nullptr;std::string tmp(part);long v=std::strtol(tmp.c_str(),&e,10);
                if(!*tmp.c_str()||*e||v<-1||v>0x7fffffff)return false;
                out.awards[i++]=int(v);
                if(comma==std::string_view::npos)break;
                p=comma+1;
            }
            if(i!=6)return false;
            hasAwards=true;
        }else if(key=="seat"){
            if(!num(n)||n>5)return false;out.seat=int(n);
        }else if(key=="score"){
            if(!num(n)||n>0x7fffffffULL)return false;out.score=int(n);
        }else if(key=="opened"){
            if(!num(n)||n>32)return false;out.opened=int(n);
        }else if(key=="loot"){
            if(!num(n)||n>0xffffffffu)return false;out.lootMask=uint32_t(n);
        }else if(key=="slot"){
            if(val.size()>96||val.find_first_not_of("0123456789_p-")!=std::string_view::npos)return false;
            out.localSlot=std::string(val);
        }else if(key=="earned"){
            if(val.size()>8192)return false;
            for(char c:val)if(c<32||c>126)return false;
            out.earned=std::string(val);
        }
    }
    if(!(hasHeader&&hasSession&&hasStage&&hasHard&&hasTicks&&hasDigest&&hasMembers&&hasClaimed&&hasState&&hasAwards))return false;
    r=out;return true;
}
// A ledger file is an append-order journal of completion records (oldest to
// newest). decodeSettlement still parses a single record (v1/v2 compatible) and
// readSettlementFile returns the newest record, while the journal parser keeps
// every previously persisted completion so a later game never overwrites an
// earlier unclaimed record. Truncated/corrupt tail bytes never invalidate the
// complete records before them and are preserved beside the ledger as .bak
// before any rewrite (atomic temp+rename keeps the old file on write failure).
inline bool ledgerFieldLine(std::string_view line){
    size_t eq=line.find('=');
    if(eq==std::string_view::npos)return false;
    auto key=line.substr(0,eq);
    static constexpr std::array<std::string_view,16> keys={
        "session","stage","hard","ticks","digest","members","claimed","state",
        "awards","seat","score","opened","loot","slot","earned","x"};
    for(auto k:keys)if(key==k)return true;
    return false;
}
inline void parseSettlementJournal(std::string_view text,std::vector<SettlementRecord>& records,std::string& corrupt){
    records.clear();corrupt.clear();
    std::vector<std::string> blocks;
    std::string cur;
    bool inBlock=false;
    size_t p=0;
    while(p<text.size()){
        size_t end=text.find('\n',p);
        size_t len=(end==std::string_view::npos?text.size():end)-p;
        std::string_view line=text.substr(p,len);
        bool header=line=="HOD_SETTLE 1"||line=="HOD_SETTLE 2";
        bool partialHeader=!header&&line.rfind("HOD_SETTLE",0)==0;
        if(header||partialHeader){
            if(inBlock){blocks.push_back(cur);cur.clear();}
            cur.assign(line.data(),line.size());
            if(end!=std::string_view::npos)cur+='\n';
            inBlock=true;
            p=end==std::string_view::npos?text.size():end+1;
            continue;
        }
        if(inBlock){
            cur.append(line.data(),line.size());
            if(end!=std::string_view::npos)cur+='\n';
        }else if(!line.empty()){
            corrupt.append(line.data(),line.size());
            if(end!=std::string_view::npos)corrupt+='\n';
        }
        p=end==std::string_view::npos?text.size():end+1;
    }
    if(inBlock)blocks.push_back(cur);
    for(const auto& block:blocks){
        SettlementRecord rec;
        if(decodeSettlement(block,rec)){records.push_back(std::move(rec));continue;}
        // Salvage a complete prefix if only an unparsable trailing line was
        // appended; otherwise the whole incomplete block is corrupt tail.
        std::string prefix;
        size_t pos=0;
        bool broke=false;
        while(pos<block.size()){
            size_t end=block.find('\n',pos);
            std::string line=block.substr(pos,end==std::string::npos?std::string::npos:end-pos);
            bool first=prefix.empty();
            bool ok=line.empty()||(first&&(line=="HOD_SETTLE 1"||line=="HOD_SETTLE 2"))||ledgerFieldLine(line);
            if(!ok&&!first){broke=true;break;}
            prefix+=line;
            if(end!=std::string::npos)prefix+='\n';
            pos=end==std::string::npos?block.size():end+1;
        }
        SettlementRecord salvaged;
        if(broke&&decodeSettlement(prefix,salvaged)){
            records.push_back(std::move(salvaged));
            corrupt+=block.substr(prefix.size());
        }else corrupt+=block;
    }
}
inline bool decodeSettlementJournal(std::string_view text,SettlementRecord& out,std::vector<SettlementRecord>& records){
    std::string corrupt;
    parseSettlementJournal(text,records,corrupt);
    if(records.empty())return false;
    out=records.back();
    return true;
}
inline bool ledgerFileExists(const std::string& path){
    std::ifstream f(path,std::ios::binary);
    return bool(f);
}
inline bool backupLedgerBytes(const std::string& path,std::string_view raw){
    if(path.empty()||raw.empty())return true;
    std::string bak=path+".bak";
    for(int i=1;ledgerFileExists(bak);++i)bak=path+".bak."+std::to_string(i);
    auto tmp=bak+".tmp";
    {
        std::ofstream f(tmp,std::ios::trunc|std::ios::binary);
        if(!f)return false;
        f.write(raw.data(),std::streamsize(raw.size()));f.flush();
        if(!f)return false;
    }
    return std::rename(tmp.c_str(),bak.c_str())==0;
}
inline bool readSettlementJournalRaw(const std::string& path,std::vector<SettlementRecord>& records,std::string* corrupt=nullptr,std::string* raw=nullptr){
    std::ifstream f(path,std::ios::binary);if(!f)return false;
    std::string text((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
    if(raw)*raw=text;
    std::string bad;
    parseSettlementJournal(text,records,bad);
    if(corrupt)*corrupt=bad;
    return !records.empty();
}
inline bool readSettlementJournal(const std::string& path,std::vector<SettlementRecord>& records){
    return readSettlementJournalRaw(path,records);
}
inline bool readSettlementFile(const std::string& path,SettlementRecord& out){
    std::vector<SettlementRecord> records;
    if(!readSettlementJournal(path,records))return false;
    out=records.back();return true;
}
inline bool writeSettlementFile(const std::string& path,const SettlementRecord& r){
    if(path.empty())return false;
    auto tmp=path+".tmp";
    std::ofstream f(tmp,std::ios::trunc|std::ios::binary);
    if(!f)return false;
    auto text=encodeSettlement(r);f.write(text.data(),std::streamsize(text.size()));f.flush();
    if(!f)return false;f.close();
    return std::rename(tmp.c_str(),path.c_str())==0;
}
inline bool writeSettlementJournal(const std::string& path,const std::vector<SettlementRecord>& records){
    if(path.empty())return false;
    auto tmp=path+".tmp";
    std::ofstream f(tmp,std::ios::trunc|std::ios::binary);
    if(!f)return false;
    std::string text;
    for(size_t i=0;i<records.size();++i){
        if(i)text+="\n";
        text+=encodeSettlement(records[i]);
    }
    f.write(text.data(),std::streamsize(text.size()));f.flush();
    if(!f)return false;f.close();
    return std::rename(tmp.c_str(),path.c_str())==0;
}
struct SettlementLedger {
    std::string path;
    SettlementRecord rec;
    std::vector<SettlementRecord> history;
    SettlementLedger()=default;
    SettlementLedger(std::string p,SettlementRecord r):path(std::move(p)),rec(std::move(r)){}
    bool loadAll(){
        history.clear();
        if(path.empty())return false;
        SettlementRecord newest;
        if(!readSettlementJournal(path,history))return false;
        rec=newest=history.back();
        return true;
    }
    bool load(){return loadAll();}
    // Upsert this record into the existing on-disk journal without discarding
    // older completions. Atomic temp+rename keeps the old file on failure.
    bool save()const{
        if(path.empty())return false;
        std::vector<SettlementRecord> all;
        std::string corrupt,raw;
        readSettlementJournalRaw(path,all,&corrupt,&raw);
        if(!corrupt.empty()&&!backupLedgerBytes(path,raw))return false;
        bool replaced=false;
        for(auto& entry:all){
            if(SettlementRecord::sameCompletion(entry,rec)){entry=rec;replaced=true;break;}
        }
        if(!replaced)all.push_back(rec);
        if(!writeSettlementJournal(path,all))return false;
        return true;
    }
    bool prepare(const SettlementRecord& fresh){
        std::vector<SettlementRecord> existing;
        std::string corrupt,raw;
        if(!path.empty()){
            readSettlementJournalRaw(path,existing,&corrupt,&raw);
            if(!corrupt.empty()&&!backupLedgerBytes(path,raw))return false;
        }
        SettlementRecord r=fresh;r.state=SettlementRecord::Prepared;
        bool upserted=false;
        for(auto& entry:existing){
            if(SettlementRecord::sameCompletion(entry,fresh)){
                if(entry.state==SettlementRecord::Committed||entry.state==SettlementRecord::Applied){
                    // Never downgrade a completion that was already confirmed or
                    // paid by a stale retry.
                    history=existing;rec=entry;return save();
                }
                entry=r;upserted=true;break;
            }
        }
        if(!upserted)existing.push_back(r);
        history=existing;rec=r;
        return writeSettlementJournal(path,history);
    }
    bool commit(){
        if(rec.state!=SettlementRecord::Prepared&&rec.state!=SettlementRecord::Applied&&rec.state!=SettlementRecord::Committed)
            return false;
        if(rec.state==SettlementRecord::Prepared){rec.state=SettlementRecord::Committed;return save();}
        return true;
    }
    bool applyOnce(){
        if(rec.state!=SettlementRecord::Committed)return false;
        rec.state=SettlementRecord::Applied;return save();
    }
};
// Reconcile a local journal against peer journals after reconnect.
// Returns: 0 pending (no decision), 1 applied now, 2 already applied/no-op,
// 3 conflict (aborted, no reward). Peer records are any persisted states.
inline int reconcileSettlement(SettlementLedger& local,std::span<const SettlementRecord> peers,bool& conflict,bool allPeers=false){
    conflict=false;
    if(local.rec.state==SettlementRecord::None)return 0;
    bool matchCommitted=false,matchConflict=false;
    for(const auto& p:peers){
        if(p.session!=local.rec.session)continue;
        if(SettlementRecord::sameCompletion(local.rec,p)){
            if(p.state==SettlementRecord::Committed||p.state==SettlementRecord::Applied)matchCommitted=true;
        }else if(p.state==SettlementRecord::Committed||p.state==SettlementRecord::Applied){
            matchConflict=true;
        }
    }
    if(local.rec.state==SettlementRecord::Applied)return 2;
    if(local.rec.state==SettlementRecord::Committed){
        return local.applyOnce()?1:2;
    }
    if(local.rec.state==SettlementRecord::Prepared){
        if(matchConflict){local.rec.state=SettlementRecord::Aborted;local.save();conflict=true;return 3;}
        if(matchCommitted){
            local.rec.state=SettlementRecord::Applied;
            if(!local.save())return 0;
            return 1;
        }
        if(allPeers){
            // Every participant journal is present and none committed: safe to
            // abort. Without all peers we cannot distinguish a partition from
            // an aborted coordinator, so remain pending.
            local.rec.state=SettlementRecord::Aborted;local.save();
            return 4;
        }
        return 0; // still pending during partition/disconnect instant
    }
    return 0;
}
}
