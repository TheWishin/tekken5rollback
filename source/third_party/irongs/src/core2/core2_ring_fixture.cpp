// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
// The rings of core2_ring.hpp against a model: every byte remembers which submission still reads it, the GPU finishes late
// and in order, and no placement may land on a byte in use. The control (bytes freed with their own submission) must fail.
#include "core2_ring.hpp"

#include <cstdio>
#include <deque>
#include <random>
#include <vector>

using coregs::core2::RecordingRing;
static int g_failures = 0;
static void check(bool ok, const char *what) {
  if (!ok) std::printf("core2_ring: %s\n", what), ++g_failures;
}

struct Result { std::uint64_t overwritten = 0, stuck = 0, split = 0, misaligned = 0, placed = 0, waits = 0; };

// Units of 4 KiB. Each operation asks twice and reads both in the recording where it ends, as a draw does.
static Result run(std::uint32_t parts, std::uint32_t slots, bool shared, std::uint64_t biggest, bool early_free, unsigned seed) {
  constexpr std::uint64_t kUnit = 4096, kShareUnits = 64;
  const std::uint64_t units = parts * kShareUnits;
  Result r;
  RecordingRing ring;
  ring.open(units * kUnit, parts, shared);
  std::vector<std::uint64_t> reader(units, 0);  // the last submission that reads this unit
  struct Flight { std::uint64_t serial, mark; };
  std::deque<Flight> flight;
  std::uint64_t serial = 1, done = 0, mark = ring.begin(0);
  std::mt19937 random(seed);
  const auto finish = [&] {
    done = flight.front().serial;
    ring.finished(flight.front().mark);
    flight.pop_front();
    ++r.waits;
  };
  const auto submit = [&] {
    flight.push_back({serial++, mark});
    if (flight.size() >= slots) finish();
    mark = ring.begin(static_cast<std::uint32_t>((serial - 1) % slots));
    if (early_free && !flight.empty()) flight.back().mark = mark;  // the control: its own bytes too
  };
  for (int op = 0; op < 60000; ++op) {
    std::uint64_t at[2], count[2];
    for (int k = 0; k < 2; ++k) {
      count[k] = 1 + random() % (k == 0 ? biggest : std::max<std::uint64_t>(biggest / 4, 1));
      for (int tries = 0;; ++tries) {
        if (tries > 64) { ++r.stuck; return r; }
        const auto v = ring.place(count[k] * kUnit, kUnit, at[k]);
        if (v == RecordingRing::Verdict::placed) break;
        if (v == RecordingRing::Verdict::share_used) submit();
        else if (!flight.empty()) finish();
        else { ++r.stuck; return r; }
      }
      if (at[k] % kUnit != 0) ++r.misaligned;
      at[k] /= kUnit;
      if (at[k] + count[k] > units) { ++r.split; return r; }
      for (std::uint64_t u = at[k]; u < at[k] + count[k]; ++u) {
        if (reader[u] > done && reader[u] != UINT64_MAX) ++r.overwritten;
        reader[u] = UINT64_MAX;  // held by the operation
      }
    }
    for (int k = 0; k < 2; ++k) for (std::uint64_t u = at[k]; u < at[k] + count[k]; ++u) reader[u] = serial;
    ++r.placed;
    if (random() % 8 == 0) submit();
    if (!flight.empty() && random() % 16 == 0) finish();
  }
  return r;
}

int main() {
  std::uint64_t control = 0;
  for (unsigned seed = 1; seed <= 8; ++seed) {
    for (const std::uint64_t biggest : {2ull, 16ull, 48ull, 64ull}) {
      for (const std::uint32_t slots : {2u, 8u, 16u, 24u}) {
        const Result r = run(RecordingRing::kSharedParts, slots, true, biggest, false, seed);
        check(r.overwritten == 0 && r.stuck == 0 && r.split == 0 && r.misaligned == 0 && r.placed == 60000, "a shared ring overwrote, split or stuck");
      }
      const Result fixed = run(3, 3, false, biggest, false, seed);
      check(fixed.split == 0 && fixed.stuck == 0, "fixed parts");
      control += run(RecordingRing::kSharedParts, 16, true, biggest, true, seed).overwritten;
    }
  }
  check(control != 0, "the control, bytes freed with their own submission, was not caught");
  RecordingRing ring;
  ring.open(128ull << 20, 4, true);
  std::uint64_t at = 0;
  check(ring.share() == 32ull << 20 && ring.place((32ull << 20) + 1, 16, at) == RecordingRing::Verdict::too_large, "the largest request is one share");
  if (g_failures == 0) std::printf("core2_ring: all checks passed (control: %llu blocks overwritten)\n", static_cast<unsigned long long>(control));
  return g_failures ? 1 : 0;
}
