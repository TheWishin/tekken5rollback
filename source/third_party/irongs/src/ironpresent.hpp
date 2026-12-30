// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
#pragma once
// IronPresent: the presentation rules shared by every graphics API. Nothing here knows Vulkan or DXGI, so the fixture
// (ironpresent_fixture.cpp) drives it alone, and a future DirectX backend asks the same questions and gets the same answers.
//
// The clocks, from the one that rules to the one that only watches:
//   guest clock    the console's cycles and VBlanks. The only authority over the simulation and the sound.
//   host pace      the host releases one guest VBlank every 1/50 or 1/60 s. It never looks at the display.
//   GS thread      draws and composes each finished frame, then hands the picture over. It never waits for the display.
//   picture queue  bounded. Full: the new picture is not shown, and counted. It never grows into latency.
//   presenter      one thread, the only one that may wait for the display.
//   display        its refresh, fixed or variable. It decides when a picture is seen, never when the next one is made.
//
// What the user asks for (Intent) is a promise about the picture; what the surface offers (Offers) only decides how it is
// kept. Only `unsynchronised` may tear. Before this, `lowest_latency` fell back to the immediate mode where the surface has
// no mailbox, as with AMD's Windows driver, and tore while the menu said it could not.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace coregs::ironpresent {

enum class Intent : std::uint8_t {
  vsync,           // every picture, in order, each at a refresh
  lowest_latency,  // at each refresh the newest picture; never torn
  unsynchronised,  // at once, torn if it must be: only when asked for by name
};

// How a swapchain shows pictures. Vulkan has them by these names; DXGI's are in dxgi_plan().
enum class Method : std::uint8_t { fifo, mailbox, fifo_latest_ready, immediate };

struct Offers {  // fifo is always there, in both APIs
  bool mailbox = false;
  bool fifo_latest_ready = false;
  bool immediate = false;
};

constexpr const char *name(Method m) {
  return m == Method::fifo ? "fifo" : m == Method::mailbox ? "mailbox" : m == Method::fifo_latest_ready ? "fifo_latest_ready" : "immediate";
}
constexpr bool tear_free(Method m) { return m != Method::immediate; }
// A present into a full queue waits for the display inside the driver (measured: 6 to 22 ms).
constexpr bool may_block(Method m) { return m == Method::fifo; }

constexpr Method choose(Intent want, Offers has) {
  if (want == Intent::unsynchronised && has.immediate) return Method::immediate;
  if (want == Intent::vsync) return Method::fifo;
  if (has.mailbox) return Method::mailbox;
  return has.fifo_latest_ready ? Method::fifo_latest_ready : Method::fifo;
}

// Images to ask for: the one on screen, one waiting, one being filled; without a queue to keep, two.
constexpr std::uint32_t swapchain_images(Method m) { return m == Method::immediate ? 2u : 3u; }

// The same promises on a DXGI flip-model swapchain (DirectX 11 and 12), for the backends to come. FLIP_DISCARD with sync
// interval 0 and no tearing flag replaces the waiting picture at the next refresh, which is what a mailbox does. A tearing
// present needs the swapchain flag, the present flag and CheckFeatureSupport(PRESENT_ALLOW_TEARING); without all of them
// Windows shows it untorn, so `immediate` there is a wish too. The frame latency waitable object belongs to the presenter.
struct DxgiPlan {
  std::uint32_t sync_interval;
  bool allow_tearing;
  std::uint32_t buffers;
  std::uint32_t maximum_frame_latency;
};
constexpr DxgiPlan dxgi_plan(Intent want, bool tearing_supported) {
  if (want == Intent::vsync) return {1, false, 3, 2};
  if (want == Intent::unsynchronised && tearing_supported) return {0, true, 2, 1};
  return {0, false, 3, 1};
}

// What the display made of the pictures, from the times it reports. One thread.
class Report {
public:
  // A picture handed to the display at `presented_ms` was seen at `shown_ms` (0: never, or not known).
  void shown(double presented_ms, double shown_ms) {
    ++presented_;
    if (shown_ms <= 0.0) {
      ++unknown_;
      return;
    }
    while (!waiting_.empty() && waiting_.front() <= presented_ms) waiting_.erase(waiting_.begin());
    waiting_.push_back(shown_ms);
    depth_max_ = std::max(depth_max_, waiting_.size());
    depth_sum_ += static_cast<double>(waiting_.size());
    lag_.push_back(static_cast<float>(shown_ms - presented_ms));
    if (last_ > 0.0) {
      const double step = shown_ms - last_;
      if (step < 1.0) {
        ++replaced_;  // a newer picture went out at the same refresh: this one was never seen
        last_ = shown_ms;
        return;
      }
      interval_.push_back(static_cast<float>(step));
      usual_ = usual_ <= 0.0 ? step : usual_ + std::clamp(step - usual_, -1.0, 1.0) / 16.0;
      if (step > 1.5 * usual_) ++held_so_far_;
    }
    last_ = shown_ms;
  }
  static double at(std::vector<float> v, double share) {  // a percentile, by nearest rank
    if (v.empty()) return 0.0;
    const auto rank = static_cast<std::size_t>(std::ceil(share * static_cast<double>(v.size())));
    const auto place = v.begin() + static_cast<std::ptrdiff_t>(std::clamp<std::size_t>(rank, 1, v.size()) - 1);
    std::nth_element(v.begin(), place, v.end());
    return *place;
  }
  const std::vector<float> &intervals() const { return interval_; }
  const std::vector<float> &lags() const { return lag_; }
  // Pictures that stayed up for more than one and a half of the usual interval: a refresh repeated an old picture.
  std::uint64_t held() const {
    const double usual = at(interval_, 0.5);
    return static_cast<std::uint64_t>(std::count_if(interval_.begin(), interval_.end(), [&](float i) { return i > 1.5 * usual; }));
  }
  std::uint64_t held_so_far() const { return held_so_far_; }  // the same against a running usual interval, for a live reading
  std::uint64_t presented() const { return presented_; }
  std::uint64_t replaced() const { return replaced_; }
  std::uint64_t unknown() const { return unknown_; }
  std::size_t depth_max() const { return depth_max_; }
  double depth_mean() const { return lag_.empty() ? 0.0 : depth_sum_ / static_cast<double>(lag_.size()); }

private:
  std::vector<double> waiting_;  // when each picture still on its way is seen
  std::vector<float> interval_, lag_;
  double last_ = 0.0, depth_sum_ = 0.0, usual_ = 0.0;
  std::uint64_t presented_ = 0, replaced_ = 0, unknown_ = 0, held_so_far_ = 0;
  std::size_t depth_max_ = 0;
};

// The game's pace and the display's refresh drift past each other slowly. While a picture is ready just when the display
// flips, some make it and some do not: one stays up a refresh too long and the next is cut short (25 and 8 ms at 120 Hz),
// for as long as the two stay aligned, which can be a whole session. The guard sees those pairs and has the presenter hold
// every picture for half a refresh, or no longer: either way the flip is then half a refresh from where pictures arrive.
// The game, its sound and the GS thread never notice. A rate that does not divide the refresh (50 in 60 or 120, 60 in 144)
// makes long and usual intervals but no short ones, and a variable refresh makes neither: nothing happens there.
class PhaseGuard {
public:
  static constexpr int kPairs = 3, kWithin = 180, kSettle = 30;

  // The thread that learns the shown times: one picture reached the screen `interval_ms` after the one before it (about 0:
  // it was replaced and never seen). Returns true when the hold changed.
  bool shown(double interval_ms) {
    ++frame_;
    if (settle_ > 0) {
      --settle_;
      return false;
    }
    if (usual_ <= 0.0 || (interval_ms > 0.8 * usual_ && interval_ms < 1.2 * usual_)) {
      usual_ = usual_ <= 0.0 ? interval_ms : usual_ + (interval_ms - usual_) / 16.0;
      odd_ = 0;
      return false;
    }
    if (interval_ms > 100.0) {  // a stop, not a missed flip
      long_at_ = 0;
      return false;
    }
    if (++odd_ >= 8) {  // not one usual interval in eight: the rate changed
      usual_ = std::max(interval_ms, 1.0);
      odd_ = 0;
      long_at_ = 0;
      return false;
    }
    if (interval_ms >= 1.2 * usual_) {
      long_at_ = frame_;
      extra_ = interval_ms - usual_;
      return false;
    }
    const bool pair = long_at_ != 0 && interval_ms <= 0.75 * usual_;
    if (!pair) return false;
    long_at_ = 0;
    if (frame_ - first_ > kWithin) pairs_ = 0;
    if (pairs_++ == 0) first_ = frame_;
    if (pairs_ < kPairs) return false;
    pairs_ = 0;
    settle_ = kSettle;
    hold_ms_ = hold_ms_ > 0.0 ? 0.0 : std::min(extra_, usual_) / 2.0;
    ++changes_;
    return true;
  }
  double hold_ms() const { return hold_ms_; }
  std::uint64_t changes() const { return changes_; }

private:
  double usual_ = 0.0, extra_ = 0.0, hold_ms_ = 0.0;
  std::uint64_t frame_ = 0, long_at_ = 0, first_ = 0, changes_ = 0;
  int pairs_ = 0, settle_ = 0, odd_ = 0;
};

// One picture of cushion (G6). At the display's own rate (60 in 60) a picture the GPU ends late misses its flip, the next one
// catches it up, and the newer takes its place: one picture stays two refreshes and one is never seen. With the GPU's time going
// up and down near the flip that comes again and again. Showing both in order instead leaves one picture waiting, which covers the
// next late one, for one refresh more of latency. So: only after several losses close together, given up when it does not help
// (a game faster than the display loses pictures whatever is done), and tried without every so often.
class Cushion {
public:
  static constexpr std::uint64_t kLosses = 3, kWithin = 180, kSettle = 30, kKeep = 3600, kLongest = 8 * kKeep;

  // For each picture about to be shown; `lost`: newer ones took the place of others since the last call. True: changed.
  bool picture(bool lost) {
    ++count_;
    if (lost && count_ >= settled_) {
      if (count_ - first_ > kWithin) losses_ = 0;
      if (losses_++ == 0) first_ = count_;
    }
    if (on_) {
      if (losses_ >= kLosses) {  // no help
        barred_ = count_ + kLongest;
        return turn(false);
      }
      if (count_ - since_ >= keep_) return turn(false);
      return false;
    }
    if (losses_ < kLosses || count_ < barred_) return false;
    // Needed again soon after it was taken away: kept twice as long this time.
    keep_ = changes_ != 0 && count_ - since_ < kKeep ? std::min(keep_ * 2, kLongest) : kKeep;
    return turn(true);
  }
  std::size_t pictures() const { return on_ ? 1u : 0u; }
  std::uint64_t changes() const { return changes_; }
  std::uint64_t covered() const { return covered_ + (on_ ? count_ - since_ : 0u); }  // pictures shown with it

private:
  bool turn(bool on) {
    if (on_) covered_ += count_ - since_;
    on_ = on;
    since_ = count_;
    settled_ = count_ + kSettle;
    losses_ = 0;
    ++changes_;
    return true;
  }
  bool on_ = false;
  std::uint64_t count_ = 0, first_ = 0, losses_ = 0, since_ = 0, settled_ = 0, barred_ = 0, keep_ = kKeep, changes_ = 0, covered_ = 0;
};

// Why a picture that was asked for never reached the screen's queue.
enum class NotShown : std::uint8_t { queue_full, slot_held, copy_pending, replaced, no_room, count };
constexpr const char *name(NotShown why) {
  switch (why) {
  case NotShown::queue_full: return "queue full";
  case NotShown::slot_held: return "picture in use";
  case NotShown::copy_pending: return "copy pending";
  case NotShown::replaced: return "newer one came";
  default: return "display stopped";
  }
}

}  // namespace coregs::ironpresent
