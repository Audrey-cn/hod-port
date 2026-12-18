#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <charconv>
#include <algorithm>
#include "catalog.hpp"

namespace p21 {

class Pouch {
public:
    Pouch() = default;
    static bool known(int id) { return indexOf(id)!=std::size(catalog); }

    bool collect(int id) {
        auto i=indexOf(id);
        if(i==counts.size() || counts[i]>=99) return false;
        if(selectedId==-1) selectedId=id;
        ++counts[i];
        return true;
    }

    int count(int id) const {
        auto i=indexOf(id);
        return i==counts.size()?0:counts[i];
    }

    int total() const {
        int t = 0;
        for (int c : counts) t += c;
        return t;
    }

    int selected() const {
        if (selectedId < 0) return -1;
        int row = 0;
        for (size_t i=0;i<counts.size();++i) {
            if (catalog[i].id == selectedId) return row;
            if (counts[i] > 0) ++row;
        }
        return -1;
    }

    int rows() const {
        int n = 0;
        for (int c : counts) if (c > 0) ++n;
        return n;
    }

    int idAt(int row) const {
        if (row < 0) return -1;
        for(size_t i=0;i<counts.size();++i)
            if(counts[i] && !row--)return catalog[i].id;
        return -1;
    }

    void move(int delta) {
        int n = rows();
        if (n == 0) return;
        int cur = selected();
        if (cur < 0) return;
        int64_t nxt = static_cast<int64_t>(cur) + static_cast<int64_t>(delta);
        nxt %= static_cast<int64_t>(n);
        if (nxt < 0) nxt += n;
        selectedId = idAt(static_cast<int>(nxt));
    }

    bool consume(int& hp, int& mp, int maxHp, int maxMp) {
        if (hp <= 0 || mp < 0 || hp > maxHp || mp > maxMp) return false;
        int row = selected();
        if (row < 0) return false;
        int id = idAt(row);
        if (id < 0) return false;

        int heal = life(id);
        int manaGain = mana(id);
        int hpGain = (maxHp - hp < heal) ? (maxHp - hp) : heal;
        int mpGain = (maxMp - mp < manaGain) ? (maxMp - mp) : manaGain;
        if (hpGain <= 0 && mpGain <= 0) return false;

        hp += hpGain;
        mp += mpGain;
        auto& c = counts[indexOf(id)];
        --c;
        if (c == 0) {
            int n = rows();
            if (n == 0) {
                selectedId = -1;
            } else {
                int newRow = (row < n) ? row : (n - 1);
                selectedId = idAt(newRow);
            }
        }
        return true;
    }

    static int life(int id) {
        auto i=indexOf(id);
        return i==std::size(catalog)?0:catalog[i].hp;
    }

    static int mana(int id) {
        auto i=indexOf(id);
        return i==std::size(catalog)?0:catalog[i].mp;
    }

    std::string encode() const {
        std::string out = "P21/";
        bool first = true;
        for(size_t i=0;i<counts.size();++i) {
            int c=counts[i];
            if (c <= 0) continue;
            if (!first) out.push_back(',');
            first = false;
            out += std::to_string(catalog[i].id);
            out.push_back('=');
            out += std::to_string(c);
        }
        return out;
    }

    bool decode(std::string_view s) {
        constexpr std::string_view prefix = "P21/";
        if (s.size() < prefix.size() || s.substr(0, prefix.size()) != prefix) return false;
        std::string_view body = s.substr(prefix.size());

        decltype(counts) newCounts{};

        if (body.empty()) {
            counts = newCounts;
            selectedId = -1;
            return true;
        }

        size_t pos = 0;
        while (true) {
            size_t comma = body.find(',', pos);
            std::string_view token = body.substr(pos, (comma == std::string_view::npos) ? std::string_view::npos : (comma - pos));
            if (token.empty()) return false;

            size_t eq = token.find('=');
            if (eq == std::string_view::npos || eq == 0 || eq == token.size() - 1) return false;
            std::string_view idPart = token.substr(0, eq);
            std::string_view cntPart = token.substr(eq + 1);

            if (idPart.size() > 1 && idPart[0] == '0') return false;
            if (cntPart.size() > 1 && cntPart[0] == '0') return false;

            int id = 0;
            auto resId = std::from_chars(idPart.data(), idPart.data() + idPart.size(), id, 10);
            if (resId.ec != std::errc() || resId.ptr != idPart.data() + idPart.size()) return false;

            int cnt = 0;
            auto resCnt = std::from_chars(cntPart.data(), cntPart.data() + cntPart.size(), cnt, 10);
            if (resCnt.ec != std::errc() || resCnt.ptr != cntPart.data() + cntPart.size()) return false;

            if (id <= 0 || cnt <= 0 || cnt > 99) return false;
            size_t idx = indexOf(id);
            if (idx==counts.size() || newCounts[idx] != 0) return false;
            newCounts[idx] = cnt;

            if (comma == std::string_view::npos) break;
            pos = comma + 1;
            if (pos >= body.size()) return false;
        }

        counts = newCounts;
        selectedId = idAt(0);
        return true;
    }

private:
    static size_t indexOf(int id) {
        const auto p=std::lower_bound(std::begin(catalog),std::end(catalog),id,
                                     [](const Row& row,int key){return row.id<key;});
        return p!=std::end(catalog) && p->id==id ? size_t(p-std::begin(catalog)) : std::size(catalog);
    }

    std::array<std::uint8_t, std::size(catalog)> counts{};
    int selectedId = -1;
};

} // namespace p21
