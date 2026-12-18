// P27 R3 formal upgrade-source / Loadout-to-emitter compatibility check.
#include "../core/spells.hpp"
#include "../session/profile.hpp"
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
    // Compatibility with the existing session profile snapshot:
    // level 0 round-trips unchanged; non-zero tier digests are versioned
    // (0x534C564C) and must be explicitly wired by the integrator. Current
    // profile.hpp carries only equipment/skill IDs, so restore must reject a
    // non-zero tier rather than silently dropping it.
    {
        roster22::Loadout g;assert(g.reset(0));
        assert(g.cooldown==0);
        auto pl=p22::net::describe(g);
        roster22::Loadout out;assert(p22::net::restore(pl,out));
        assert(out.skillLevel()==0&&out.digest()==g.digest());
        assert(g.setSkillLevel(4));
        auto pl4=p22::net::describe(g);
        assert(pl4.profile==g.digest());
        roster22::Loadout out4;
        assert(!p22::net::restore(pl4,out4));
    }
    std::cout<<"PASS P27 R3 upgrade source: Loadout::restore/setSkillLevel -> Spells::cast "
               "(1551/1566/1567/1722, 0..8, both dirs); profile compatibility level0=true "
               "nonzero=rejected pending integration\n";
}
