#pragma once

#include <algorithm>

namespace p21 {

struct Page {
    int tab = 0;
    int row = 0;

    enum class Intent { None, Close, Use };

    void open() {
        tab = 0;
        row = 0;
    }

    int start(int rows) const {
        if (tab != 0 || row < 0) {
            return 0;
        }
        return (std::min(row,std::clamp(rows,1,1000)-1) / 4) * 4;
    }

    void clamp(int rows) {
        if (tab < 0 || tab > 2) {
            tab = 0;
        }
        if (tab != 0 || rows <= 0) {
            row = 0;
            return;
        }

        const int limit = rows > 1000 ? 1000 : rows;
        if (row < 0) {
            row = 0;
        } else if (row >= limit) {
            row = limit - 1;
        }
    }

    Intent key(unsigned edge, int rows) {
        clamp(rows);

        if ((edge & (1024u | 8u)) != 0) {
            return Intent::Close;
        }

        constexpr unsigned tabMask = (1u << 12) | (1u << 13) | (1u << 14);
        constexpr unsigned rowMask =
            (1u << 15) | (1u << 16) | (1u << 17) | (1u << 18);
        constexpr unsigned pageMask = (1u << 19) | (1u << 20);

        const auto direct=edge&(tabMask|rowMask|pageMask);
        if (direct && (direct&(direct-1))) return Intent::None;
        const unsigned tabs = edge & tabMask;
        if (tabs != 0 && (tabs & (tabs - 1u)) == 0) {
            tab = tabs == (1u << 12) ? 0 : (tabs == (1u << 13) ? 1 : 2);
            row = 0;
            return Intent::None;
        }

        const unsigned rowsSelected = edge & rowMask;
        if (rowsSelected != 0 && (rowsSelected & (rowsSelected - 1u)) == 0) {
            if (tab == 0 && rows > 0) {
                const int offset =
                    rowsSelected == (1u << 15) ? 0 :
                    rowsSelected == (1u << 16) ? 1 :
                    rowsSelected == (1u << 17) ? 2 : 3;
                const int candidate = start(rows) + offset;
                const int limit = rows > 1000 ? 1000 : rows;
                if (candidate < limit) {
                    row = candidate;
                }
            }
            return Intent::None;
        }

        const unsigned pages = edge & pageMask;
        if (pages != 0 && (pages & (pages - 1u)) == 0) {
            if (tab == 0 && rows > 4) {
                const int limit = rows > 1000 ? 1000 : rows;
                const int first = start(rows);
                if (pages == (1u << 19)) {
                    row = first == 0 ? ((limit - 1) / 4) * 4 : first - 4;
                } else {
                    row = first + 4 < limit ? first + 4 : 0;
                }
            }
            return Intent::None;
        }

        const unsigned horizontal = edge & (64u | 128u);
        if (horizontal == 64u || horizontal == 128u) {
            tab = (tab + (horizontal == 64u ? 2 : 1)) % 3;
            row = 0;
            return Intent::None;
        }

        const unsigned vertical = edge & (512u | 256u);
        if (vertical == 512u || vertical == 256u) {
            if (tab == 0 && rows > 0) {
                const int limit = rows > 1000 ? 1000 : rows;
                if (vertical == 512u) {
                    row = row == 0 ? limit - 1 : row - 1;
                } else {
                    row = row == limit - 1 ? 0 : row + 1;
                }
            }
            return Intent::None;
        }

        if ((edge & 1u) != 0 && tab == 0 && rows > 0) {
            return Intent::Use;
        }
        return Intent::None;
    }
};

} // namespace p21
