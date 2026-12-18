// Exercise the integrated gold chest path after import.sh has merged catalog.inc.
#include "../encounter/settlement.hpp"
#include "../core/catalog.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>

int main(int argc,char** argv) {
    assert(argc==2);
    using namespace treasure23;
    static_assert(attribute(633)==10&&attribute(655)==14&&attribute(799)==14);
    static_assert(attribute(550)==0&&attribute(801)==0&&attribute(-1)==0);
    for(int i=0;i<roster22::Loadout::size();++i){
        roster22::Loadout gear;
        assert(gear.reset(i));
        assert(luck(gear)==roster22::heroes[i].stats[4]);
        if(i==5)continue;
        for(auto& guard:roster22::guards){
            if(!gear.restore(i,gear.weaponId(),guard.id,gear.skillId()))continue;
            assert(luck(gear)==std::clamp(roster22::heroes[i].stats[4]+guard.stats[4],0,300));
        }
    }
    int layouts=0,claims=0,repeat=0,total=0;
    for(auto& world:world22::worlds)for(bool hard:{false,true}){
        std::ifstream input(std::string(argv[1])+"/"+world.key+(hard?"_set_hard.dat":"_set.dat"),
                            std::ios::binary);
        assert(input);
        std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(input),{}};
        loot20::Bag bag(stage18::Stage::decode(bytes));
        int index=-1;
        for(auto& c:bag.chests())if(c.type==4){
            assert(index<0);
            index=int(&c-bag.chests().data());
            assert(bag.open(c.x,c.y));
        }
        assert(index>=0);
        ++layouts;
        const auto& d=bag.chests()[index];
        for(int h=0;h<roster22::Loadout::size();++h){
            roster22::Loadout loadout;
            assert(loadout.reset(h));
            std::set<int> draws;
            // Walk every possible primary draw in the default preset 10000 range.
            for(unsigned r=0;r<10000;++r){
                auto id=reward23::select(d,r,r,h,{0,0,luck(loadout)});
                assert(eligible(id,h)&&p21::Pouch::known(id));
                draws.insert(id);
                ++total;
            }
            if(layouts<=2)assert(draws.size()>=2);
            for(int slot=0;slot<6;++slot){
                p21::Pouch inventory;
                reward23::Settlement state;
                assert(state.seal(101,slot,index,6));
                for(int i=0;i<2;++i){
                    state.award(slot,inventory,bag,loadout,4131+i);
                    auto id=state.awards[slot];
                    assert(id>0&&inventory.count(id)==1&&inventory.total()==1);
                    assert(eligible(id,h)&&draws.count(id));
                    if(i)++repeat;else ++claims;
                }
            }
        }
    }
    assert(layouts==22&&claims==1584&&repeat==claims);
    std::cout<<"PASS "<<layouts<<" gold chests, "<<total<<" draws, "
             <<claims<<" grants, "<<repeat<<" duplicate attempts\n";
}
