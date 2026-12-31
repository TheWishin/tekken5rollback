// SPDX-License-Identifier: GPL-3.0-or-later
// Fight-only input prediction on the same UDP session as lockstep.
#pragma once

#include "pace.hpp"
#include "transport.hpp"
#include "ps2/rollback.hpp"

#include <array>
#include <chrono>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace ps2::state { class Stream; }

namespace net {

class RollbackDriver {
public:
    using Clock = std::chrono::steady_clock;
    struct Frame {
        ps2::rollback::Pads scripted;
        bool live = true;
        bool finished = false;
    };
    struct Hooks {
        std::uint64_t settings = 0;
        std::function<std::uint64_t()> result_settings;
        std::uint32_t hash_every = 10;
        std::uint16_t keys = 0xfff6u;  // what a live pad may send
        std::function<void(PadInput[2])> rule;  // what the game gets of both players' live pads in one frame; empty: what they sent
        // Run the deterministic match logic on each boundary, including replay.
        // The caller has already done this for the first live frame passed to begin().
        std::function<Frame(std::uint32_t)> match;
        std::function<void(ps2::state::Stream &)> state;
        // Read physical input only when sending a new frame. Numbered from the first live frame.
        std::function<PadInput(std::uint32_t)> sample;
        std::function<bool()> closing;
        std::function<void(std::uint32_t frame, std::uint64_t hash)> confirmed;  // every state that goes to the peer for comparison
        std::function<void(Clock::time_point)> sleep_until;  // a precise one; std::this_thread's when empty
    };
    enum class Result { running, finished, failed };

    // Before the delay is agreed: runs the next eight frames silently and goes back, which measures what a correction costs this
    // PC. running: call again at the next boundary. finished: the machine is at the first live frame again.
    Result rehearse(const Hooks &hooks, Frame first);
    double again_ms() const { return again_ms_; }  // one frame run again, going back included; 0 before a rehearsal

    // Both calls run inside ps2::at_boundary() on the EE thread. The transport has
    // completed its handshake and agreed the delay. Boot and loading stay local.
    Result begin(Transport &peer, unsigned delay, Hooks hooks, Frame first);
    Result step();
    const std::string &error() const { return error_; }
    std::uint32_t frames() const { return confirmed_; }
    std::uint64_t final_hash() const { return final_hash_; }
    // "name=hash" of the parts of a published frame, for a desync report; "" when it is no longer kept.
    std::string parts(std::uint32_t frame) const;
    unsigned rollbacks() const { return rollbacks_; }
    unsigned ends_corrected() const { return ends_corrected_; }  // frames whose place in or out of a round a correction changed
    unsigned replayed() const { return replayed_; }
    unsigned deepest() const { return deepest_; }          // frames the longest correction went back
    unsigned stalls() const { return stalls_; }            // frames that waited for the peer at the end of the prediction window
    double stalled_ms() const { return stalled_ms_; }
    unsigned saved() const { return saved_; }              // frames with a snapshot, and those that needed none
    unsigned unsaved() const { return unsaved_; }
    const Pace &pace() const { return pace_; }
    double busy_ms() const { return busy_ms_; }
    unsigned pad_frames(int side) const { return pad_frames_[side]; }
    double fps() const;

private:
    static constexpr unsigned kWindow = 8, kRehearsal = 8;
    struct Slot {
        Frame match;
        PadInput remote{};
        bool active[2]{};
        bool kept = false;  // there is a snapshot of it
        std::uint64_t hash = 0;  // this and the parts: of a frame whose hash is published
        std::string parts;
    };
    std::array<Slot, kWindow + 2> slots_{};
    Slot &slot(std::uint32_t f) { return slots_[f % slots_.size()]; }
    Result boundary(std::uint32_t f, Frame match);
    Result apply(std::uint32_t f);
    Result fail(const char *why);
    bool settle(std::uint32_t frame);
    void publish(std::uint32_t frame);
    enum class Checked { good, corrected, failed };
    Checked check(std::uint32_t f, bool finished);
    Checked read_pad(std::uint32_t f);
    void sleep_until(Clock::time_point at) const;
    bool stopped();
    Transport *peer_ = nullptr;
    Hooks hooks_;
    unsigned delay_ = 0, ends_corrected_ = 0, rollbacks_ = 0, replayed_ = 0, pad_frames_[2]{};
    std::uint64_t first_ = 0, final_hash_ = 0;
    std::uint32_t present_ = 0, confirmed_ = 0;
    std::string error_, dump_;
    std::array<std::pair<std::uint32_t, std::string>, 16> parts_{};  // of the newest published frames, frame + 1
    unsigned published_ = 0;
    Clock::time_point start_{}, due_{}, end_{}, read_at_{};
    Pace pace_;
    unsigned deepest_ = 0, stalls_ = 0, rehearsed_ = 0, saved_ = 0, unsaved_ = 0;
    double stalled_ms_ = 0, busy_ms_ = 0, again_ms_ = 0;
    double idle_ms_ = 0, stall_ms_ = 0;       // since the last pad was read: waiting for this frame's time, and for the peer
    double extra_ms_ = 0, period_ms_ = 0;     // what the last frame was made longer for the peer; how long one takes by itself
    std::uint64_t rehearsal_hash_ = 0;
    // PS2G_NET_TRACE=<file>: one line per live frame, written at the end of the match.
    struct Traced {
        float at, busy, idle, stalled, next, ahead, period, peer_period;
        std::uint32_t frame, replayed, unconfirmed;
    };
    std::vector<Traced> trace_;
    std::string trace_path_;
    void write_trace() const;
};

}
