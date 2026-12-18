#pragma once
#include "../base/stage.hpp"
#include "../topology/topology.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace p21::guard {

struct Joint { uint8_t parent, frame, flags; };
struct Sample { int16_t angle; uint8_t length, frame; };
struct Pose { int8_t x, y; Sample node[25]; };
struct Contact { int16_t angle; uint8_t length, width, height, joint, mask; };
struct Key { uint8_t pose, ticks, ease; };
struct Clip { int first, count, length; };

#include "../private/guard.inc"

struct Rect { float x, y, w, h; };

struct Part {
    int frame;
    float x, y;
    int dir;
    float angle;
};

struct Result {
    bool hit = false;
    bool killed = false;
    bool hurt = false;
};

struct Soldier {
    float x, y;
    int hp = health;
    int dir = 1;
    int clip = 0;
    int age = 0;
    int lastHit = -1, cooldown = 0;
    std::array<Part, 16> parts;
    std::array<Rect, 13> boxes;

    Soldier(float px, float py) : x(px), y(py) { pose(); }

    void pose() {
        const Clip& c = clips[clip];
        int a = age;
        if (c.length > 0) {
            a %= c.length;
            if (a < 0) a += c.length;
        }
        int k = 0;
        int acc = 0;
        for (; k < c.count; ++k) {
            int t = keys[c.first + k].ticks;
            if (a < acc + t) break;
            acc += t;
        }
        if (k >= c.count) k = c.count - 1;
        const Key& cur = keys[c.first + k];
        const Key& nxt = keys[c.first + ((k + 1) % c.count)];
        int ticks = cur.ticks;
        if (ticks < 1) ticks = 1;
        float t = static_cast<float>(a - acc) / static_cast<float>(ticks);
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        switch (cur.ease) {
        case 1: t = t * t; break;
        case 2: t = t * (2.0f - t); break;
        case 3: t = t * t * (3.0f - 2.0f * t); break;
        default: break;
        }

        const Pose& pa = poses[cur.pose];
        const Pose& pb = poses[nxt.pose];

        static constexpr float kPi = 3.14159265358979323846f;
        static constexpr float kScale = kPi / 32768.0f;

        float jang[25];
        float jlen[25];
        float jx[25];
        float jy[25];
        uint8_t jframe[25];

        for (int i = 0; i < 25; ++i) {
            const Sample& sa = pa.node[i];
            const Sample& sb = pb.node[i];
            int d = static_cast<int>(sb.angle) - static_cast<int>(sa.angle);
            d = static_cast<int16_t>(d);
            float ang = static_cast<float>(sa.angle) + static_cast<float>(d) * t;
            jang[i] = ang * kScale;
            jlen[i] = static_cast<float>(sa.length) +
                      (static_cast<float>(sb.length) - static_cast<float>(sa.length)) * t;
            jframe[i] = sa.frame;
        }

        float rx = static_cast<float>(pa.x) + (static_cast<float>(pb.x) - static_cast<float>(pa.x)) * t;
        float ry = -42.0f + static_cast<float>(pa.y) +
                   (static_cast<float>(pb.y) - static_cast<float>(pa.y)) * t;

        for (int i = 0; i < 25; ++i) {
            const Joint& j = joints[i];
            int p = j.parent;
            if (p == 255 || p >= 25) {
                jx[i] = rx;
                jy[i] = ry;
                continue;
            }
            float base = jang[p];
            if (j.flags & 4u) jang[i] = base;
            float ang = base + static_cast<float>(j.flags & 3u) * (kPi * 0.5f);
            jx[i] = jx[p] + jlen[i] * std::cos(ang);
            jy[i] = jy[p] + jlen[i] * std::sin(ang);
        }

        for (int i = 0; i < 16; ++i) {
            int idx = drawOrder[i];
            Part& out = parts[i];
            int fr = jframe[idx];
            out.frame = (fr == 255u) ? static_cast<int>(joints[idx].frame) : static_cast<int>(fr);
            out.x = x + dir * jx[idx];
            out.y = y + jy[idx];
            out.dir = dir;
            out.angle = dir * jang[idx];
        }

        for (int i = 0; i < 13; ++i) {
            const Contact& ct = contacts[i];
            int idx = ct.joint;
            float ang = jang[idx] + static_cast<float>(ct.angle) * kScale;
            float cx = jx[idx] + static_cast<float>(ct.length) * std::cos(ang);
            float cy = jy[idx] + static_cast<float>(ct.length) * std::sin(ang);
            float wx = x + dir * cx;
            float wy = y + cy;
            float w = static_cast<float>(ct.width);
            float h = static_cast<float>(ct.height);
            boxes[i].x = wx - w * 0.5f;
            boxes[i].y = wy - h * 0.5f;
            boxes[i].w = w;
            boxes[i].h = h;
        }
    }

    Result tick(const topology19::Terrain& map, Rect player, Rect blade, int swing, int damage=10, bool advance=true)
    {
        Result r;
        float px = player.x + player.w / 2.0f;
        float py = player.y + player.h;

        if (hp <= 0 || player.w <= 0.0f || player.h <= 0.0f)
            return r;
        if (std::fabs(px - x) > 720.0f || std::fabs(py - y) > 400.0f)
            return r;

        if(advance){
        bool attacking = (clip == 2);


        if (attacking) {
            if (age >= clips[2].length) {
                clip = 0;
                age = 0;
                cooldown = 40;
            }
        }

        if (clip != 2) {
            if (cooldown > 0) {
                if (clip != 0) { clip = 0; age = 0; }
                --cooldown;
            } else {
                float dx = px - x;
                float dy = py - y;
                if (std::fabs(dy) <= 32.0f && std::fabs(dx) <= 220.0f) {
                    int ndir = (px < x) ? 1 : -1;
                    float dist = std::fabs(dx);
                    if (dist <= 50.0f) {
                        if (ndir != dir) dir = ndir;
                        if (clip != 2) { clip = 2; age = 0; }
                    } else {
                        int newClip = 0;
                        int newDir = dir;
                        float nx = x;
                        float ny = y;

                        newDir = ndir;
                        float tx = x - newDir * 0.55f;
                        auto groundNew = map.floor(int(tx), int(y) - 3, int(y) + 3);
                        auto groundFwd = map.floor(int(tx - newDir * 10.0f), int(y) - 3, int(y) + 3);
                        bool blocked = map.solid(int(tx - newDir * 10.0f), int(y) - 20);

                        if (groundNew.has_value() && groundFwd.has_value() && !blocked) {
                            newClip = 1;
                            nx = tx;
                            ny = float(*groundNew);
                        }

                        dir = newDir;
                        x = nx;
                        y = ny;
                        if (clip != newClip) { clip = newClip; age = 0; }
                    }
                } else {
                    if (clip != 0) { clip = 0; age = 0; }
                }
            }
        }

        pose();

        }
        bool wasHitThisStep = false;

        for (std::size_t i = 0; i < boxes.size(); ++i) {
            Rect b = boxes[i];
            if (b.w <= 0.0f || b.h <= 0.0f) continue;

            bool canBeBladed = (contacts[i].mask & 3) == 3;


            if (canBeBladed && swing >= 0 && lastHit != swing &&
                blade.w > 0.0f && blade.h > 0.0f) {
                bool overlap = blade.x < b.x + b.w && blade.x + blade.w > b.x &&
                               blade.y < b.y + b.h && blade.y + blade.h > b.y;
                if (overlap) {
                    lastHit = swing;
                    hp = std::max(0, hp - damage);
                    r.hit = true;
                    if (hp == 0) r.killed = true;
                    wasHitThisStep = true;
                    break;
                }
            }
        }

        if (!wasHitThisStep && !r.killed) {
            for (std::size_t i = 0; i < boxes.size(); ++i) {
                Rect b = boxes[i];
                if (b.w <= 0.0f || b.h <= 0.0f) continue;
                bool canHurt = contacts[i].mask==3 || (clip==2 && age>=48 && age<=95);
                if (!canHurt) continue;
                bool overlap = player.x < b.x + b.w && player.x + player.w > b.x &&
                               player.y < b.y + b.h && player.y + player.h > b.y;
                if (overlap) { r.hurt = true; break; }
            }
        }

        if (advance && hp > 0) ++age;

        return r;
    }
};
} // namespace p21::guard
