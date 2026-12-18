#pragma once
#include "selection.hpp"
#include <algorithm>
#include <array>
#include <cstddef>

namespace roster22 {
struct Hero {
    int id;
    const char *name,*asset;
    int hp,mp;
    int stats[5];
    int slots[15];
    int count;
    int list[255];
};
struct Weapon {int id,mask,type,attack,peak;std::uint8_t sprites[11];};
struct Guard {int id,mask,type,defense,stats[5];};
enum class Pattern : std::uint8_t {
    Unbound,
    Dart,Axe,Water,Return,Ricochet,Orbit,Glide,Ball,
    Grenade,Wave,Charge,Field,Beam,Flare,Puppet,Spore,
    Spike,Root,Familiar,Guided,Arc,Reach,Hop,Guard,
    Fan,Siphon,Float,Flame,Swarm,Runner,Spirits,Drain,
    Heal,Bolt,Dragon,Bird
};
struct Skill {
    int id,family,mask,power,cost,interval,effect;
    int element,kind,count,selector;
    Pattern pattern;
    int soulMode=0;
    bool sustain()const{return family==0&&kind==23;}
    bool metered()const{return sustain()&&(soulMode==5||soulMode==9||soulMode==14);}
};
struct Source {const char* tag;int count,stride;};
#include "private/tables.inc"

template<class T,std::size_t N>
constexpr int rowOf(const T (&table)[N],int id){
    const auto* end=table+N;
    const auto* at=std::lower_bound(table,end,id,[](const T& row,int key){return row.id<key;});
    return at!=end&&at->id==id?static_cast<int>(at-table):-1;
}

// Selection serializes the source IDs. Table offsets are private to this
// process. No pointers into the Play instance survive rollback or a copy.
class Loadout {
    int w_=-1,a_=-1,s_=-1;
    // P27: selected skill upgrade tier. Original shared emitter
    // sub_8252B158 reads byte 158; DLC shot modules read field 516.
    // 0 keeps the P26 launch.
    int level_=0;
    template<class T,std::size_t N,class Allowed>
    static bool rotate(int& slot,const T (&table)[N],int delta,Allowed allow){
        int i=rotateIndex(slot,static_cast<int>(N),delta,[&](int n){return allow(table[n]);});
        if(i<0||i==slot)return false;
        slot=i;return true;
    }
    static bool can(int index,const Weapon& w){
        return w.type!=0 && w.attack>0 && w.type!=14 && (w.mask&(1<<(heroes[index].id-1)));
    }
    static bool can(int index,const Guard& a){
        return a.type==2 && (a.mask&(1<<(heroes[index].id-1)));
    }
    static bool can(int index,const Skill& s){
        return s.pattern!=Pattern::Unbound && s.cost>=0 && s.cost<=heroes[index].mp &&
               (s.mask&(1<<(heroes[index].id-1)));
    }
public:
    int hero=0,cooldown=0;
    Loadout(){reset(0);}
    static constexpr int size(){return static_cast<int>(std::size(heroes));}
    bool restore(int index,int weapon,int armor,int skill){
        if(index<0||index>=size())return false;
        int w=rowOf(weapons,weapon),a=rowOf(guards,armor),s=rowOf(skills,skill);
        if(heroes[index].id==16){
            if(weapon!=-1||armor!=-1||skill!=-1)return false;
        }else if(w<0||a<0||s<0||!can(index,weapons[w])||!can(index,guards[a])||!can(index,skills[s])){
            return false;
        }
        hero=index;w_=w;a_=a;s_=s;cooldown=0;level_=0;
        return true;
    }
    // Save slots follow equipment IDs only, regardless of transient state or rank.
    bool sameEquipment(const Loadout& other)const{
        return hero==other.hero&&weaponId()==other.weaponId()&&armorId()==other.armorId()&&skillId()==other.skillId();
    }
    int skillLevel()const{return level_;}
    bool setSkillLevel(int level){
        if(level<0||level>8)return false;
        level_=level;return true;
    }
    bool reset(int index){
        if(index<0||index>=size())return false;
        const auto& h=heroes[index];
        if(h.id==16)return restore(index,-1,-1,-1);
        return restore(index,h.slots[0],h.slots[3],h.slots[8]);
    }
    bool cycle(int slot,int delta){
        if(hero<0||hero>=size())return false;
        auto allow=[&](auto& item){return can(hero,item);};
        switch(slot){
        case 0:return rotate(w_,weapons,delta,allow);
        case 1:return rotate(a_,guards,delta,allow);
        case 2:
            if(!rotate(s_,skills,delta,allow))return false;
            level_=0; // a newly selected skill must earn its own tier
            return true;
        default:return false;
        }
    }
    int weaponId() const {return w_<0?-1:weapons[w_].id;}
    int armorId() const {return a_<0?-1:guards[a_].id;}
    int skillId() const {return s_<0?-1:skills[s_].id;}
    int skillFamily() const {return s_<0?-1:skills[s_].family;}
    int effect() const {return s_<0?-1:skills[s_].effect;}
    int cost() const {return s_<0?0:skills[s_].cost;}
    int weaponSprite() const {
        if(w_<0||hero<0||hero>=size())return -1;
        int i=heroes[hero].id-1;
        if(i<0||i>=11)return -1;
        int value=weapons[w_].sprites[i];
        return value==255?-1:value;
    }
    void tick(){if(cooldown>0)--cooldown;}
    const Skill* selected()const{return s_<0?nullptr:&skills[s_];}
    // A continuous soul reserves one tick. Spells::settle performs
    // the actual fractional debit after processing the toggle edge.
    bool beginChannel(int mp){
        if(cooldown||s_<0||!skills[s_].metered()||mp<1)return false;
        cooldown=1;
        return true;
    }
    bool commit(int& mp){
        if(cooldown||s_<0||mp<cost())return false;
        const auto& skill=skills[s_];
        mp-=skill.cost;
        cooldown=std::max(skill.interval,1);
        return true;
    }
    // Legacy damage-only callers cannot consume the cost of a support skill.
    int cast(int& mp){
        return s_>=0&&skills[s_].power>0&&commit(mp)?skills[s_].power:0;
    }
    // Native balance policy. Values are not the original console formulas.
    // The supplied Soma preset has attack 8, strength 5, defense 1.
    int damage() const {
        if(w_<0||a_<0||hero<0||hero>=size())return 10;
        return std::max(1,weapons[w_].attack+(heroes[hero].stats[0]+guards[a_].stats[0])/2);
    }
    int incoming(int raw) const {
        if(raw<=0)return 0;
        if(a_<0)return raw;
        return std::max(1,raw-std::max(0,guards[a_].defense-1));
    }
    int reach() const {
        if(w_<0)return 0;
        switch(weapons[w_].type){
        case 17:return 32; // whip family
        case 18:return 24;
        case 5:case 6:return 12;
        default:return 0;
        }
    }
    std::uint64_t digest() const {
        auto h=mix(UINT64_C(14695981039346656037),static_cast<std::uint32_t>(contentHash>>32));
        h=mix(h,static_cast<std::uint32_t>(contentHash));
        for(int n:{hero,weaponId(),armorId(),skillId(),cooldown})h=mix(h,static_cast<std::uint32_t>(n));
        if(level_){h=mix(h,UINT32_C(0x534C564C));h=mix(h,static_cast<std::uint32_t>(level_));}
        return h;
    }
};
} // namespace roster22
