// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
#pragma once
// G6: where each recording writes in a host-visible ring (staging, vertices, uniforms). Shared by IronVKGS and IronDX12GS;
// no graphics API here, so the fixture (core2_ring_fixture.cpp) drives it against a model of the GPU.
//
// Before, the ring was cut into one fixed share per submission in flight: 16 shares of 42 MiB, 672 MiB of locked system
// memory of which a game writes one or two MiB per submission. Now the recordings share one ring of kSharedParts shares.
// What one recording may write, and the largest request, stay what they were (a share).
//
// An operation may ask two rings, and the second may have to submit: what it got from the first then belongs to the
// submission before the one that uses it. So a finished submission frees what was written before it began, and its own
// bytes wait for the next one to finish (Mark is taken when a recording begins).
#include <algorithm>
#include <cstdint>

namespace coregs::core2 {

class RecordingRing {
public:
  static constexpr std::uint32_t kSharedParts = 4;
  enum class Verdict { placed, full, share_used, too_large };

  // `shared`: the recordings share the whole ring; else slot n writes only in its own fixed part.
  void open(std::uint64_t size, std::uint32_t parts, bool shared) {
    size_ = size;
    share_ = size / std::max(parts, 1u) / 4096u * 4096u;
    shared_ = shared;
    head_ = tail_ = written_ = 0;
  }
  std::uint64_t share() const { return share_; }
  bool shared() const { return shared_; }

  // A recording begins in `slot`. Returns its mark, for finished().
  std::uint64_t begin(std::uint32_t slot) {
    written_ = 0;
    base_ = slot * share_;
    most_ = std::max(most_, head_ - tail_);
    return head_;
  }
  // The submission whose recording began at `mark` is complete, and so is everything submitted before it.
  void finished(std::uint64_t mark) { tail_ = std::max(tail_, mark); }

  // full: an older submission must finish first. share_used: this recording must be submitted first. `alignment` divides
  // the size of the ring (whole MiB) and is a power of two.
  Verdict place(std::uint64_t bytes, std::uint64_t alignment, std::uint64_t &offset) {
    if (bytes > share_) return Verdict::too_large;
    const std::uint64_t in_share = (written_ + alignment - 1) / alignment * alignment;
    if (in_share + bytes > share_) return Verdict::share_used;
    if (!shared_) {
      offset = base_ + in_share;
      written_ = in_share + bytes;
      return Verdict::placed;
    }
    std::uint64_t at = (head_ + alignment - 1) / alignment * alignment;
    if (at % size_ + bytes > size_) at = (at / size_ + 1) * size_;  // never across the end
    if (at + bytes - tail_ > size_) return Verdict::full;
    offset = at % size_;
    head_ = at + bytes;
    written_ = in_share + bytes;
    return Verdict::placed;
  }
  std::uint64_t most_in_flight() const { return std::max(most_, head_ - tail_); }

private:
  std::uint64_t size_ = 0, share_ = 0, base_ = 0;
  std::uint64_t head_ = 0, tail_ = 0;  // only grow; the place in the buffer is the remainder by size_
  std::uint64_t written_ = 0, most_ = 0;
  bool shared_ = false;
};

}  // namespace coregs::core2
