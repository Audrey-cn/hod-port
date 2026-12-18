#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <variant>
#include <limits>
#include <stdexcept>

namespace stage18 {
using Bytes = std::span<const uint8_t>;
struct Point { int32_t x, y; };
struct Placed {
    Point origin;
    std::vector<uint8_t> params;
    uint32_t depth, type;
};
struct Region {
    Point first, second;
    uint8_t arg6, arg7;
    bool arg8;
    uint32_t arg9;
};
struct Entry {
    int32_t arg4, arg5;
    uint32_t arg6, arg7;
};
struct Request {
    std::string raw_name;
    uint8_t condition;
    std::variant<Placed,Region,Entry> body;
    bool enabled(bool mode) const {
        return (condition!=1 || mode) && (condition!=2 || !mode);
    }
};
uint32_t type_id(std::string_view name);
class Stage {
    std::vector<Request> requests_;
public:
    static Stage decode(Bytes bytes);
    const auto& requests() const {return requests_;}
    // Filter as each manager is consulted. Callers may change availability
    // between requests. File mode and game mode are independent inputs.
    template<class Ready,class Emit>
    void dispatch(bool mode,Ready ready,Emit emit) const {
        for (auto& r:requests_) if (r.enabled(mode) && ready(r.body.index()==0)) emit(r);
    }
};
struct Handle {
    size_t slot = std::numeric_limits<size_t>::max();
    uint64_t version = 0;
    bool operator==(const Handle&) const = default;
};
// A small single-owner pool for placed objects. References are world-local.
// Own the variable parameters, never borrow a span from the source file.
class World {
public:
    struct Object {Placed seed; Point position; Handle parent;};
private:
    struct Slot {Object object;uint64_t version;bool live;};
    std::vector<Slot> slots_;
    std::vector<size_t> free_;
    std::vector<Handle> order_;
public:
    const Object* find(Handle h) const;
    Handle create(const Placed& seed);
    bool move(Handle h,Point point);
    bool remove(Handle h);
    const auto& order() const {return order_;}
};
}
