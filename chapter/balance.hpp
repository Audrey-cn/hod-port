#pragma once
#include <cmath>

#include <algorithm>

namespace p21 {

struct Scale {
    Scale(float centerX, float pivotY, float radius, float dropLength)
        : pivot_(pivotY), centerX_(centerX),
          radius_(radius),
          base_(pivotY + dropLength),
          limit_(std::max(0.0f, dropLength - 24.0f)) {}

    float pivot() const {return pivot_;}
    float x(int side) const {
        return centerX_ + (side == 0 ? -radius_ : radius_);
    }

    float y(int side) const {
        return base_ + (side == 0 ? q_ : -q_);
    }

    float previous(int side) const {
        return base_ + (side == 0 ? prevQ_ : -prevQ_);
    }

    int riding() const {
        return rider_;
    }

    template<class Body>
    void step(Body& b, float oldX, float oldY, bool drop) {
        prevQ_ = q_;

        const int oldRider = rider_;
        const bool wasRiding = oldRider != -1 && !drop && b.vy >= 0.0f &&
            std::abs(oldY - previous(oldRider)) < 0.01f &&
            std::abs(oldX - x(oldRider)) <= 24.0f &&
            std::abs(b.x - x(oldRider)) <= 24.0f;

        const float target = wasRiding
            ? (oldRider == 0 ? limit_ : -limit_)
            : 0.0f;
        q_ += std::clamp(target - q_, -1.5f, 1.5f);

        rider_ = -1;
        if (drop || b.vy < 0.0f) {
            return;
        }

        for (int side = 0; side < 2; ++side) {
            if (std::abs(b.x - x(side)) > 24.0f) {
                continue;
            }

            const float platformY = y(side);
            if (b.grounded && b.y < platformY - 0.01f) {
                continue;
            }

            if ((wasRiding && oldRider == side) ||
                (oldY <= previous(side) && b.y >= platformY)) {
                b.y = platformY;
                b.vy = 0.0f;
                b.grounded = true;
                rider_ = side;
                return;
            }
        }
    }

private:
    float pivot_,centerX_;
    float radius_;
    float base_;
    float limit_;
    float q_ = 0.0f;
    float prevQ_ = 0.0f;
    int rider_ = -1;
};

} // namespace p21

