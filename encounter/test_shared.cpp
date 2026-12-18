// Two-boss same-input comparison for the shared generic-boss pipeline:
// move selection, animation-event scheduling and projectile emission.
#include "encounter.hpp"
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
using namespace raid23;
using Word=std::uint32_t;
struct Words {
    std::vector<Word> w;
    void add(int v){w.push_back(Word(v));}
    void real(float v){w.push_back(std::bit_cast<Word>(v));}
};
void capture_pool(const std::array<Bolt,32>& pool,Words& s){
    for(const auto& b:pool){
        s.add(b.life);
        if(!b.life)continue;
        s.add(b.age);s.add(int(b.kind));
        for(float v:{b.x,b.y,b.vx,b.vy})s.real(v);
    }
}
// P26 inline cast, kept verbatim as the old side of the comparison.
void legacy_cast(std::array<Bolt,32>& shots,Shot type,int burst,float ox,float oy,
                 float focusX,float focusY,int dir,int arenaLeft,int arenaRight,int arenaTop,
                 bool(*wall)(int,int),int& fired){
    float ax=focusX-ox,ay=focusY-oy;
    float dist=std::max(1.f,std::sqrt(ax*ax+ay*ay));
    int n=type==Shot::Aim?1:burst;
    float speed=type==Shot::Aim?3.4f:2.4f;
    int i=0;
    for(auto& b:shots)if(!b.life){
        float offset=i-(n-1)*.5f;
        b={ox,oy,ax*speed/dist,ay*speed/dist,0,190,type};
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
}
bool sample_wall(int x,int y){return x>350 && y<300;}
const Pattern& rule(int stage){
    const auto* b=get(stage);
    for(const auto& p:patterns)if(p.key==b->key)return p;
    throw std::runtime_error("no rule");
}
}
int main(){
    int selections=0,events=0,shots=0;
    for(int stage:{1,6}){ // puppet (ch2) and asyu (ch7)
        const auto& r=rule(stage);
        const auto* b=get(stage);
        // Move selection + clip timeline: P26 inline vs shared mechanism.
        int legacyTurn=0,sharedTurn=0;
        Signal legacySignal{},sharedSignal{};
        int time=0;
        for(int cycle=0;cycle<48;++cycle){
            int modeL=1+(legacyTurn++%2);
            int modeS=MoveScheduler::nextMode(sharedTurn);
            if(modeL!=modeS)return 1;
            for(int form=0;form<b->forms;++form){
                int idL=form*3+modeL,idS=MoveScheduler::action(form,modeS);
                if(idL!=idS)return 2;
                int length=duration(stage,idL);
                int lenS=Timeline::ticks(stage,idS);
                if(std::max(1,length)!=lenS)return 3;
                legacySignal={};sharedSignal={};
                int atL=event(stage,idL),atS=0;
                bool scheduledL=atL>=0&&legacySignal.emit(time,atL);
                bool scheduledS=Timeline::schedule(sharedSignal,time,stage,idS,atS);
                if(atL!=atS||scheduledL!=scheduledS)return 4;
                if(atL>=0){
                    if(Timeline::due(sharedSignal,time+atL-1))return 5;
                    if(!Timeline::due(sharedSignal,time+atL))return 6;
                    if(Timeline::due(sharedSignal,time+atL))return 7;
                    ++events;
                }else if(Timeline::due(sharedSignal,time))return 8;
                ++selections;
            }
            time+=60;
        }
        // Projectile generation for both primary/secondary shot kinds.
        for(int secondary=0;secondary<2;++secondary){
            Shot type=secondary?r.secondary:r.primary;
            std::array<Bolt,32> oldPool{},newPool{};
            int oldFired=0,newFired=0;
            float ox=120.f,oy=210.f,focusX=430.f,focusY=140.f;
            int dir=stage==1?-1:1; // two different facing directions as well
            legacy_cast(oldPool,type,r.burst,ox,oy,focusX,focusY,dir,-100,900,0,
                        sample_wall,oldFired);
            ShotSink::emit(newPool,type,r.burst,ox,oy,focusX,focusY,dir,-100,900,0,
                           sample_wall,newFired);
            Words a,c;
            capture_pool(oldPool,a);capture_pool(newPool,c);
            if(a.w!=c.w||oldFired!=newFired||newFired==0)return 7;
            shots+=newFired;
        }
    }
    std::printf("PASS shared pipeline bosses=2 selections=%d events=%d shots=%d\n",
                selections,events,shots);
    return 0;
}
