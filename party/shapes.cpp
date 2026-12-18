// Deliberate geometry fixtures, separate from the input-only network test.
#include "../campaign/scene.hpp"
#include "../core/dual.hpp"
#include <cassert>
#include <iostream>
int main(){
    auto p=journey::start(3,false,journey::standard(3));
    for(int id=0;id<9;++id)for(int facing:{-1,1}){
        int hits=0,rejected=0,misses=0,ready=0;
        int mp=100;
        p.spells={};
        assert(dual25::cast(p.spells,id,350,440,facing));
        for(int tick=1;tick<420;++tick){
            // P27 R3: id2 waits for the external cancel signal (byte365)
            // before its 120-frame fade. Keep the original wait state long
            // enough to test persistence, then inject cancel through the same
            // public entry used by runtime wiring.
            if(id==2&&tick==120){
                assert(!p.spells.active.empty());
                const auto& s2=p.spells.active[0];
                assert(s2.ctrlState==1&&!s2.parts.empty());
                assert(std::any_of(s2.parts.begin(),s2.parts.end(),
                                   [](const dual25::Part& b){return b.live()&&b.damageOpen;}));
                assert(p.spells.cancelDual());
            }
            p.spells.step(p.map,350,440,facing,mp);
            if(p.spells.active.empty())break;
            auto& s=p.spells.active[0];
            assert(!p.projectile({-1e4f,-1e4f,4,4}));++misses;
            if(!s.canHit()){
                assert(!p.projectile({-2048,-2048,4096,4096}));
                continue;
            }
            if(!ready)ready=tick;
            for(auto& part:s.parts)if(part.ready()){
                auto gate=dual25::Filter{&part,id};
                raid23::Rect r{part.x-part.rx,part.y-part.ry,2*part.rx,2*part.ry,gate};
                assert(r.overlaps({part.x-1,part.y-1,2,2}));
                if(id==2||(id==5&&part.vx&&part.vy)){
                    float eps=.0005f;
                    float left=part.x-part.rx,top=part.vx*part.vy>0?part.y+part.ry-eps:part.y-part.ry;
                    raid23::Rect corner{left,top,eps,eps};
                    assert(!r.overlaps(corner)&&!corner.overlaps(r));
                    ++rejected;
                }
                assert(p.projectile({part.x-.5f,part.y-.5f,1,1})==s.damage);
                ++hits;
                break;
            }
            // Isolate each possible diagonal even when another child wins.
            if(id==5)for(auto& b:s.parts)if(b.ready()&&b.vx&&b.vy){
                dual25::Filter f{&b,id};
                assert(!f.allows(b.x-b.rx,b.vx*b.vy>0?b.y+b.ry-.01f:b.y-b.ry,.01f,.01f));++rejected;
            }
        }
        assert(hits>0&&ready>=49&&p.spells.active.empty());
        if(id==2||id==5)assert(rejected>0);
        std::cout<<"id="<<id<<" dir="<<facing<<" first="<<ready<<" contact="<<hits<<" misses="<<misses
                 <<" narrow_reject="<<rejected<<std::endl;
    }
}
