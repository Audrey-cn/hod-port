#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "../base/stage.hpp"
#include "../topology/topology.hpp"

namespace world22 {

struct Species {
    const char* name;
    int hp, power, left, top, width, height, steps;
    bool ground;
};

#include "../private/species.inc"

struct Entity {
    int kind;
    float x, y;
    int dir, hp, age, lastHit;
};

class Field {
public:
    std::vector<Entity> objects;

    explicit Field(const stage18::Stage& setup, const topology19::Terrain& map) {
        const std::size_t nSpecies = std::size(species);
        std::size_t total = 0;
        // A SET actor may spawn above its feet (FuDokugan starts 88 pixels
        // above the HIT2 floor). Never silently drop an enemy that gates
        // progression. For a failed local search, look down only within the
        // same room as a live enemySwitch. Unrelated spawns remain unchanged.
        std::array<bool,256> gated{};
        for (const auto& request : setup.requests()) {
            if (!request.enabled(false) || request.raw_name != "enemySwitch") continue;
            if (auto* switchAt = std::get_if<stage18::Placed>(&request.body)) {
                auto room = map.room(switchAt->origin.x, switchAt->origin.y-8);
                if (room) gated[room] = true;
            }
        }
        auto support = [&](int x, int y) -> std::optional<int> {
            auto near = map.floor(x,y-4,y+64);
            auto room = map.room(x,y-8);
            if (near || !gated[room]) return near;
            auto bounds = map.bounds(room);
            if (!bounds) return {};
            auto floor = map.floor(x,y+65,bounds->bottom);
            if (!floor || map.room(x,*floor-12)!=room) return {};
            for (int check=y; check<*floor; check+=16) {
                if (map.room(x,check)!=room) return {};
            }
            return floor;
        };

        for (const auto& r : setup.requests()) {
            if (!r.enabled(false)) {
                continue;
            }

            int kind = -1;
            for (std::size_t i = 0; i < nSpecies; ++i) {
                if (r.raw_name == species[i].name) {
                    kind = static_cast<int>(i);
                    break;
                }
            }
            if (kind < 0) {
                continue;
            }

            if (const auto* e = std::get_if<stage18::Entry>(&r.body)) {
                float sx = static_cast<float>(e->arg4);
                float sy = static_cast<float>(e->arg5);
                int dir = e->arg6 ? 1 : -1;

                if (sx < 0.0f || sy < 0.0f) {
                    continue;
                }
                if (sx > static_cast<float>(map.width()) || sy > static_cast<float>(map.height())) {
                    continue;
                }

                if (species[kind].ground) {
                    auto fy = support(static_cast<int>(sx), static_cast<int>(sy));
                    if (!fy) {
                        continue;
                    }
                    sy = static_cast<float>(*fy);
                }

                if (total >= 1024) {
                    throw std::runtime_error("world22::Field instance limit exceeded");
                }
                objects.push_back(Entity{kind, sx, sy, dir, species[kind].hp, 0, -1});
                ++total;
            } else if (const auto* r0 = std::get_if<stage18::Region>(&r.body)) {
                int count = r0->arg6;
                if (count <= 0) {
                    continue;
                }
                if (count > 32) {
                    count = 32;
                }

                float x0 = static_cast<float>(r0->first.x);
                float y0 = static_cast<float>(r0->first.y);
                float x1 = static_cast<float>(r0->second.x);
                float y1 = static_cast<float>(r0->second.y);

                for (int n = 0; n < count; ++n) {
                    float t = (static_cast<float>(n) + 0.5f) / static_cast<float>(count);
                    float sx = x0 + (x1 - x0) * t;
                    float sy = y0 + (y1 - y0) * t;

                    if (sx < 0.0f || sy < 0.0f) {
                        continue;
                    }
                    if (sx > static_cast<float>(map.width()) || sy > static_cast<float>(map.height())) {
                        continue;
                    }

                    if (species[kind].ground) {
                        auto fy = support(static_cast<int>(sx), static_cast<int>(sy));
                        if (!fy) {
                            continue;
                        }
                        sy = static_cast<float>(*fy);
                    }

                    if (total >= 1024) {
                        throw std::runtime_error("world22::Field instance limit exceeded");
                    }
                    objects.push_back(Entity{kind, sx, sy, 1, species[kind].hp, 0, -1});
                    ++total;
                }
            }
        }
    }

    void tick(const topology19::Terrain& map, float px, float py) {
        const int playerRoom = map.room(static_cast<int>(px), static_cast<int>(py) - 12);

        for (auto& obj : objects) {
            if (obj.hp <= 0) {
                continue;
            }

            float dx = obj.x - px;
            float dy = obj.y - py;
            if (dx < -700.0f || dx > 700.0f || dy < -400.0f || dy > 400.0f) {
                continue;
            }

            const Species& sp = species[obj.kind];
            obj.age = (obj.age + 1) % sp.steps;

            int selfRoom = map.room(static_cast<int>(obj.x), static_cast<int>(obj.y) - 12);
            if (playerRoom == 0 || selfRoom == 0 || playerRoom != selfRoom) {
                continue;
            }

            if (sp.ground) {
                float step = 0.325f;
                float nx = obj.x + (px > obj.x ? step : -step);
                int dir = px > obj.x ? 1 : -1;

                float frontX = nx + static_cast<float>(dir) * 2.0f;
                if (map.solid(static_cast<int>(frontX), static_cast<int>(obj.y)-10)) {
                    continue;
                }

                auto fy = map.floor(static_cast<int>(nx), static_cast<int>(obj.y) - 2, static_cast<int>(obj.y) + 2);
                if (!fy) {
                    continue;
                }

                obj.x = nx;
                obj.y = static_cast<float>(*fy);
                obj.dir = dir;
            } else {
                float step = 0.45f;
                float nx = obj.x + (px > obj.x ? step : (px < obj.x ? -step : 0.0f));
                float ny = obj.y + (py > obj.y ? step : (py < obj.y ? -step : 0.0f));

                if (nx < 0.0f || nx > static_cast<float>(map.width()) ||
                    ny < 0.0f || ny > static_cast<float>(map.height())) {
                    continue;
                }

                int nr = map.room(static_cast<int>(nx), static_cast<int>(ny) - 12);
                if (nr != playerRoom) {
                    continue;
                }

                if (map.solid(static_cast<int>(nx), static_cast<int>(ny))) {
                    continue;
                }

                obj.x = nx;
                obj.y = ny;
                if (px != obj.x) {
                    obj.dir = px > obj.x ? 1 : -1;
                }
            }
        }
    }
};

} // namespace world22
