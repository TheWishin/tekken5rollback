#pragma once

#include <cstddef>
#include <cstdint>

namespace ps2::state {
class Stream;
}

namespace ps2::vif {

void state(ps2::state::Stream &s);

void reset();
void reset_vu_side();
// VIF1 as the VU thread runs it, for that thread's own step back (gs/redo.hpp)
void vu_side_state(ps2::state::Stream &s);
void stats();
// skip: words at the start that do not reach the VIF (a DMA tag hands over only its upper half).
void transfer(int unit, const std::uint8_t *data, std::uint32_t qwc, std::uint32_t skip = 0);
bool stalled(int unit);
std::size_t queued_words(int unit);
std::uint32_t read(int unit, std::uint32_t reg);
void write(int unit, std::uint32_t reg, std::uint32_t value);

}
