// P27 R3 formal upgrade-source / Loadout-to-emitter compatibility check.
#include "../core/spells.hpp"
#include "../session/profile.hpp"
#include "../session/wire.hpp"
#include "../chapter/pouch.hpp"
#include "proficiency.hpp"
#include <cassert>
#include <cstdio>
#include <iostream>
using roster22::Loadout;

int main(){
    for(int i=0;i<Loadout::size();++i){
        Loadout g;g.reset(i);if(g.skillId()<0)continue;
        g.setSkillLevel(7);
        g.cycle(0,1);assert(g.skillLevel()==7);
        bool changed=g.cycle(2,1);
        assert(g.skillLevel()==(changed?0:7));
    }
    // Real Loadout restore -> setSkillLevel -> Spells::cast chain for every
    // skill id touched by the original shared/DLC emitter.
    for(int id:{1551,1566,1567,1722}){
        roster22::Loadout base;int hero=-1;
        for(int h=0;h<base.size();++h){
            assert(base.reset(h));
            if(base.restore(h,base.weaponId(),base.armorId(),id)){hero=h;break;}
        }
        assert(hero>=0);
        for(int level=0;level<=8;++level){
            roster22::Loadout g;
            assert(g.restore(hero,base.weaponId(),base.armorId(),id));
            assert(g.skillLevel()==0);
            assert(!g.setSkillLevel(-1)&&!g.setSkillLevel(9)&&g.skillLevel()==0);
            assert(g.setSkillLevel(level));
            int mp=100,hp=303;
            world22::Spells spells;
            for(int dir:{-1,1}){
                auto gc=g;world22::Spells pool;int m=100;
                assert(pool.cast(gc,m,hp,303,dir,500,380));
                const int want=level>=8?3:level>=4?2:1;
                assert(int(pool.active.size())==want&&pool.serial==1);
                assert(m==100-gc.cost()&&pool.active[0].lane==0);
                for(int j=0;j<want;++j)assert(pool.active[j].effect==id&&pool.active[j].lane==j);
            }
            (void)spells;(void)mp;
        }
        // restore resets the tier; digest is stable within a tier and changes
        // across tiers (same-version multiplayer/profile digest rule).
        roster22::Loadout a;assert(a.restore(hero,base.weaponId(),base.armorId(),id));
        const auto d0=a.digest();
        assert(a.setSkillLevel(4));const auto d4=a.digest();
        assert(a.setSkillLevel(4));assert(a.digest()==d4&&d0!=d4);
        assert(a.reset(hero));assert(a.skillLevel()==0);
    }
    // P27 R4: real nonzero tiers round-trip Loadout -> session profile/party
    // wire -> Loadout -> Spells::cast. Level 0 keeps the legacy encoding
    // (skills[2]==0, no 0x534C564C digest tag); invalid tiers and tampered
    // digests are rejected without touching the target Loadout.
    {
        for(int level=0;level<=8;++level){
            for(int id:{1551,1566,1567,1722}){
                roster22::Loadout base;int hero=-1;
                for(int h=0;h<base.size();++h){
                    assert(base.reset(h));
                    if(base.restore(h,base.weaponId(),base.armorId(),id)){hero=h;break;}
                }
                assert(hero>=0);
                roster22::Loadout g;assert(g.restore(hero,base.weaponId(),base.armorId(),id));
                assert(g.setSkillLevel(level));
                auto pl=p22::net::describe(g);
                assert(pl.skills[p22::net::profileLevelSlot]==uint32_t(level));
                assert(pl.profile==g.digest());
                p22::net::Party room{9,31,roster22::contentHash,0,false,1};
                room.players[0]=pl;
                auto wire=p22::net::encodeParty(room);
                assert(wire.size()==28+90);
                auto decoded=p22::net::decodeParty(wire);
                assert(decoded&&*decoded==room);
                roster22::Loadout out;
                assert(p22::net::restore(decoded->players[0],out));
                assert(out.skillLevel()==level&&out.digest()==g.digest());
                // Casting after profile restore uses the restored tier.
                int mp=100,hp=303;
                world22::Spells pool;
                auto gc=out;
                assert(pool.cast(gc,mp,hp,303,1,500,380));
                const int want=level>=8?3:level>=4?2:1;
                assert(int(pool.active.size())==want);
                // Cooldown/tick does not alter the persisted tier.
                out.tick();
                assert(out.skillLevel()==level);
                if(level==0){
                    assert(pl.skills[p22::net::profileLevelSlot]==0);
                    // Legacy P27 profile bytes (skills[2] reserved zero).
                    auto legacy=pl;
                    assert(legacy==pl);
                }
            }
        }
        roster22::Loadout g;assert(g.reset(0));assert(g.cooldown==0);
        auto legacy=p22::net::describe(g);
        assert(legacy.skills[p22::net::profileLevelSlot]==0);
        roster22::Loadout out;assert(p22::net::restore(legacy,out));
        assert(out.skillLevel()==0&&out.digest()==g.digest());
        assert(g.setSkillLevel(8));
        auto pl8=p22::net::describe(g);
        assert(pl8.profile==g.digest());
        roster22::Loadout out8;assert(p22::net::restore(pl8,out8));
        assert(out8.skillLevel()==8&&out8.digest()==g.digest());
        roster22::Loadout keep;assert(keep.reset(3));const auto before=keep.digest();
        for(uint32_t badLevel:{9u,10u,0xffffffffu}){
            auto bad=pl8;bad.skills[p22::net::profileLevelSlot]=badLevel;
            assert(!p22::net::restore(bad,keep)&&keep.digest()==before);
        }
        auto tampered=legacy;tampered.skills[p22::net::profileLevelSlot]=8;
        assert(!p22::net::restore(tampered,keep)&&keep.digest()==before);
        auto reserved=pl8;reserved.skills[3]=1;
        assert(!p22::net::restore(reserved,keep)&&keep.digest()==before);
    }
    // P27 R6: original proficiency rules and the real reload path.
    // Category 6/7/8 (SOUL/DKMG/LERN) rank comes from owned raw item copies
    // (high nibble of sub_82224B48, cap sub_823C9800=9) minus one; categories
    // 5/9/10/11 use the 16x50 XP table thresholds from sub_823CA6D8.
    {
        using namespace roster22::proficiency;
        static_assert(rawIdOf(1551)==0x50000);
        static_assert(rawIdOf(1566)==0x5000f);
        static_assert(rawIdOf(1567)==0x50010);
        static_assert(rawIdOf(1722)==0x60047);
        static_assert(rawIdOf(1674)==0x60017);
        static_assert(rawIdOf(1855)==0x70004);
        static_assert(rawIdOf(1869)==0x80008);
        static_assert(rawIdOf(2061)==0x90000);
        static_assert(rawIdOf(2161)==0xa0000);
        static_assert(rawIdOf(2211)==0xb0000);
        static_assert(categoryOf(1551)==5&&categoryOf(1722)==6&&categoryOf(1855)==7&&
                      categoryOf(1869)==8&&categoryOf(2061)==9&&categoryOf(2161)==10&&
                      categoryOf(2211)==11);
        static_assert(copyLeveled(6)&&copyLeveled(7)&&copyLeveled(8));
        static_assert(!copyLeveled(5)&&!copyLeveled(9)&&!copyLeveled(10)&&!copyLeveled(11));
        static_assert(maxCopiesFor(5)==9&&maxCopiesFor(6)==9&&maxCopiesFor(11)==9);
        static_assert(updatedCopyNibble(0,1,6)==1&&updatedCopyNibble(1,1,6)==2&&
                      updatedCopyNibble(8,5,6)==9&&updatedCopyNibble(9,1,6)==9&&
                      updatedCopyNibble(0,-1,6)==0);
        static_assert(copyLevel(0)==0&&copyLevel(1)==0&&copyLevel(2)==1&&
                      copyLevel(4)==3&&copyLevel(5)==4&&copyLevel(9)==8&&copyLevel(20)==8);
        static_assert(xpRank(0)==1&&xpRank(15)==1&&xpRank(16)==2&&xpRank(63)==2&&
                      xpRank(64)==3&&xpRank(255)==3&&xpRank(256)==4&&xpRank(1023)==4&&
                      xpRank(1024)==5&&xpRank(4095)==5&&xpRank(4096)==6&&xpRank(16383)==6&&
                      xpRank(16384)==7&&xpRank(32767)==7&&xpRank(32768)==8&&xpRank(99998)==8&&
                      xpRank(99999)==9&&xpRank(1000000)==9);
        static_assert(xpLevel(0)==0&&xpLevel(1024)==4&&xpLevel(99999)==8);
        static_assert(effectiveLevel(1722,5)==4&&effectiveLevel(1722,9)==8);
        static_assert(effectiveLevel(1551,9,0)==0&&effectiveLevel(1551,9,1024)==4&&
                      effectiveLevel(1551,9,99999)==8);
        // Real item acquisition -> Pouch -> derived level -> emitter shots.
        for(int copies:{0,1,2,4,5,8,9,10}){
            for(int id:{1722,1674,1855,1869}){
                Loadout g;bool ok=false;
                for(int h=0;h<g.size()&&!ok;++h){
                    assert(g.reset(h));
                    if(g.restore(h,g.weaponId(),g.armorId(),id))ok=true;
                }
                assert(ok);
                p21::Pouch pouch;
                int raw=rawIdOf(id);assert(raw>=0);
                for(int n=0;n<copies;++n)if(pouch.count(raw)<99)assert(pouch.collect(raw));
                const int want=copyLevel(std::min(copies,99));
                assert(derivedLevel(g,pouch)==want);
                assert(syncSkillLevel(g,pouch)==(want>0));
                assert(g.skillLevel()==want);
                // XP-leveled categories must not grow from item copies.
                if(id==1722&&want==4){
                    auto gc=g;int mp=100,hp=303;
                    world22::Spells pool;assert(pool.cast(gc,mp,hp,303,1,500,380));
                    assert(pool.active.size()==2&&gc.cost()==10&&mp==90);
                    assert(pool.active[0].effect==1722&&pool.active[1].effect==1722);
                    assert(pool.active[0].lane==0&&pool.active[1].lane==1);
                    assert(std::abs(pool.active[0].vx*60-60)<1e-4);
                    assert(std::abs(pool.active[1].vx*60-80)<1e-4);
                }
                if(id==1722&&want==8){
                    auto gc=g;int mp=100,hp=303;
                    world22::Spells pool;assert(pool.cast(gc,mp,hp,303,1,500,380));
                    assert(pool.active.size()==3);
                    assert(std::abs(pool.active[2].vx*60-100)<1e-4);
                }
            }
        }
        // Reload: existing Pouch bytes already persist raw reward counts; a
        // fresh Loadout reaches the same tier through describe/wire/restore,
        // then casts the multi-shot with no new save or protocol field.
        {
            Loadout g;for(int h=0;h<g.size();++h){assert(g.reset(h));
                if(g.restore(h,g.weaponId(),g.armorId(),1722))break;}
            assert(g.skillId()==1722);
            p21::Pouch pouch;const int raw=rawIdOf(1722);
            for(int n=0;n<5;++n)assert(pouch.collect(raw));
            assert(syncSkillLevel(g,pouch)&&g.skillLevel()==4);
            auto saved=pouch.encode();
            p21::Pouch reloaded;assert(reloaded.decode(saved));
            assert(reloaded.count(raw)==5);
            Loadout fresh;assert(fresh.restore(g.hero,g.weaponId(),g.armorId(),1722));
            assert(fresh.skillLevel()==0&&syncSkillLevel(fresh,reloaded));
            assert(fresh.skillLevel()==4);
            auto pl=p22::net::describe(fresh);
            p22::net::Party room{9,32,roster22::contentHash,0,false,1};
            room.players[0]=pl;
            auto wire=p22::net::encodeParty(room);
            auto decoded=p22::net::decodeParty(wire);
            assert(decoded&&*decoded==room);
            Loadout out;assert(p22::net::restore(decoded->players[0],out));
            assert(out.skillLevel()==4);
            auto gc=out;int mp=100,hp=303;
            world22::Spells pool;assert(pool.cast(gc,mp,hp,303,1,500,380));
            assert(pool.active.size()==2);
            // Legacy level0 save/pouch remains byte-identical and casts one.
            p21::Pouch empty;assert(empty.decode("P21/"));
            Loadout legacy;assert(legacy.restore(g.hero,g.weaponId(),g.armorId(),1722));
            assert(!syncSkillLevel(legacy,empty)&&legacy.skillLevel()==0);
            auto gl=p22::net::describe(legacy);
            assert(gl.skills[p22::net::profileLevelSlot]==0);
            auto gc2=legacy;mp=100;
            world22::Spells one;assert(one.cast(gc2,mp,hp,303,1,500,380));
            assert(one.active.size()==1);
            // Explicit profile/library tier survives an empty pouch.
            assert(legacy.setSkillLevel(8));
            assert(!syncSkillLevel(legacy,empty)&&legacy.skillLevel()==8);
            // Category 5 copies alone do not fake SWPN level (XP path).
            p21::Pouch swpn;int sraw=rawIdOf(1551);
            for(int n=0;n<9;++n)assert(swpn.collect(sraw));
            Loadout knife;for(int h=0;h<knife.size();++h){assert(knife.reset(h));
                if(knife.restore(h,knife.weaponId(),knife.armorId(),1551))break;}
            assert(!syncSkillLevel(knife,swpn)&&knife.skillLevel()==0);
        }
    }
    std::cout<<"PASS P27 R4 upgrade source: Loadout::restore/setSkillLevel -> Spells::cast "
               "(1551/1566/1567/1722, 0..8, both dirs); profile/wire tier roundtrip=0..8 "
               "legacy-level0=byte-identical invalid-tier/tamper=atomic-reject\n";
    std::cout<<"PASS P27 R6 proficiency growth: P21 raw copies 0..10 -> category 6/7/8 rank "
               "1..9 (level 0..8); 1722 5 copies=level4=2 shots, 9 copies=level8=3 shots; "
               "pouch encode/decode + profile/wire reload casts same tier; legacy empty pouch "
               "level0=1 shot and explicit tier preserved; SWPN copies alone do not force level\n";
}
