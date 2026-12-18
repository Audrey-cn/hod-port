#pragma once
#include "debounce.hpp"
#include "../raid/catalog.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace raid23 {
enum class Shot {Aim, Fan, Volley, Rain, Ring, Arc, Return, Fire, Maku, Fly, Ember, Husk};

// Shared generic-boss action pipeline (chapters 1-7 legacy path).
// P26 inlined selection, animation events and projectile generation in
// Encounter; keeping the three stages behind one interface lets each boss
// reuse the same schedule and makes the original clip tables explicit.
// Selection rules remain the existing native approximation; clip durations
// and trigger frames come from the source OPD/JNT2 tables in raid/catalog.hpp.
struct MoveScheduler {
    static int nextMode(int& turn){ return 1+(turn++%2); }
    static int action(int form,int mode){ return form*3+mode; }
};

struct Timeline {
    static int ticks(int stage,int action){ return std::max(1,duration(stage,action)); }
    static int trigger(int stage,int action){ return event(stage,action); }
    // Emits the clip event into the shared Signal at the animation trigger.
    // Returns false when the clip has no event window.
    static bool schedule(Signal& signal,int now,int stage,int action,int& triggerTick){
        triggerTick=trigger(stage,action);
        if(triggerTick<0)return false;
        return signal.emit(now,triggerTick);
    }
    static bool due(Signal& signal,int now){ return signal.consume(now); }
};

struct ShotSink {
    // Spawns one cast into the first free slots of the shared bolt pool.
    // All generic bosses share this launch/origin/pattern path.
    template<class Pool,class Wall>
    static int emit(Pool& shots,Shot type,int burst,float ox,float oy,
                    float focusX,float focusY,int dir,int arenaLeft,int arenaRight,
                    int arenaTop,Wall wall,int& fired){
        const int n=type==Shot::Aim?1:burst;
        if(n<=0)return 0;
        const float speed=type==Shot::Aim?3.4f:2.4f;
        const float ax=focusX-ox,ay=focusY-oy;
        const float dist=std::max(1.f,std::sqrt(ax*ax+ay*ay));
        int i=0;
        for(auto& b:shots)if(!b.life){
            const float offset=i-(n-1)*.5f;
            b={};
            b.x=ox;b.y=oy;b.vx=ax*speed/dist;b.vy=ay*speed/dist;
            b.age=0;b.life=190;b.kind=type;
            if(type==Shot::Fan||type==Shot::Return){
                b.vx-=ay/dist*offset*.72f;b.vy+=ax/dist*offset*.72f;
            }else if(type==Shot::Volley){
                b.y+=offset*21.f;b.vy+=offset*.12f;
            }else if(type==Shot::Rain){
                b.x=std::clamp(focusX+offset*58.f,float(arenaLeft+6),float(arenaRight-6));
                b.y=std::max(float(arenaTop+22),focusY-220);
                while(b.y<focusY-12 && wall(int(b.x),int(b.y)))b.y+=1;
                b.vx=0;b.vy=1.6f+.2f*std::abs(offset);
            }else if(type==Shot::Arc){
                b.vx=dir*(2.f+offset*.52f);b.vy=-2.f+offset*.35f;
            }else if(type==Shot::Ring){
                constexpr float v=.70710677f;
                constexpr float dx[]={1,v,0,-v,-1,-v,0,v},dy[]={0,v,1,v,0,-v,-1,-v};
                b.vx=dx[i%8]*speed;b.vy=dy[i%8]*speed;
            }
            ++fired;if(++i==n)break;
        }
        return i;
    }
};
}
