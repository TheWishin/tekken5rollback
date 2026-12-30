// SPDX-License-Identifier: GPL-3.0-or-later
// When a rollback session reads the next pad. Pure logic, no clock (tests/net/net_test.cpp plays two sides against each other).
//
// Both sides want 59.94 frames a second, but one began a little later, lost time while loading or has the slower PC. The side
// ahead then predicts and corrects for both, up to the prediction window, where it stands still again and again. So the side
// ahead gives way: a fraction of a millisecond a frame at first, whole frames at once from two and a half on, and it goes at the
// other PC's speed when that one is slower. The side behind runs as fast as it can: two PCs that both stutter must not wait for
// each other.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace net {

class Pace {
public:
    static constexpr double kFrameMs = 1001.0 / 60.0;

    // Once for every own frame, when its pad is read. mine: my frame minus the newest frame I know the peer has reached;
    // theirs: the same as the peer last reported it. The line's delay is in both, so it drops out of the difference.
    void sample(std::uint32_t frame, int mine, int theirs) {
        if (frame < hold_) return;
        window_[next_++ % window_.size()] = mine - theirs;
        count_ = std::min(count_ + 1, static_cast<unsigned>(window_.size()));
    }

    // Milliseconds from this pad to the next one. peer_period_ms: how long a frame takes on the peer's PC on
    // its own, the time it waits for this side left out (0: not known).
    double next_ms(std::uint32_t frame, int rtt_ms, double peer_period_ms) {
        const bool known = count_ == window_.size();
        const double a = known ? ahead() : 0;
        // How much of the other PC's slowness this side takes over: all of it level or ahead, nothing from a frame behind.
        if (known) follow_ = std::clamp(a + 1, 0., 1.);
        double ms = kFrameMs;
        if (peer_period_ms > kFrameMs * 1.03) ms += follow_ * (std::min(peer_period_ms, kSlowestMs) - kFrameMs);
        double extra = 0;
        if (a >= kJump) {
            const int frames = std::min(kMostFrames, static_cast<int>(a));
            // The peer sees it half a round trip later and I see that another half later: no new estimate before.
            hold_ = frame + 2 + static_cast<std::uint32_t>(std::max(0, rtt_ms) / kFrameMs + 1);
            count_ = 0;
            ++pauses_;
            extra = frames * kFrameMs;
        } else if (a > kFree) {
            extra = (a - kFree) * kGain;
        }
        gave_ms_ += extra;
        return ms + extra;
    }

    // Frames this side is ahead of the other: the mean of the middle 60 % of the last samples. One late packet moves an
    // estimate by a frame or two; the plain mean would call for corrections the next window has to take back.
    double ahead() const {
        if (count_ < window_.size()) return 0;
        auto v = window_;
        std::sort(v.begin(), v.end());
        constexpr std::size_t cut = std::tuple_size_v<decltype(window_)> / 5;
        int sum = 0;
        for (std::size_t i = cut; i < v.size() - cut; ++i) sum += v[i];
        return sum / (2.0 * static_cast<double>(v.size() - 2 * cut));
    }

    unsigned pauses() const { return pauses_; }
    double gave_ms() const { return gave_ms_; }

private:
    static constexpr double kFree = 0.25, kJump = 2.5, kGain = 0.7, kSlowestMs = 100;
    static constexpr int kMostFrames = 4;
    std::array<int, 20> window_{};
    unsigned count_ = 0, next_ = 0, pauses_ = 0;
    double follow_ = 1;  // until the first estimate
    std::uint32_t hold_ = 0;
    double gave_ms_ = 0;
};

}  // namespace net
