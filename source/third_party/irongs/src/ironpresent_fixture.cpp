// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
// IronPresent without a graphics API: the choice for every surface, the DXGI plan, the report, and a model of the clocks
// (a display that is a little slower than the game) with the design before G3.5 as the negative control.
#include "ironpresent.hpp"

#include <cstdio>
#include <utility>
#include <deque>

using namespace coregs::ironpresent;

static int g_failures = 0;
static void check(bool ok, const char *what) {
  if (!ok) std::printf("ironpresent: %s\n", what), ++g_failures;
}

// The rule of before: mailbox and immediate stood in for each other.
static Method old_choice(Intent want, Offers has) {
  if (want == Intent::vsync) return Method::fifo;
  const bool mailbox = want == Intent::lowest_latency;
  if (mailbox ? has.mailbox : has.immediate) return mailbox ? Method::mailbox : Method::immediate;
  return has.immediate ? Method::immediate : has.mailbox ? Method::mailbox : Method::fifo;
}

struct Outcome {
  int late = 0, not_shown = 0, shown = 0;
  double rate = 0, longest_late = 0;
};

// The game releases a VBlank every `guest` ms and works 8 ms on it; the display takes one picture every `refresh` ms and
// queues two. `blocking`: the thread that draws also waits for room in that queue, with up to `backlog` frames before the
// game itself has to stop (Tekken 5's host: 2). Otherwise a picture that finds no room is not shown.
static Outcome simulate(double guest, double refresh, bool blocking, int frames) {
  Outcome out;
  constexpr double kWork = 8.0;
  constexpr std::size_t kQueue = 2, kBacklog = 2;
  double due = 0, now = 0, gs_free = 0, next_flip = 0;
  std::deque<double> queue;    // when the display takes each queued picture
  std::deque<double> backlog;  // when the GS thread is done with each frame
  for (int i = 0; i < frames; ++i) {
    now += kWork;
    while (!backlog.empty() && backlog.front() <= now) backlog.pop_front();
    if (backlog.size() >= kBacklog) now = backlog.front(), backlog.pop_front();
    double at = std::max(now, gs_free);
    while (!queue.empty() && queue.front() <= at) queue.pop_front();
    if (queue.size() >= kQueue && blocking) at = queue.front(), queue.pop_front();
    if (queue.size() < kQueue) {
      next_flip = std::max(next_flip + refresh, std::ceil(at / refresh) * refresh);
      queue.push_back(next_flip);
      ++out.shown;
    } else {
      ++out.not_shown;
    }
    gs_free = at;
    backlog.push_back(gs_free);
    due += guest;  // the host's pace: a late VBlank does not move the next one
    if (now > due) {
      ++out.late;
      out.longest_late = std::max(out.longest_late, now - due);
      if (now - due > 100.0) due = now;
    } else {
      now = due;
    }
  }
  out.rate = 1000.0 * frames / now;
  return out;
}

// A game at `rate` pictures a second with up to `jitter` ms of unevenness on a display at `hz`, the newest ready picture at
// each flip. Pictures start exactly on the flip. Returns how many stayed up longer than usual in the last three quarters.
static int held_pictures(double rate, double hz, double jitter, bool guarded, std::uint64_t &changes) {
  PhaseGuard guard;
  const double refresh = 1000.0 / hz;
  std::vector<double> steps;
  double last = 0;
  std::uint32_t seed = 12345;
  for (int i = 1; i <= 4000; ++i) {
    seed = seed * 1664525u + 1013904223u;
    const double ready = i * 1000.0 / rate + jitter * ((seed >> 16) / 65535.0 - 0.5) + (guarded ? guard.hold_ms() : 0.0);
    const double seen = std::ceil(ready / refresh) * refresh;
    if (last > 0) {
      guard.shown(seen - last);
      if (i > 1000 && seen - last >= 1.0) steps.push_back(seen - last);
    }
    last = seen;
  }
  changes = guard.changes();
  std::vector<double> sorted = steps;
  std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
  const double usual = sorted[sorted.size() / 2];
  return static_cast<int>(std::count_if(steps.begin(), steps.end(), [&](double s) { return s > 1.2 * usual; }));
}

int main() {
  int torn_before = 0;
  for (int bits = 0; bits < 8; ++bits) {
    const Offers has{(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0};
    for (const Intent want : {Intent::vsync, Intent::lowest_latency, Intent::unsynchronised}) {
      const Method m = choose(want, has);
      check(m == Method::fifo || (m == Method::mailbox && has.mailbox) || (m == Method::fifo_latest_ready && has.fifo_latest_ready) ||
                (m == Method::immediate && has.immediate), "a method the surface does not offer");
      check(want == Intent::unsynchronised || tear_free(m), "a torn picture nobody asked for");
      torn_before += want != Intent::unsynchronised && !tear_free(old_choice(want, has));
    }
  }
  check(torn_before > 0, "control: the old rule does not tear, so this check sees nothing");
  const Offers amd{false, true, true}, amd_old_driver{false, false, true}, nvidia{true, true, true};
  check(choose(Intent::lowest_latency, amd) == Method::fifo_latest_ready, "no mailbox: not the latest ready picture");
  check(choose(Intent::lowest_latency, amd_old_driver) == Method::fifo, "no mailbox, no latest ready: not fifo");
  check(choose(Intent::lowest_latency, nvidia) == Method::mailbox, "mailbox there and not used");
  check(choose(Intent::unsynchronised, nvidia) == Method::immediate, "immediate asked for and not used");

  for (const bool tearing : {false, true}) {
    check(!dxgi_plan(Intent::vsync, tearing).allow_tearing && dxgi_plan(Intent::vsync, tearing).sync_interval == 1, "DXGI vsync");
    check(!dxgi_plan(Intent::lowest_latency, tearing).allow_tearing, "DXGI lowest latency may tear");
    check(dxgi_plan(Intent::unsynchronised, tearing).allow_tearing == tearing, "DXGI unsynchronised");
  }

  Report r;
  for (int i = 1; i <= 100; ++i) r.shown(i * 16.0, i * 16.0 + 20.0);
  check(r.intervals().size() == 99 && r.held() == 0 && r.replaced() == 0 && r.depth_max() == 2, "an even run");
  r.shown(1616.0, 1620.0);  // replaced: seen with the one before it
  r.shown(1632.0, 1668.0);  // a refresh late: the old picture stayed up for three refreshes
  r.shown(1650.0, 0.0);
  check(r.replaced() == 1 && r.held() == 1 && r.unknown() == 1 && r.presented() == 103, "replaced, held and unknown pictures");

  // 60 VBlanks a second on a display at 59.9 Hz, 7200 of them: the run of the Ally X bench.
  const Outcome before = simulate(1000.0 / 60.0, 1000.0 / 59.9, true, 7200), after = simulate(1000.0 / 60.0, 1000.0 / 59.9, false, 7200);
  std::printf("display 59.9 Hz, game 60 Hz: blocking: %d late, %.2f VBlanks/s, up to %.1f ms late; IronPresent: %d late, %.2f VBlanks/s, %d not shown\n",
              before.late, before.rate, before.longest_late, after.late, after.rate, after.not_shown);
  check(before.late > 1000, "control: the blocking design is never late here, so this model shows nothing");
  check(after.late == 0 && std::abs(after.rate - 60.0) < 0.01, "the display changed the game's pace");
  check(after.not_shown > 0 && after.not_shown < 20, "pictures not shown: one per refresh missed, no more");
  for (const double hz : {59.94, 60.0, 119.88, 120.0, 144.0}) {
    check(simulate(20.0, 1000.0 / hz, false, 3000).late == 0, "50 Hz game late");
    check(simulate(1000.0 / 60.0, 1000.0 / hz, false, 3000).late == 0, "60 Hz game late");
  }
  std::uint64_t changes = 0;
  for (const double hz : {60.0, 120.0, 119.998}) {
    const int without = held_pictures(60.0, hz, 0.8, false, changes), with = held_pictures(60.0, hz, 0.8, true, changes);
    std::printf("60 in %.3f Hz, on the flip: %d of 3000 pictures held too long, with the guard %d (%llu changes)\n", hz, without, with,
                static_cast<unsigned long long>(changes));
    check(without > 20, "control: nothing to guard against here");
    check(with * 5 < without && changes >= 1 && changes <= 2, "the guard does not settle");
  }
  for (const double hz : {60.0, 120.0, 144.0}) {  // 50 does not divide these: their long intervals are nobody's fault
    held_pictures(50.0, hz, 0.8, true, changes);
    check(changes == 0, "the guard acts on a rate that does not divide the refresh");
  }
  held_pictures(60.0, 144.0, 0.8, true, changes);
  check(changes == 0, "the guard acts on 60 in 144 Hz");
  {  // G6: the cushion. `losing(i)`: whether picture i takes another's place, without and with a picture waiting.
    const auto run = [](int pictures, auto losing, Cushion &cushion) {
      int lost = 0;
      for (int i = 1; i <= pictures; ++i) {
        const bool loses = losing(i, cushion.pictures() != 0);
        lost += loses;
        cushion.picture(loses);
      }
      return lost;
    };
    Cushion none, jitter, fast, rare;
    check(run(20000, [](int, bool) { return false; }, none) == 0 && none.changes() == 0, "a cushion nobody needs");
    const int without = 20000 / 12, with = run(20000, [](int i, bool cushioned) { return !cushioned && i % 12 == 0; }, jitter);
    std::printf("a late picture in twelve: %d of 20000 not shown, with the cushion %d (%llu changes)\n", without, with,
                static_cast<unsigned long long>(jitter.changes()));
    check(with * 50 < without && jitter.pictures() == 1, "the cushion does not settle");
    const int game60at50 = run(20000, [](int i, bool) { return i % 5 == 0; }, fast);
    check(game60at50 == 4000 && fast.covered() < 100, "the cushion stays where it does not help");
    run(20000, [](int i, bool) { return i % 1000 == 0; }, rare);
    check(rare.changes() == 0, "the cushion acts on the one picture a clock difference costs");
  }
  {  // G7: a presenter slower than the display (the ROG Ally X's DX11). Once up, the cushion's pictures are lost at the door, one in two.
    // G6 saw only the replaced ones and stayed up for good; counting the door too, it gives up and leaves the GS thread alone.
    const auto run = [](bool door_counts) {
      Cushion c;
      for (int i = 1; i <= 6; ++i) c.picture(i % 2 == 0);  // three replaced close together: up
      const bool up = c.pictures() == 1;
      for (int i = 1; i <= 2000; ++i) {
        const bool at_door = i % 2 == 0;
        c.picture(door_counts && at_door);
      }
      return std::pair<bool, std::uint64_t>(up, c.covered());
    };
    const auto [g6Up, g6Covered] = run(false);
    const auto [g7Up, g7Covered] = run(true);
    check(g6Up && g7Up && g6Covered >= 2000 && g7Covered < 50, "the cushion gives up when its pictures are lost at the door");
  }
  std::printf("ironpresent: %d failures\n", g_failures);
  return g_failures != 0;
}
