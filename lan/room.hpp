#pragma once
#include "../core/cooperative.hpp"
#include "settlement.hpp"
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace lan24 {
enum class State {Idle,Listening,Connecting,Handshake,Loading,Ready,Playing,Cleared,Defeated,Closed,Failed,Recovering};
// Stage markers for optional per-turn traces (Config::trace). Durations are
// measured inside each process; traces are never sent on the wire.
enum TraceStage : uint8_t {TraceWake=1,TraceWrite,TraceArrive,TraceRead,TraceWait,TraceSim,TraceDisplay};
struct TraceRow {
    uint32_t turn=0;
    uint8_t stage=0,seat=0;
    uint32_t us=0;
};
struct SeatTiming {
    uint32_t turns=0;
    uint64_t arriveUs=0,readUs=0;
    uint32_t slowestArrive=0,slowestRead=0;
};
struct Timing {
    uint32_t updates=0,starved=0,longestGap=0,deepest=0;
    uint64_t physicsUs=0,networkUs=0,emptyUs=0;
    uint32_t slowestUpdate=0,slowestTurn=0,turns=0;
    // Local outbound path: sampled->worker (wake), socket write, response read.
    uint64_t wakeUs=0,writeUs=0,readUs=0;
    uint32_t slowestWake=0,slowestWrite=0,slowestRead=0;
    // Host-side per-seat input arrival/read completion offsets from turn start.
    std::array<SeatTiming,6> seats{};
    std::vector<TraceRow> trace;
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
    bool trace=false; // opt-in local timing rows; does not change wire physics.
    std::string ledger; // optional per-seat persistent settlement journal path.
    // R4 native reconnect: host/guest load only their own persisted journal,
    // validate same-room identity/completion over a fresh TCP connection and
    // exchange commit proof. No process reads another seat's private files.
    bool recover=false;
    uint32_t recoverWindowMs=15000,recoverHoldMs=2000;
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
    // Game-thread explicit local failure (e.g. bounded input-edge journal
    // overflow during sustained overload). Wakes the worker on next stop().
    void abort(const std::string& reason);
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
    // R4 burst catch-up helper: callers gate this short wait to a bounded
    // burst backlog (never the full slow-link queue). Returns true when a
    // canonical batch is available for step().
    bool awaitInput(uint32_t timeoutUs);
    // R6 shared adaptive pacing: true while the room is still accepting
    // local input turns (Playing, not finishing terminal barriers and not in
    // a deferred failure drain). Used by mac/app to stop generating lookahead
    // samples once the world has ended.
    bool inputOpen() const;
    // Persistent two-phase settlement: prepared on clear, committed after the
    // Commit barrier, applied once by the reward persistence path.
    bool settlement(SettlementRecord& out) const;
    bool applySettlementReward();
    // R4 reconnect counters (unique seats confirmed, duplicate reconnects,
    // rejected wrong-session/completion attempts).
    int recovered() const;
    int recoveryDuplicates() const;
    int recoveryRejected() const;
};
}
