// Regression for SET enemySwitch rooms. Fixture placement and immunity
// exist only in this executable. The real combat and gate code runs below.
#include "../route/route.hpp"
#include <cassert>
#include <iostream>
using namespace native19;
using stage20::Kind;
namespace {
void locks(Play& w){
    std::vector<int> locks;
    for(int i=0;i<int(w.props.list.size());++i){
        const auto& a=w.props.list[i];
        if(a.kind==Kind::EnemyLock)locks.push_back(i);
    }
    int stage=w.stageIndex;
    std::cout<<"stage="<<stage<<" hard="<<w.hard<<" field="<<w.field.objects.size()<<" locks="<<locks.size()<<std::endl;
    assert(locks.size()==(stage==10?4:stage==9?5:0));
    w.tick({});
    for(int i:locks)assert(w.props.list[i].start<0);
    if(stage<9)return;
    if(stage==9){
        // Other enemySwitch layout. Test the generic predicate, not combat.
        for(auto& e:w.field.objects)e.hp=0;
        for(auto& e:w.others.active)e.hp=0;
        for(auto& e:w.guards)e.hp=0;
        for(auto& e:w.mobs)e.hp=0;
        w.tick({});
        for(int i:locks)assert(w.props.list[i].start==2);
        return;
    }
    int guard=-1,boss=-1;
    for(int i:locks){
        auto& a=w.props.list[i];
        if(a.x==416&&a.y==1632)guard=i;
        if(a.x==4128&&a.y==768)boss=i;
    }
    assert(guard>=0&&boss>=0);
    auto& lock=w.props.list[guard];
    auto& final=w.props.list[boss];
    auto room=w.map.room(int(lock.x),int(lock.y)-8);
    assert(room==29&&w.raid.room==w.map.room(int(final.x),int(final.y)-8));
    int entries=0;
    for(auto& r:w.setup.requests())if(r.enabled(false)&&r.raw_name=="DLL_FuDokugan"){
        auto* e=std::get_if<stage18::Entry>(&r.body);
        assert(e&&e->arg4==416&&e->arg5==1624);
        assert(!w.map.floor(e->arg4,e->arg5-4,e->arg5+64));
        assert(w.map.floor(e->arg4,e->arg5-4,w.map.bounds(room)->bottom)==1712);
        ++entries;
    }
    assert(entries==1);
    auto it=std::find_if(w.field.objects.begin(),w.field.objects.end(),[](auto& e){
        return std::string_view(world22::species[e.kind].name)=="DLL_FuDokugan";
    });
    assert(it!=w.field.objects.end()&&it->hp==500&&it->x==416&&it->y==1712);
    auto gate=[&](int index)->stage20::Object&{
        auto i=std::find_if(w.props.list.begin(),w.props.list.end(),[&](auto& a){return a.kind==Kind::Gate&&a.parent==index;});
        assert(i!=w.props.list.end());return *i;
    };
    assert(gate(guard).x==768&&gate(boss).x==3664);
    int hits=0;
    // Repeated stock sword attacks. Never set guard HP or gate start.
    for(int t=0;t<2200&&it->hp;++t){
        assert(lock.start<0&&gate(guard).start<0);
        w.foot={it->x-52,it->y,0,0,true};w.dir=1;w.immune=10;
        int hp=it->hp;
        unsigned mask=w.attack<0?Strike:0;
        w.tick(unpack(mask,mask));
        if(it->hp<hp)++hits;
    }
    std::cout<<"  hits="<<hits<<" hp="<<it->hp<<" gate="<<lock.start<<" boss="<<final.start<<std::endl;
    assert(!it->hp&&hits>1&&lock.start==w.ticks&&gate(guard).start==w.ticks);
    assert(final.start<0&&gate(boss).start<0);
    // Accelerate damage only. A zero-HP raid still owns the lock until its
    // actual collapse completes, then the linked side exit opens once.
    auto& raid=w.raid;
    int dying=0;
    for(int t=0;t<500&&!w.defeated();++t){
        assert(final.start<0&&gate(boss).start<0);
        w.foot={raid.x-48,raid.y,0,0,true};w.immune=10;
        if(raid.vulnerable())raid.damage({0,0,float(w.map.width()),float(w.map.height())},raid.maxHp,0,-1);
        if(!raid.hp)++dying;
        w.tick({});
    }
    std::cout<<"  collapse="<<dying<<" boss gate="<<final.start<<" tick="<<w.ticks<<std::endl;
    assert(w.defeated()&&dying==46&&final.start==w.ticks&&gate(boss).start==w.ticks);
    for(int i:locks)if(i!=guard&&i!=boss)assert(w.props.list[i].start<0);
}
}
int main(){
    for(int stage=0;stage<int(std::size(world22::worlds));++stage)for(bool hard:{false,true}){
        std::string key=world22::worlds[stage].key;
        auto set=ch1::asset((key+(hard?"_set_hard.dat":"_set.dat")).c_str());
        auto hit=ch1::asset((key+"_hit.hit2").c_str());
        Play w(set,hit,hard,stage,0);locks(w);
    }
    std::cout<<"PASS 22 layouts, 18 initially locked enemySwitch objects"<<std::endl;
}
