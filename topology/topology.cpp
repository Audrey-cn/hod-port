#include "topology.hpp"

#include <algorithm>
#include <cmath>

namespace topology19 {
namespace {
unsigned be16(Bytes b, std::size_t p) {
    return (unsigned(b[p]) << 8) | b[p + 1];
}

unsigned be32(Bytes b, std::size_t p) {
    return (be16(b, p) << 16) | be16(b, p + 2);
}

bool slope(unsigned t) { return (t >> 6) != 0 && t != 255; }
bool underside(unsigned t) { return slope(t) && (t & 2); }

// The top two bits select a 1:1, 1:2, or 1:4 run. Bits 4-5 select
// the section of a long ramp. Bit 2 mirrors the ramp horizontally.
int edge(unsigned t, int x) {
    if (!slope(t)) return (t & 0x34) == 0x30 ? 8 : 0;
    int dx = (t & 4) ? (15 - (x & 15)) : (x & 15);
    return ((t & 0x30) >> 2) + (dx >> ((t >> 6) - 1));
}
}

std::vector<Spawn> spawns(Bytes b) {
    if (b.size() < 36 || be32(b, 0) != 0x5353442a) return {};
    auto off = be32(b, 4), end = be32(b, 8), count = be16(b, 24);
    if (off < 36 || end < off || end > b.size() || count > (end - off) / 4) return {};
    std::vector<Spawn> out;
    out.reserve(count);
    for (unsigned i = 0; i < count; ++i, off += 4) {
        const int packed = static_cast<std::int16_t>(be16(b, off));
        out.push_back({packed >> 1, static_cast<std::int16_t>(be16(b, off + 2)), bool(packed & 1)});
    }
    return out;
}

Terrain::Terrain(Bytes b) {
    if (b.size() < 16 || be32(b, 0) != 0x2a48542a) return;
    const int w = be16(b, 4), h = be16(b, 6);
    const unsigned offset = be32(b, 8), count = be32(b, 12);
    if (!w || !h || count > 255 || offset < 16 || offset > b.size() ||
        std::size_t(w) * h != (b.size() - offset) / 2 || ((b.size() - offset) & 1)) return;
    std::vector<std::vector<std::uint8_t>> graph(count + 1);
    std::size_t cursor = 16;
    for (unsigned i = 1; i <= count; ++i) {
        if (cursor >= offset) return;
        const auto len = b[cursor++];
        if (len > offset - cursor) return;
        for (unsigned j = 0; j < len; ++j) {
            const auto id = b[cursor++];
            if (!id || id > count) return;
            graph[i].push_back(id);
        }
    }
    std::vector<Bounds> rooms(count + 1, {16*w, 16*h, 0, 0});
    std::vector<Cell> cells;
    cells.reserve(std::size_t(w)*h);
    cursor = offset;
    for (int y = 0; y < h*16; y += 16) {
        for (int x = 0; x < w*16; x += 16, cursor += 2) {
            const auto id = b[cursor];
            if (id > count) return;
            cells.push_back({id, b[cursor + 1]});
            auto& box = rooms[id];
            box.left = std::min(box.left, x);
            box.top = std::min(box.top, y);
            box.right = std::max(box.right, x+16);
            box.bottom = std::max(box.bottom, y+16);
        }
    }
    columns_ = w;
    rows_ = h;
    cells_.swap(cells);
    rooms_.swap(rooms);
    graph_.swap(graph);
}

const Terrain::Cell* Terrain::cell(int x, int y) const noexcept {
    if (x < 0 || y < 0 || x >= width() || y >= height() || !valid()) return nullptr;
    return &cells_[std::size_t(y >> 4)*columns_ + (x >> 4)];
}
std::uint8_t Terrain::tile(int x, int y) const noexcept {
    auto c = cell(x,y);
    return c && !c->blocked ? c->tile : 3;
}
void Terrain::block(Bounds b,bool value) {
    if(!valid() || b.left<0 || b.top<0 || b.right>width() || b.bottom>height() ||
       ((b.left|b.top|b.right|b.bottom)&15))return;
    for(int y=b.top;y<b.bottom;y+=16)for(int x=b.left;x<b.right;x+=16){
        auto& c=cells_[std::size_t(y>>4)*columns_+(x>>4)];
        if(!c.tile)c.blocked=value;
    }
}
std::uint8_t Terrain::room(int x, int y) const noexcept {
    auto c = cell(x,y);
    return c ? c->room : 0;
}
std::optional<Bounds> Terrain::bounds(std::uint8_t id) const noexcept {
    if (!id || id >= rooms_.size() || rooms_[id].right == 0) return {};
    return rooms_[id];
}
std::span<const std::uint8_t> Terrain::neighbors(std::uint8_t id) const noexcept {
    if (id >= graph_.size()) return {};
    return graph_[id];
}
bool Terrain::wall(int x, int y) const noexcept {
    const auto t = tile(x,y);
    if (!(t & 2)) return false;
    return !underside(t) || (y & 15) <= edge(t,x);
}
bool Terrain::solid(int x, int y) const noexcept {
    const auto t = tile(x,y);
    if (slope(t)) return underside(t) ? (y & 15) <= edge(t,x) : (y & 15) >= edge(t,x);
    return t & 2;
}
bool Terrain::platform(int x, int y) const noexcept {
    const auto t = tile(x,y);
    return !slope(t) && (t & 3) == 1;
}
int Terrain::floorPush(int x, int y, bool skipOneWay) const noexcept {
    int total = 0;
    while (total >= -16) {
        const auto t = tile(x,y);
        if (!(t & 1) || (skipOneWay && !(t & 2)) || underside(t)) break;
        const int amount = -(y & 15)-1;
        if (slope(t)) return std::min(0, total + amount + edge(t,x));
        if (t == 0x21 && amount < -8) break;
        if (t == 0x31) return amount > -8 ? 0 : total + amount + 8;
        total += amount;
        if (y < 0) y = -1;
        else y += amount;
    }
    return total;
}
int Terrain::ceilingPush(int x, int y) const noexcept {
    int total = 0;
    while (total <= 16) {
        const auto t = tile(x,y);
        if (!(t & 2)) break;
        if (underside(t)) return std::max(0, total + edge(t,x) + 1 - (y & 15));
        const int amount = 16 - (y & 15);
        total += amount;
        if (y >= height()) y = height();
        else y += amount;
    }
    return total;
}
std::optional<int> Terrain::floor(int x, int top, int bottom, bool platforms) const noexcept {
    if (!valid() || x < 0 || x >= width()) return {};
    bottom = std::min(bottom,height()-1);
    for (int row = std::max(top,0) & ~15; row <= bottom; row += 16) {
        auto t = tile(x,row);
        if (!(t & 1) || underside(t) || (!platforms && platform(x,row))) continue;
        const int y = row + edge(t,x);
        if (y >= top && y <= bottom) return y;
    }
    return {};
}

void Terrain::move(Body& b, float dx, float dy, int hw, int h, bool drop) const noexcept {
    if (!valid() || hw < 1 || hw > width()/2 || h < 1 || h > height() ||
        !std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(b.x) || !std::isfinite(b.y)) return;
    b.x = std::clamp(b.x, float(hw), float(width()-hw));
    b.y = std::clamp(b.y, float(h), float(height()));
    dx = std::clamp(dx, float(-width()), float(width()));
    dy = std::clamp(dy, float(-height()), float(height()));
    const auto steps = std::max(1, int(std::ceil(std::max(std::abs(dx),std::abs(dy)))));
    const float x0 = b.x, y0 = b.y;
    b.wall = b.ceiling = false;
    if (dy < 0 || (drop && platform(int(b.x),int(b.y)))) b.grounded = false;
    for (int i = 1; i <= steps; ++i) {
        const float next = b.wall ? b.x : x0 + dx * (float(i)/steps);
        const int cx = int(next);
        const auto near = b.grounded ? floor(cx, int(b.y)-1, int(b.y)+1,!drop) : std::nullopt;
        const float fy = near ? float(*near) : b.y;
        bool hit = next < hw || next > width()-hw;
        if (next != b.x && !hit) {
            const int side = dx > 0 ? int(std::ceil(next))+hw-1 : int(next)-hw;
            // The centre rides a ramp; the leading toe can overlap its
            // neighbouring backing block by at most one half-width.
            int end = int(std::ceil(fy))-1;
            if (near && slope(tile(cx, *near))) end -= hw;
            for (int row = int(fy)-h; row <= end; ++row) {
                if (wall(side,row)) { hit = true; break; }
            }
        }
        if (hit) {
            b.wall = true;
            b.vx = 0;
        } else {
            b.x = next;
            b.y = fy;
            b.grounded = near.has_value();
        }
        if (dy < 0) {
            if (b.ceiling) continue;
            const float ny = y0 + dy * (float(i)/steps);
            const int head = int(std::floor(ny))-h;
            for (int col = int(b.x)-hw; col < int(std::ceil(b.x))+hw; ++col) {
                if (wall(col,head)) {
                    b.ceiling = true;
                    b.vy = 0;
                    b.y = float(head+1+h);
                    break;
                }
            }
            if (!b.ceiling) b.y = ny;
        } else {
            const float ny = b.y + dy / steps;
            auto land = floor(int(b.x),int(std::ceil(b.y)),int(ny),!drop);
            if (land || ny >= height()) {
                b.y = float(land.value_or(height()));
                b.vy = 0;
                b.grounded = true;
            } else {
                b.y = ny;
                b.grounded = false;
            }
        }
    }
}
} // namespace topology19
