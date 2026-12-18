#include "floors.hpp"
#include "../hazards/mechanisms.hpp"
#include <algorithm>
#include <cmath>

namespace topology19 {
namespace {
std::int32_t param(Bytes data, std::size_t offset) noexcept {
    return static_cast<std::int32_t>(
        (std::uint32_t(data[offset]) << 24) | (std::uint32_t(data[offset+1]) << 16)
        | (std::uint32_t(data[offset+2]) << 8) | data[offset+3]);
}
bool on(float x, float cx, int half) noexcept {
    return x >= cx-half && x < cx+half;
}
bool aboard(const Body& b, const Platform& p, bool previous) noexcept {
    const float x = previous ? p.x-p.dx : p.x, y = previous ? p.y-p.dy : p.y;
    return b.grounded && std::abs(b.y-y) < 0.001f && on(b.x,x,p.halfWidth);
}
}

MovingFloors::MovingFloors(const stage18::Stage& stage, bool mode) {
    stage18::Point control{-1,-1};
    for (const auto& req : stage.requests()) {
        const auto* seed = std::get_if<stage18::Placed>(&req.body);
        if (!seed) continue;
        if(!seed->depth)control=(req.raw_name=="switch"&&req.enabled(mode)) ?
            seed->origin : stage18::Point{-1,-1};
        const bool linked=req.raw_name=="+moveFloor";
        if ((!linked && req.raw_name!="moveFloor" && req.raw_name!="moveFloor2") ||
            !req.enabled(mode) || (linked && control.x<0))continue;
        const Bytes data(seed->params);
        if (data.size() < 20 || (data.size()-20)%8) continue;
        const int action = param(data,0);
        // Widths are checked against each OPD frame by export_floors.py.
        constexpr int halfWidths[]={16,24,16,24,24,16};
        if(action<0||action>=int(std::size(halfWidths))||param(data,8)==0)continue;
        Rail rail;
        if(linked){rail.controlX=control.x;rail.controlY=control.y;}
        const int signedSpeed=param(data,12);
        if(signedSpeed>4096||signedSpeed<-4096)continue;
        for (std::size_t off = 20; off < data.size(); off += 8) {
            stage18::Point point{static_cast<std::int16_t>(param(data,off)),
                                 static_cast<std::int16_t>(param(data,off+4))};
            if (rail.points.empty() || point.x != rail.points.back().x ||
                point.y != rail.points.back().y) rail.points.push_back(point);
        }
        rail.init(rail.points,seed->origin,signedSpeed,param(data,4)!=0,param(data,16)==0);
        items_.push_back({action,float(rail.x),float(rail.y),halfWidths[action],0,0});
        rails_.push_back(std::move(rail));
    }
}

void MovingFloors::advance(const stage20::Mechanisms& props,int ticks) noexcept {
    // 823A82D0 broadcasts 522 with the switch's current level when its
    // 0.2 s throw completes (8239C918 consumes the absolute level). A second
    // interaction turns the switch off and stops or restarts the linked rail.
    constexpr int delay=stage20::SwitchDrive::delay(false);
    for(auto& rail:rails_)if(rail.controlX>=0){
        for(const auto& p:props.list)if(p.kind==stage20::Kind::Lever && p.thrown>=0 && p.thrown+delay<=ticks
            && p.x==rail.controlX && p.y==rail.controlY){
            rail.receive(522,p.initial!=(p.start>=0));break;
        }
    }
    advance();
}

void MovingFloors::advance() noexcept {
    for (std::size_t i = 0; i < rails_.size(); ++i) {
        auto& rail = rails_[i];
        auto& p = items_[i];
        rail.step(rail.points);
        p.dx = float(rail.x)-p.x;
        p.dy = float(rail.y)-p.y;
        p.x = float(rail.x);
        p.y = float(rail.y);
    }
}

bool MovingFloors::supports(const Body& b) const noexcept {
    for (const auto& p : items_) if (aboard(b,p,true) || aboard(b,p,false)) return true;
    return false;
}

void MovingFloors::move(const Terrain& terrain, Body& b, float dx, float dy,
                        int halfWidth, int height, bool drop) const noexcept {
    if (drop || dy < 0 || items_.empty() || !terrain.valid()) {
        terrain.move(b,dx,dy,halfWidth,height,drop);
        return;
    }
    const float startX = b.x, startY = b.y;
    const Platform* rider = nullptr;
    for (const auto& p : items_) {
        if (!aboard(b,p,true)) continue;
        rider = &p;
        b.grounded = false;
        dx += p.dx;
        dy = p.dy;
        break;
    }
    terrain.move(b,dx,dy,halfWidth,height,false);
    if (b.ceiling) return;
    if (rider && on(b.x,rider->x,rider->halfWidth) && std::abs(b.y-rider->y)<0.001f) {
        b.y = rider->y;
        b.vy = 0;
        b.grounded = true;
        return;
    }
    const Platform* best = nullptr;
    float earliest = 2;
    for (const auto& p : items_) {
        const float oldGap = p.y-p.dy-startY;
        const float newGap = p.y-b.y;
        if (oldGap < 0 || newGap > 0 || newGap >= oldGap) continue;
        const float fraction = oldGap/(oldGap-newGap);
        const float at = startX + (b.x-startX)*fraction;
        if (fraction >= earliest || !on(at,p.x-p.dx*(1-fraction),p.halfWidth)
            || !on(b.x,p.x,p.halfWidth)) continue;
        earliest = fraction;
        best = &p;
    }
    if (best) {
        b.y = best->y;
        b.vy = 0;
        b.grounded = true;
    }
}
} // namespace topology19
