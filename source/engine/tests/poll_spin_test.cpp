// hw::spin_poll against the loop it stands for: for random budgets and costs, over words only an event can change (main memory,
// the interrupt status), the loop
//     do { v = read(address); budget -= cost; } while (v == 0 && budget >= 0);
// is run once as is and once with spin_poll in front of the way back; rounds, budget and the last value must be the same.
// Any other address (timers, DMA channels: their value moves with the clock) must leave the budget alone.
#include "hw.hpp"
#include "ps2/generated.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"

#include <cstdint>
#include <cstdio>
#include <random>

namespace {

struct Outcome {
    std::int64_t rounds;  // the last one started with this much of the budget used
    std::int32_t budget;
    std::uint32_t value;
    bool operator==(const Outcome &) const = default;
};

Outcome run(std::int32_t budget, std::int32_t cost, std::uint32_t a, std::uint32_t b, bool fast) {
    ps2::Cpu &c = ps2::g_cpu;
    c.budget = budget;
    for (;;) {
        const std::uint32_t v = ps2::ld32(a) | (b ? ps2::ld32(b) : 0u);
        c.budget -= cost;
        if (v) return {(budget - c.budget) / cost, c.budget, v};
        if (fast) ps2::hw::spin_poll(c, cost, a, b);
        if (c.budget < 0) return {(budget - c.budget) / cost, c.budget, v};
    }
}

}

int main() {
    std::mt19937 rng(0x7E4C0F79u);
    long cases = 0, failures = 0, skipped = 0;
    ps2::hw::reset();
    for (int i = 0; i < 300000; ++i) {
        const std::uint32_t where[] = {rng() % (ps2::kRamSize / 4) * 4, 0x70000000u + rng() % 4096 * 4, 0x1000F000u, 0x1000F010u};
        const std::uint32_t a = where[rng() % 4], b = rng() % 2 ? where[rng() % 4] : 0u;
        const std::int32_t cost = 1 + static_cast<std::int32_t>(rng() % 24);
        const std::int32_t budget = static_cast<std::int32_t>(rng() % (rng() % 4 ? 20000u : 40u));
        if (a < ps2::kRamSize && rng() % 8 == 0) ps2::st32(a, 1u);
        const Outcome plain = run(budget, cost, a, b, false), fast = run(budget, cost, a, b, true);
        ps2::g_cpu.budget = budget;
        ps2::hw::spin_poll(ps2::g_cpu, cost, a, b);
        skipped += ps2::g_cpu.budget != budget;
        ++cases;
        if (!(plain == fast) && failures++ < 10)
            std::fprintf(stderr, "FAIL %08X %08X cost %d budget %d: %lld rounds, budget %d; with spin_poll %lld, %d\n", a, b, cost, budget,
                         static_cast<long long>(plain.rounds), plain.budget, static_cast<long long>(fast.rounds), fast.budget);
        if (a < ps2::kRamSize) ps2::st32(a, 0u);
    }
    for (const std::uint32_t a : {0x10000000u, 0x10000800u, 0x1000D000u, 0x1000A000u, 0x10002010u, 0x10003020u, 0x10003C00u, 0x1000E010u, 0x12001000u, 0x1F801070u}) {
        ps2::g_cpu.budget = 5000;
        ps2::hw::spin_poll(ps2::g_cpu, 7, a);
        ps2::hw::spin_poll(ps2::g_cpu, 7, 0x1000F000u, a);
        if (ps2::g_cpu.budget != 5000 && ++failures) std::fprintf(stderr, "FAIL %08X was taken for memory\n", a);
    }
    std::printf("poll_spin: %ld cases, %ld with rounds taken at once, %ld failures\n", cases, skipped, failures);
    return failures == 0 && skipped > cases / 2 ? 0 : 1;
}
