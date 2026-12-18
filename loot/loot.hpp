#pragma once
#include "../base/stage.hpp"
#include <algorithm>
#include <bit>
#include <cstdint>
#include <limits>
#include <map>
#include <stdexcept>
#include <vector>

namespace loot20 {
struct Candidate {
    int id,weight;  // second word preserved verbatim, not a normalized probability
};
struct Drop {
    int x=0,y=0,type=-1,id=-1;
    bool taken=false;
    int param=0,tableA=-1,tableB=-1;
    std::vector<Candidate> pool;
};

// The saved mask is local to this stage and mode. Restore only accepts
// existing positions. Counts are always derived from the original set.
class Bag {
    std::vector<Drop> chests_,items_;
    std::map<int,int> inventory_;
    std::uint32_t mask_=0;

    static int word(stage18::Bytes bytes,std::size_t at) {
        if (at>bytes.size() || bytes.size()-at<4)
            throw std::invalid_argument("short loot record");
        auto raw=(std::uint32_t(bytes[at])<<24) | (std::uint32_t(bytes[at+1])<<16) |
                 (std::uint32_t(bytes[at+2])<<8) | std::uint32_t(bytes[at+3]);
        return std::bit_cast<std::int32_t>(raw);
    }
    static std::uint32_t bit(std::size_t pos) {
        return std::uint32_t{1}<<pos;
    }
    static int itemId(stage18::Bytes bytes,std::size_t at) {
        int id=word(bytes,at);
        if (id<0) throw std::invalid_argument("invalid loot identifier");
        return id;
    }
    void append(std::vector<Drop>& list,Drop d) {
        if (items_.size()+chests_.size()>=std::numeric_limits<std::uint32_t>::digits)
            throw std::invalid_argument("stage exceeds loot mask");
        if (std::any_of(list.begin(),list.end(),[&](const Drop& a){
                return a.x==d.x && a.y==d.y;
            })) throw std::invalid_argument("ambiguous loot position");
        list.push_back(std::move(d));
    }
    const Drop* take(std::vector<Drop>& list,std::size_t offset,int x,int y) {
        for (std::size_t i=0;i<list.size();++i) {
            auto& d=list[i];
            if (d.x!=x || d.y!=y || d.taken) continue;
            if (d.id>=0) ++inventory_[d.id];
            mask_|=bit(offset+i);
            d.taken=true;
            return &d;
        }
        return nullptr;
    }
public:
    explicit Bag(const stage18::Stage& stage) {
        for (const auto& r:stage.requests()) {
            if (!r.enabled(false) || (r.raw_name!="treasureBox" && r.raw_name!="setItem"))
                continue;
            const auto* obj=std::get_if<stage18::Placed>(&r.body);
            if (!obj) throw std::invalid_argument("invalid stage loot placement");
            const stage18::Bytes p(obj->params);
            if (r.raw_name=="setItem") {
                if (p.empty() || p.size()%12)
                    throw std::invalid_argument("bad setItem stride");
                for (std::size_t j=0;j<p.size();j+=12) {
                    Drop d;
                    d.x=word(p,j);d.y=word(p,j+4);d.id=itemId(p,j+8);
                    append(items_,std::move(d));
                }
            } else {
                if (p.size()<16 || (p.size()-16)%8)
                    throw std::invalid_argument("bad treasureBox stride");
                Drop d;
                d.x=obj->origin.x;d.y=obj->origin.y;
                d.type=word(p,0);d.param=word(p,4);
                d.tableA=word(p,8);d.tableB=word(p,12);
                for (std::size_t j=16;j<p.size();j+=8)
                    d.pool.push_back({itemId(p,j),word(p,j+4)});
                // P14's single eligible category-1 item is also the final
                // fallback if both external table queries are disabled.
                // Restrict this to verified single-item red-box forms.
                if (d.type==2 && d.param==0 && d.tableA==-1 && d.tableB==-1 &&
                    d.pool.size()==1 && d.pool.front().id>=0x10004 && d.pool.front().id<=0x10006 &&
                    d.pool.front().weight==1000) d.id=d.pool.front().id;
                append(chests_,std::move(d));
            }
        }
    }
    const auto& chests() const noexcept {return chests_;}
    const auto& items() const noexcept {return items_;}
    const auto& inventory() const noexcept {return inventory_;}
    std::uint32_t mask() const noexcept {return mask_;}
    const Drop* open(int x,int y) {return take(chests_,0,x,y);}
    const Drop* pickup(int x,int y) {return take(items_,chests_.size(),x,y);}

    bool restore(std::uint32_t mask) {
        auto n=chests_.size()+items_.size();
        if (n<std::numeric_limits<std::uint32_t>::digits && (mask>>n)) return false;
        std::map<int,int> counts;
        for (std::size_t i=0;i<chests_.size();++i)
            if ((mask&bit(i)) && chests_[i].id>=0) ++counts[chests_[i].id];
        for (std::size_t i=0;i<items_.size();++i)
            if (mask&bit(chests_.size()+i)) ++counts[items_[i].id];
        for (std::size_t i=0;i<chests_.size();++i)
            chests_[i].taken=(mask&bit(i))!=0;
        for (std::size_t i=0;i<items_.size();++i)
            items_[i].taken=(mask&bit(chests_.size()+i))!=0;
        inventory_.swap(counts);
        mask_=mask;
        return true;
    }
};
}
