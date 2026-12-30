// SPDX-License-Identifier: GPL-3.0-or-later
#include "cases.hpp"
#include "ps2/vu_ops.hpp"
#ifdef HAVE_VU0
#include "ps2/vu0_ops.hpp"
#endif
#include <stdexcept>
namespace vt {
Cases corpus() {
    Cases cases;
    upper(cases);
    lower(cases);
    flags(cases);
    control(cases);
    memory(cases);
    efu(cases);
    floats(cases);
#ifdef VU_RANDOM
    random(cases);
#endif
    return cases;
}
std::uint64_t encode(const Case &c, int unit, std::uint8_t *code) {
    const u32 size = unit ? 16384 : 4096;
    if (c.code.empty() || c.code.size() * 8 > size) throw std::invalid_argument(c.name);
    static_assert(sizeof(Pair) == 8);
    const Pair nop{NOP, UNOP};
    for (u32 i = 0; i < size; i += 8) std::memcpy(code+i, &nop, 8);
    std::memcpy(code, c.code.data(), c.code.size() * 8);
    if (unit) return ps2::vu::program_key(code, ps2::vu::reachable(code, size-1, 0), 0);
#ifdef HAVE_VU0
    return ps2::vu0::image_hash(code);
#else
    return 0;
#endif
}
}
