// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic EE syscall ABI tests. No ELF, BIOS or disc is needed.
#include "hw.hpp"
#include "kernel.hpp"
#include "ps2/generated.hpp"
#include "ps2/state.hpp"
#include "ps2/system.hpp"

#include <cstdint>
#include <cstdio>

namespace {
using namespace ps2;
constexpr std::uint32_t descriptor = 0x3000, status = 0x4000;
int failures = 0;

void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s (thread %d, v0 %lld)\n", what, kernel::current_thread(),
                     static_cast<long long>(g_cpu.r[2].sd[0]));
        ++failures;
    }
}

void start() {
    kernel::reset();
    kernel::start_main_thread(0x10000, 0, 0, 0);
}

// On a switch, return the result seen by the newly running guest thread.
std::int64_t invoke(int n, std::uint32_t a = 0, std::uint32_t b = 0, std::uint32_t c = 0) {
    g_cpu.r[3].w[0] = n;
    g_cpu.r[4].w[0] = a;
    g_cpu.r[5].w[0] = b;
    g_cpu.r[6].w[0] = c;
    kernel::handle_syscall(g_cpu, g_cpu.pc);
    if (g_cpu.pc & kUnwind) kernel::service(g_cpu);
    return g_cpu.r[2].sd[0];
}

void thread_and_semaphore() {
    start();
    check(invoke(0x3C, 0x100, 0x20000, 0x4000) == 0x24000 - 0x2A0, "SetupThread context reserve");
    check(invoke(0x3D, 0x12000, ~0u) == 0x20000, "unbounded heap ends at stack");
    check(invoke(0x3D, 0x12000, 0x1000) == 0x13000, "explicit heap limit");
    st32(descriptor + 4, 0x14000);
    st32(descriptor + 8, 0x30000);
    st32(descriptor + 12, 0x4000);
    st32(descriptor + 16, 0x1234);
    st32(descriptor + 20, 20);
    const int worker = static_cast<int>(invoke(0x20, descriptor));
    check(worker == 2 && invoke(0x22, worker, 77) == worker, "start lower priority worker");
    check(invoke(0x2F) == 1, "main keeps CPU");
    st32(descriptor + 4, 1);
    st32(descriptor + 8, 0);
    const int sema = static_cast<int>(invoke(0x40, descriptor));
    check(sema == 0 && invoke(0x45, sema) < 0, "poll empty semaphore");
    invoke(0x44, sema);
    check(kernel::current_thread() == worker && g_cpu.pc == 0x14000 &&
          g_cpu.r[4].w[0] == 77 && g_cpu.r[28].w[0] == 0x1234, "worker starts with argument and gp");
    check(invoke(0x3E) == 0x13000, "worker inherits heap limit");
    check(invoke(0x47, sema, status) == sema && ld32(status + 12) == 1, "one waiter");

    // A caller's return value must be stored before switching register files.
    check(invoke(0x2D, 1) == -418 && kernel::current_thread() == 1, "ReleaseWait preserves forced-release error");
    check(invoke(0x44, sema) == 1 && kernel::current_thread() == worker, "ReleaseWait caller receives target ID");
    invoke(0x37, 1);
    check(invoke(0x30, 1, status) == 12 && ld32(status + 36) == 2, "suspended semaphore waiter");
    invoke(0x42, sema);
    check(invoke(0x30, 1, status) == 8, "signalled waiter stays suspended");
    check(invoke(0x39, 1) == sema && kernel::current_thread() == 1, "Resume preserves waiter result");
    check(invoke(0x44, sema) == 1 && kernel::current_thread() == worker, "Resume caller receives target ID");

    const auto cpu = g_cpu;
    state::Writer snapshot;
    kernel::state(snapshot);
    check(invoke(0x41, sema) == -425 && kernel::current_thread() == 1, "deleted semaphore wakes waiter with error");
    state::Reader restore(snapshot.out.data(), snapshot.out.size());
    kernel::state(restore);
    g_cpu = cpu;
    check(invoke(-0x43, sema) == sema && kernel::current_thread() == worker, "iSignalSema defers switch");
    kernel::service(g_cpu);
    check(kernel::current_thread() == 1 && g_cpu.r[2].sd[0] == sema, "restored semaphore index and wait list");
    invoke(0x32);
    check(kernel::current_thread() == worker, "SleepThread yields");
    invoke(0x33, 1);
    check(kernel::current_thread() == 1, "WakeupThread preempts");
    st32(status, 0x12345678);
    check(invoke(0x64, 0) == 0 && invoke(-0x68, 2) == 0 && ld32(status) == 0x12345678, "cache calls preserve RAM");
}

int calls = 0;
void callback(Cpu &c, std::uint32_t, std::uint32_t) {
    check(kernel::in_handler() && c.r[4].w[0] == 1 && c.r[6].w[0] == 0xBEEF, "alarm callback ABI");
    ++calls;
    c.pc = c.r[31].w[0];
}

void alarms() {
    start();
    static constexpr std::uint16_t entries[] = {1};
    static constexpr UnitInfo unit{0x18000, 4, callback, entries};
    register_units(&unit, 1);
    const int id = static_cast<int>(invoke(0x18, 2, unit.base, 0xBAD));
    check(id == 1 && scheduled_at(hw::kEventCount + id) == now() + 2 * hblank_cycles(), "alarm uses HBlank cycles");
    g_cpu.budget -= static_cast<int>(2 * hblank_cycles());
    preempt(g_cpu);
    check(kernel::must_unwind() && calls == 0, "expiry queues an alarm before dispatch");
    invoke(0x19, id);
    check(invoke(0x18, 3, unit.base, 0xBEEF) == id, "reuse released alarm ID");
    kernel::service(g_cpu);
    check(calls == 0, "cancelled expiry cannot fire a replacement alarm early");
    g_cpu.budget -= static_cast<int>(3 * hblank_cycles());
    preempt(g_cpu);
    kernel::service(g_cpu);
    check(calls == 1 && !halted(), "replacement alarm fires at its own deadline");
}

void vsync() {
    start();
    st32(status, 0);
    invoke(0x73, status);
    kernel::on_vblank_start();
    check(ld32(status) == 1, "VSync flag delivered");
    st32(status, 0);
    kernel::on_vblank_start();
    check(ld32(status) == 0, "VSync flag is one-shot");
    invoke(0x73, status);
    start();
    kernel::on_vblank_start();
    check(ld32(status) == 0, "reset discards previous program's VSync flag");
}
}

int main() {
    thread_and_semaphore();
    alarms();
    vsync();
    return failures != 0;
}
