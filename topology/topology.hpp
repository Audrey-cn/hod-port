#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace topology19 {

using Bytes = std::span<const std::uint8_t>;
struct Spawn { int x, y; bool right; };
std::vector<Spawn> spawns(Bytes set);

struct Body {
    float x, y;                       // foot centre in world pixels (+Y down)
    float vx = 0, vy = 0;
    bool grounded = false, wall = false, ceiling = false;
};

struct Bounds { int left, top, right, bottom; };  // right and bottom exclusive

// Owns a copy of the decoded cells. Loading malformed input leaves valid() false.
class Terrain {
public:
    Terrain() = default;
    explicit Terrain(Bytes hit);
    bool valid() const noexcept { return !cells_.empty(); }
    int width() const noexcept { return columns_ * 16; }
    int height() const noexcept { return rows_ * 16; }
    std::uint8_t tile(int x, int y) const noexcept;
    std::uint8_t room(int x, int y) const noexcept;
    std::optional<Bounds> bounds(std::uint8_t id) const noexcept;
    std::span<const std::uint8_t> neighbors(std::uint8_t id) const noexcept;
    // True for walls/ceilings or filled slope geometry. One-way ledges
    // provide a landing surface but do not obstruct lateral movement.
    // Overlay only empty tiles in a breakable niche. Sloped ceilings
    // and supporting HIT2 cells remain in the underlying tile layer.
    void block(Bounds b, bool value);
    bool solid(int x, int y) const noexcept;
    bool platform(int x, int y) const noexcept;
    bool wall(int x, int y) const noexcept;
    // Pixel penetration corrections for the static hit layer, signed +Y down.
    int floorPush(int x, int y, bool skipOneWay = false) const noexcept;
    int ceilingPush(int x, int y) const noexcept;
    // First supporting surface in the closed interval [top, bottom].
    std::optional<int> floor(int x, int top, int bottom, bool platforms = true) const noexcept;
    // dx/dy are displacements. Caller integrates gravity and chooses velocity.
    // Blocked axes have their velocity zeroed. Set drop during a down-jump.
    void move(Body& b, float dx, float dy, int halfWidth = 6, int height = 32,
              bool drop = false) const noexcept;
private:
    struct Cell { std::uint8_t room, tile; bool blocked=false; };
    int columns_ = 0, rows_ = 0;
    std::vector<Cell> cells_;
    std::vector<Bounds> rooms_;
    std::vector<std::vector<std::uint8_t>> graph_;
    const Cell* cell(int x, int y) const noexcept;
};
} // namespace topology19
