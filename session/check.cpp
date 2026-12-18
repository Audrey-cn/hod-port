#include "frames.hpp"
#include "profile.hpp"
#include <cassert>
#include <iostream>
using namespace p22::net;
static void recalc(Bytes& b){
    b.resize(b.size()-4);sync20::put32(b,sync20::crc(b));
}
int main(){
    HashWindow h;
    using C=HashWindow::Check;
    assert(h.compare(0,1)==C::Pending);
    h.append(0,123);
    assert(h.compare(0,123)==C::Equal&&h.compare(1,45)==C::Pending);
    try{h.append(2,1);assert(false);}catch(const std::invalid_argument&){}
    Party party{19,3,0x9876543210ffULL,264,true,6};
    party.players[5]={0xf02,{0x80000000,1},{0x9000},0x10000000ffff0001ULL};
    auto bytes=encodeParty(party);
    assert(bytes.size()==568 && decodeParty(bytes)==party);
    for(size_t n=0;n<bytes.size();++n)assert(!decodeParty(View(bytes).first(n)));
    for(int i:{0,3,22,23}){
        auto bad=bytes;bad[i]=255;recalc(bad);assert(!decodeParty(bad));
    }
    auto bad=bytes;bad.push_back(0);assert(!decodeParty(bad));
    bad=bytes;bad[80]^=1;assert(!decodeParty(bad));
    Lockstep q(party);
    assert(q.submit(6,1,1)==Result::malformed);
    assert(q.submit(0,1,8)==Result::malformed);
    assert(q.submit(0,129,1)==Result::ahead);
    assert(q.submit(4,2,skill|1)==Result::accepted);
    assert(q.submit(4,2,skill|1)==Result::duplicate);
    assert(q.submit(4,2,1)==Result::conflict);
    Batch b{1,123,63,2};
    b.rows[0][4]=skill;
    auto data=b.encode(party);
    for(size_t i=0;i<data.size();++i)assert(insert(q,h,63,View(data).first(i))!=Result::accepted);
    assert(insert(q,h,62,data)==Result::foreign);
    assert(insert(q,h,63,data)==Result::conflict&&!q.ready());
    assert(q.check(0,1,0)==Result::accepted);
    assert(!q.ready());
    b.rows[1][4]=skill|1;
    b.previousHash=345;assert(insert(q,h,63,b.encode(party))==Result::conflict&&!q.ready());
    b.previousHash=123;data=b.encode(party);
    auto broken=data;broken[23]^=1;
    assert(insert(q,h,63,broken)==Result::damaged);
    broken=data;broken[22]=192;recalc(broken);
    assert(insert(q,h,63,broken)==Result::malformed);
    assert(insert(q,h,63,data)==Result::accepted&&q.ready());
    assert(insert(q,h,63,data)==Result::duplicate);
    auto f=q.take();assert(f.pressed[4]==skill&&f.tick==1);
    assert(q.take().pressed[4]==1&&!q.ready()&&insert(q,h,63,data)==Result::stale);
    for(Tick t=1;t<260;++t){
        h.append(t,t+11);
        if(t>=3){
            for(uint8_t slot=0;slot<5;++slot)q.submit(slot,t,1);
            assert(!q.ready());q.submit(5,t,0);assert(q.take().tick==t);
        }
    }
    assert(h.compare(131,142)==C::Expired&&h.compare(132,143)==C::Equal&&h.compare(259,111)==C::Different);
    Recording tape{party,{f.down},456};auto raw=tape.encode();
    assert(Recording::decode(party,raw)->terminal==456);
    for(int i=0;i<8;++i){
        auto p=party;
        switch(i){
            case 0:p.session++;break;
            case 1:p.players[2].skills[3]++;break;
            case 2:p.hard=!p.hard;break;
            case 3:p.revision++;break;
            case 4:p.players[5].equipment[0]++;break;
            case 5:p.players[0].hero++;break;
            case 6:p.stage++;break;
            case 7:p.content++;break;
        }
        assert(!Recording::decode(p,raw));
    }
    for(size_t i=0;i<raw.size();++i)assert(!Recording::decode(party,View(raw).first(i)));
    raw.back()^=1;assert(!Recording::decode(party,raw));
    // P27 R4: skill upgrade tier in the reserved skills[2] word. Level 0
    // keeps legacy profile bytes/digest; nonzero tiers round-trip through
    // profile and party wire; out-of-range tiers and mismatched digests are
    // rejected atomically without modifying the caller's Loadout.
    {
        roster22::Loadout gear;assert(gear.reset(0));
        Party one{7,23,roster22::contentHash,1,false,1};
        one.players[0]=describe(gear);
        assert(one.players[0].skills[profileLevelSlot]==0);
        auto raw0=encodeParty(one);
        assert(raw0.size()==28+90);
        assert(decodeParty(raw0)==one);
        roster22::Loadout legacy;
        assert(restore(one.players[0],legacy)&&legacy.skillLevel()==0&&legacy.digest()==gear.digest());
        for(int level=0;level<=8;++level){
            roster22::Loadout lv=gear;assert(lv.setSkillLevel(level));
            one.players[0]=describe(lv);
            assert(one.players[0].skills[profileLevelSlot]==uint32_t(level));
            auto wire=encodeParty(one);
            assert(wire.size()==raw0.size());
            auto decoded=decodeParty(wire);
            assert(decoded&&*decoded==one);
            roster22::Loadout out;
            assert(restore(decoded->players[0],out));
            assert(out.skillLevel()==level&&out.digest()==lv.digest());
            if(level==0)assert(wire==raw0);
        }
        // A tier cannot be smuggled into a legacy profile without its
        // 0x534C564C digest tag; tampering is rejected.
        auto tampered=describe(gear);
        tampered.skills[profileLevelSlot]=8;
        roster22::Loadout keep;assert(keep.reset(3));const auto before=keep.digest();
        for(uint32_t badLevel:{9u,10u,0xffffffffu}){
            auto bad=one.players[0];bad.skills[profileLevelSlot]=badLevel;
            assert(!restore(bad,keep)&&keep.digest()==before);
        }
        assert(!restore(tampered,keep)&&keep.digest()==before);
        auto reserved=one.players[0];reserved.skills[3]=1;
        assert(!restore(reserved,keep)&&keep.digest()==before);
        // Batch restore is all-or-nothing when one seat carries a bad tier.
        Party mixed{8,24,roster22::contentHash,2,false,2};
        mixed.players[0]=describe(gear);
        roster22::Loadout high=gear;assert(high.setSkillLevel(8));
        mixed.players[1]=describe(high);
        std::array<roster22::Loadout,maxPlayers> slots{};
        assert(restore(mixed,slots)&&slots[0].skillLevel()==0&&slots[1].skillLevel()==8);
        mixed.players[1].skills[profileLevelSlot]=9;
        slots[0]=keep;assert(!restore(mixed,slots)&&slots[0].digest()==before);
    }
    std::cout<<"codec=ok rejection=8/8 recording=ok rows=259 mask_conflict=atomic hash_window=128 six_slots=ok skill_level=0..8-legacy\n";
}
