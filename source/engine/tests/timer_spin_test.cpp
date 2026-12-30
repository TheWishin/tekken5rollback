// F7.9 E1: hw::spin_wait_timer against the loop it stands for. For random timer states (mode, divider, count,
// pending event before, inside or after the reads, stopped timers, wrap-around), bounds, per-iteration costs and
// budgets, the translated loop
//     do { v = read32(T_COUNT); budget -= cost; } while (v < below && budget >= 0);
// is run once as is and once after spin_wait_timer; the exit (left or preempted), the last value read and the final
// budget must be identical. A negative control (one extra skipped iteration) must be caught.
#include "hw.hpp"
#include "ps2/generated.hpp"
#include "ps2/system.hpp"

#include <cstdint>
#include <cstdio>
#include <random>

namespace {

struct Outcome {
    bool left;
    std::uint32_t value;
    std::int32_t budget;
    bool operator==(const Outcome &) const = default;
};

Outcome run_loop(std::uint32_t address, std::uint64_t below, std::int32_t cost) {
    for (;;) {
        const std::uint32_t v = ps2::hw::read32(address);
        ps2::g_cpu.budget -= cost;
        if (!(v < below)) return {true, v, ps2::g_cpu.budget};
        if (ps2::g_cpu.budget < 0) return {false, v, ps2::g_cpu.budget};
    }
}

}

int main() {
    std::mt19937_64 rng(0x7E4C0F79u);
    auto pick = [&](std::uint64_t n) { return static_cast<std::uint64_t>(rng() % n); };
    long cases = 0, skipped = 0, failures = 0, control_caught = 0, control_cases = 0;
    std::uint64_t skipped_iterations = 0;
    for (int i = 0; i < 400000; ++i) {
        ps2::hw::reset();
        ps2::set_budget(ps2::g_cpu, 0);
        const int n = static_cast<int>(pick(4));
        const std::uint32_t base = 0x10000000u + 0x800u * static_cast<std::uint32_t>(n);
        // advance to an arbitrary time so that counts start anywhere
        ps2::set_budget(ps2::g_cpu, static_cast<std::int64_t>(pick(1u << 30)));
        ps2::g_cpu.budget = static_cast<std::int32_t>(pick(static_cast<std::uint64_t>(ps2::g_cpu.budget) + 1));
        std::uint32_t mode = static_cast<std::uint32_t>(pick(4)) | static_cast<std::uint32_t>(pick(8)) << 6;  // clock, gate-free bits, CUE 0x80
        if (pick(5) == 0) mode &= ~0x80u;  // stopped
        ps2::hw::write32(base + 0x10, mode);
        std::uint32_t count = static_cast<std::uint32_t>(pick(0x10000));
        if (pick(4) == 0) count = 0xFFFFu - static_cast<std::uint32_t>(pick(64));  // near the wrap
        ps2::hw::write32(base, count);
        ps2::hw::write32(base + 0x20, static_cast<std::uint32_t>(pick(0x10000)));
        const std::int32_t cost = 1 + static_cast<std::int32_t>(pick(pick(3) == 0 ? 400 : 16));
        const std::int64_t budget = static_cast<std::int64_t>(pick(pick(8) == 0 ? 300000 : 20000));
        ps2::set_budget(ps2::g_cpu, budget);
        const std::uint64_t t0 = ps2::now();
        // the timer's event: none, already due (not yet run), or due within / after the reads
        switch (pick(4)) {
        case 0: ps2::schedule(ps2::hw::kEventTimer0 + n, ~0ull, [] {}); break;
        case 1: ps2::schedule(ps2::hw::kEventTimer0 + n, t0 - pick(2000), [] {}); break;
        default: ps2::schedule(ps2::hw::kEventTimer0 + n, t0 + 1 + pick(static_cast<std::uint64_t>(budget) + 1000), [] {}); break;
        }
        const std::uint32_t first = ps2::hw::read32(base);
        std::uint64_t below;
        switch (pick(5)) {
        case 0: below = pick(0x10000); break;
        case 1: below = 0x10000u + pick(1000); break;  // never reached: every read continues
        case 2: below = first; break;
        case 3: below = first + 1; break;
        default: below = first + pick(300); break;
        }
        const Outcome reference = run_loop(base, below, cost);
        // the loop only moved the budget: restoring it restores now() exactly (same origin and allowance)
        ps2::g_cpu.budget = static_cast<std::int32_t>(budget);
        const std::int32_t before = ps2::g_cpu.budget;
        ps2::hw::spin_wait_timer(ps2::g_cpu, base, below, cost);
        const std::int64_t k = (before - ps2::g_cpu.budget) / cost;
        if (k) ++skipped;
        skipped_iterations += static_cast<std::uint64_t>(k);
        const Outcome fast = run_loop(base, below, cost);
        ++cases;
        if (!(fast == reference)) {
            if (failures++ < 10)
                std::fprintf(stderr, "FAIL case %d: timer %d mode %x count %x cost %d budget %lld below %llu: ref (%d,%u,%d) fast (%d,%u,%d)\n", i, n,
                             mode, count, cost, static_cast<long long>(budget), static_cast<unsigned long long>(below), reference.left,
                             reference.value, reference.budget, fast.left, fast.value, fast.budget);
        }
        // negative control: skipping one iteration more than allowed must change the outcome whenever it is possible
        if (k > 0) {  // the closed form acted: one more iteration skipped must be visible
            ps2::g_cpu.budget = static_cast<std::int32_t>(budget - (k + 1) * cost);
            if (ps2::g_cpu.budget >= 0 && reference.left) {
                ++control_cases;
                if (!(run_loop(base, below, cost) == reference)) ++control_caught;
            }
        }
    }
    std::printf("timer_spin: %ld cases, %ld with iterations skipped (%llu iterations), %ld failures; negative control caught %ld/%ld\n",
                cases, skipped, static_cast<unsigned long long>(skipped_iterations), failures, control_caught, control_cases);
    return failures == 0 && control_caught == control_cases && skipped > 0 ? 0 : 1;
}
