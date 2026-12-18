#include "../campaign/scene.hpp"
#include "../core/cooperative.hpp"
#include <cassert>
#include <iostream>

int main(){
    using namespace native19;
    using Team=std::array<Input,6>;
    Coop a(journey::start(1,false,{0,191,722,1653}));
    constexpr int skills[]{1653,1656,1669,1692,1723,1729};
    for(int i=1;i<6;++i){
        a.join(0);
        assert(a.player(i).gear.restore(0,191,722,skills[i]));
    }
    auto b=a;
    for(int frame=0;frame<240;++frame){
        Team buttons{};
        for(int i=0;i<6;++i){
            bool toggle=frame==0||frame==65+i||frame==105+i;
            buttons[i]=unpack(toggle?Skill:0,toggle?Skill:0);
        }
        a.advance(buttons);b.advance(buttons);
        assert(a.world.ticks==frame+1&&a.digest()==b.digest());
        for(int i=0;i<6;++i){
            auto& p=a.player(i);
            int charging=std::min(65+i,frame+1)+std::max(0,frame+1-105-i);
            assert(p.mp*60+p.spells.manaFraction==6000-p.gear.cost()*charging);
            assert(p.spells.serial==(frame>=105+i?2:1));
            if(frame<2){
                auto& marker=b.player(i).spells.manaFraction;
                ++marker;assert(a.digest()!=b.digest());--marker;
                assert(a.digest()==b.digest());
            }
        }
    }
    std::cout<<"PASS 6 slots, 240 frames, independent toggle edges, MP conservation, digest and replay\n";
}
