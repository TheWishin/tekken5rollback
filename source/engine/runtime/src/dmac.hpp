#pragma once

#include <cstddef>
#include <cstdint>

namespace ps2::state {
class Stream;
}

namespace ps2::dmac {

void state(ps2::state::Stream &s);

struct Channel {
    std::uint32_t chcr = 0, madr = 0, qwc = 0, tadr = 0, asr[2] = {}, sadr = 0;
    bool paused = false, pause_end = false, tag_end = false;
};
// For skips.hpp: the channels a display list goes through. 8 and 9 move it from and to the scratchpad, `drain` (VIF1 or the GIF)
// empties the ring in main memory that 8 fills.
struct ListChannels {
    Channel from_spr, to_spr, drain;
    std::uint32_t end = 0;     // where the next quadword of the list goes
    bool drained = false;      // the ring is in use, and everything written to it was taken out again
};
ListChannels list_channels();
// Back to what list_channels() gave.
void set_list_channels(const ListChannels &v);

void reset();
void stats();
bool owns(std::uint32_t a);
std::uint32_t read(std::uint32_t a);
void write(std::uint32_t a, std::uint32_t v);
void resume(int ch);
bool ipu_pull(std::uint8_t *qword);
bool ipu_push(const std::uint8_t *qword);

}
