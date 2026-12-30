// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 João Alano and GT4Recomp contributors.

#include "hw_present_mode.hpp"

#include <stdexcept>

namespace coregs {

std::atomic<bool> frame_skip_recent{false};
std::atomic<std::int64_t> grid_shift_us{0};

PresentMode parse_present_mode(const char *value) {
  if (value == nullptr || *value == '\0') return PresentMode::fifo;
  const std::string text = value;
  if (text == "fifo") return PresentMode::fifo;
  if (text == "mailbox") return PresentMode::mailbox;
  if (text == "immediate") return PresentMode::immediate;
  throw std::invalid_argument("unknown value \"" + text + "\" (fifo, mailbox or immediate)");
}

const char *present_mode_name(PresentMode mode) {
  switch (mode) {
  case PresentMode::fifo: return "fifo";
  case PresentMode::mailbox: return "mailbox";
  case PresentMode::immediate: return "immediate";
  }
  return "unknown";
}

ironpresent::Intent present_intent(PresentMode mode) {
  return mode == PresentMode::fifo      ? ironpresent::Intent::vsync
         : mode == PresentMode::mailbox ? ironpresent::Intent::lowest_latency
                                        : ironpresent::Intent::unsynchronised;
}

}  // namespace coregs
