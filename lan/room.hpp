#pragma once
#include "../core/cooperative.hpp"
#include <memory>
#include <string>

namespace lan24 {
enum class State {Idle,Listening,Connecting,Handshake,Loading,Ready,Playing,Cleared,Defeated,Closed,Failed};
struct Timing {
    uint32_t updates=0,starved=0,longestGap=0,deepest=0;
    uint64_t physicsUs=0,networkUs=0,emptyUs=0;
    uint32_t slowestUpdate=0,slowestTurn=0,turns=0;
};
struct Config {
    bool host=false;
    std::string ip,code;
    uint16_t port=48224;
    int stage=0;
    bool hard=false;
    roster22::Loadout gear{};
    std::string peerIp;  // optional exact source allowlist on a listening socket
    int players=2;    // Host target, 2..6. Guests discover it from the lobby.
};

// Single owner: all public APIs including destruction run on the game thread.
// The worker exchanges only serialized messages, never borrows assets or Play.
class Room {
    struct Impl;
    std::unique_ptr<Impl> p;
public:
    Room();
    ~Room();
    Room(const Room&)=delete;
    Room& operator=(const Room&)=delete;
    bool start(Config);
    void stop();
    State state() const;
    std::string reason() const;
    // Seat can change while waiting. Stable from Loading until stop.
    int slot() const;
    Timing timing() const;
    int connected() const;
    int capacity() const;
    int stage() const;
    bool hard() const;
    // Load once on Loading using stage() and hard() selected by the host.
    bool load(stage18::Bytes set,stage18::Bytes hit,bool deferReady=false);
    // Android renderer calls this once the stage can actually be drawn.
    // Desktop/headless clients have no upload and use load's default.
    bool presentable();
    // Stable until stop()/start(). Only State::Cleared authorizes persistence.
    native19::Coop* game();
    // Supply a fresh sample every 60 Hz, even when the previous call stalled.
    // A false return means no world update. Edges are buffered internally.
    bool step(native19::Input input);
};
}
