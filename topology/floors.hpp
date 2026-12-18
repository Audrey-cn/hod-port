#pragma once
#include "topology.hpp"
#include "rail.hpp"
#include "../base/stage.hpp"

namespace stage20 {struct Mechanisms;}
namespace topology19 {

struct Platform {
    int action;
    float x, y;
    int halfWidth;
    float dx, dy;
};

// Advance the shared rails once before resolving any riders in a logic step.
class MovingFloors {
public:
    MovingFloors() = default;
    explicit MovingFloors(const stage18::Stage& stage, bool mode = false);
    std::span<const Platform> items() const noexcept { return items_; }
    void advance() noexcept;
    void advance(const stage20::Mechanisms& props,int ticks) noexcept;
    bool supports(const Body& body) const noexcept;
    void move(const Terrain& terrain, Body& body, float dx, float dy,
              int halfWidth = 6, int height = 32, bool drop = false) const noexcept;
private:
    struct Rail : RailMotion {
        std::vector<stage18::Point> points;
        int controlX=-1,controlY=-1;
    };
    std::vector<Platform> items_;
    std::vector<Rail> rails_;
};

} // namespace topology19
