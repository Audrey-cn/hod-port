#include "cooperative.hpp"
#include "probe.hpp"
#include <fstream>
#include <iostream>
#include <set>
#include <cassert>
using namespace native19;
static auto load(std::string file){
    std::ifstream f("private/assets/"+file,std::ios::binary);
    if(!f)throw std::runtime_error(file);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f),{});
}
static unsigned sample(unsigned hero,unsigned stage,unsigned tick){
    unsigned seed=(hero+31*stage)*0x7feb352du;
    seed^=seed>>16;
    unsigned block=60+seed%21;
    unsigned v=tick/block%2?64:128;
    if((tick+seed%13)%60==14)v|=Jump;
    if((tick+seed%23)%45==28)v|=Strike;
    if((tick+seed%31)%74==65)v|=Skill;
    if(tick%113==93)v|=Interact;
    if(tick%180==104)v|=Dash;
    if(tick%182>=139&&tick%182<151)v|=256;
    return v;
}
static void simultaneous(){
    auto map=load("stage00_01_hit.hit2");
    auto set=load("stage00_01_set.dat");
    Play p(set,map,false,1,0);
    p.field.objects.clear();
    const auto& sp=world22::species[0];
    p.field.objects.push_back({0,p.foot.x+30,p.foot.y,1,300,0,-1});
    Coop team(std::move(p));team.join(1);
    const auto& e=team.world.field.objects[0];
    for(int i=0;i<2;++i){
        auto& a=team.player(i);
        a.spells.launch(0,0,1,15+i,e.x+sp.left+sp.width*.5f-3.25f,e.y+sp.top+sp.height*.5f);
    }
    auto wrong=team.digest();
    try{team.advance(std::array<Input,1>{});assert(false);}catch(const std::invalid_argument&){}
    assert(team.digest()==wrong);
    team.advance(std::array<Input,2>{});
    assert(e.hp==269 && e.age==1%sp.steps && team.world.ticks==1);
    assert((team.player(0).events&Hit)&&(team.player(1).events&Hit));
    team.advance(std::array<Input,2>{});
    assert(e.hp==269 && team.world.ticks==2);
    team.player(0).hp=0;
    team.advance(std::array<Input,2>{});
    assert(team.world.ticks==3&&team.player(0).hp==0&&team.player(1).hp>0);
    std::cout<<"co-op simultaneous hits=2 hp=300->269 no repeat, world ticks=3, leader knockout PASS"<<std::endl;
}
int main(){
    simultaneous();
    int n=0,casts=0,hit=0,steps=0,walls=0;
    std::set<int> kinds;
    for(int s=0;s<int(std::size(world22::worlds));++s){
        std::string key=world22::worlds[s].key;
        auto map=load(key+"_hit.hit2");
        for(bool hard:{false,true}){
            std::cout<<"chapter="<<s+1<<" hard="<<hard<<std::flush;
            auto set=load(key+(hard?"_set_hard.dat":"_set.dat"));
            for(int h=0;h<cast22::count;++h){
                Play p(set,map,hard,s,h);
                if(!h){
                    verifyDigest(p,[](const Play& obj){sync20::Digest d;d.capture(obj);return d.value;});
                    std::cout<<" spawn="<<p.foot.x<<","<<p.foot.y<<" grounded="<<p.foot.grounded
                        <<" extra="<<p.field.objects.size()<<" walls="<<p.walls.list.size()<<std::flush;
                    walls+=int(p.walls.list.size());
                    for(auto& e:p.field.objects)kinds.insert(e.kind);
                    for(auto& w:p.walls.list)assert(!w.id||p21::Pouch::known(w.id));
                }
                assert(p.foot.grounded && p.gear.hero==h && p.stageIndex==s);
                auto original=p.gear.digest();
                p.tick(unpack(0,Pause));
                p.wake(unpack(0,1u<<27));
                p.wake(unpack(0,(1u<<13)|(1u<<20)));
                assert(p.nextStage==(p.secondPage?7:1)&&p.preview.hero==(p.secondPage?8:2));
                p.wake(unpack(0,(1u<<24)|(1u<<25)|(1u<<26)));
                assert(p.ticks==0 && p.gear.digest()==original);
                p.wake(unpack(0,Pause));
                assert(!p.paused&&p.preview.digest()==original&&p.nextStage==s);
                int before=p.mp;
                p.tick(unpack(Skill,Skill));
                assert(before-p.mp==p.gear.cost()&&p.spells.serial==(h==5?0:1));
                unsigned held=Skill;
                for(int t=0;t<360&&!p.ended();++t){
                    unsigned keys=sample(h,s,t);
                    if(p.journal)p.wake(unpack(0,Pause));
                    p.tick(unpack(keys,keys&~held));held=keys;
                    if(p.events&Hit)++hit;
                    p.events=0;
                    assert(p.foot.x>=0&&p.foot.x<=p.map.width()&&p.foot.y>=0&&p.foot.y<=p.map.height());
                    assert(p.mp>=0&&p.mp<=100&&p.spells.active.size()<=8);
                }
                casts+=p.spells.serial;steps+=p.ticks;
                ++n;
            }
            std::cout<<" ok"<<std::endl;
        }
    }
    std::cout<<"matrix="<<n<<" ticks="<<steps<<" attacks_connected="<<hit<<" activations="<<casts<<" wall_records="<<walls<<" distinct_extra_species="<<kinds.size()<<std::endl;
    assert(n==264&&hit>0&&casts>=242);
}
