#pragma once

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>

namespace p22::net {

class HashWindow {
public:
    enum class Check { Equal, Pending, Expired, Different };

    void append(uint32_t tick, uint64_t digest) {
        if (exhausted_) throw std::invalid_argument("tick space exhausted");
        if (!next_) {
            if (tick != 0) {
                throw std::invalid_argument("first tick must be zero");
            }
        } else if (tick != *next_) {
            throw std::invalid_argument("tick must be the next sequential value");
        }

        records_[tick % capacity_] = Record{tick, digest};
        if (tick == std::numeric_limits<uint32_t>::max()) {
            next_.reset();
            exhausted_ = true;
        } else {
            next_ = tick + 1;
        }
    }

    Check compare(uint32_t tick, uint64_t peerDigest) const {
        if (!has_records() || is_future(tick)) {
            return Check::Pending;
        }
        if (is_expired(tick)) {
            return Check::Expired;
        }
        return at(tick) == peerDigest ? Check::Equal : Check::Different;
    }

    uint64_t at(uint32_t tick) const {
        if (!has_records() || is_future(tick) || is_expired(tick)) {
            throw std::out_of_range("tick is not in the hash window");
        }
        const Record& record = records_[tick % capacity_];
        if (record.tick != tick) {
            throw std::out_of_range("tick is not in the hash window");
        }
        return record.digest;
    }

private:
    struct Record {
        uint32_t tick;
        uint64_t digest;
    };

    static constexpr uint32_t capacity_ = 128;

    bool has_records() const noexcept {
        return next_.has_value() || exhausted_;
    }

    bool is_future(uint32_t tick) const noexcept {
        return next_.has_value() && tick >= *next_;
    }

    bool is_expired(uint32_t tick) const noexcept {
        const uint32_t latest = next_.has_value() ? *next_ - 1
                                                  : std::numeric_limits<uint32_t>::max();
        return latest >= capacity_ && tick <= latest - capacity_;
    }

    std::array<Record, capacity_> records_{};
    std::optional<uint32_t> next_;
    bool exhausted_ = false;
};

}  // namespace p22::net
