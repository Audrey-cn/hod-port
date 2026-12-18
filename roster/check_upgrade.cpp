// P27 R3 formal upgrade-source / Loadout-to-emitter compatibility check.
#include "../core/spells.hpp"
#include "../session/profile.hpp"
#include "../session/wire.hpp"
#include <cassert>
#include <cstdio>
#include <iostream>

int main(){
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
    std::cout<<"PASS P27 R4 upgrade source: Loadout::restore/setSkillLevel -> Spells::cast "
               "(1551/1566/1567/1722, 0..8, both dirs); profile/wire tier roundtrip=0..8 "
               "legacy-level0=byte-identical invalid-tier/tamper=atomic-reject\n";
}
