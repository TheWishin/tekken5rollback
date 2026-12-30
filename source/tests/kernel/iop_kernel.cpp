// SPDX-License-Identifier: GPL-3.0-or-later
// Drive the IOP kernel through installed library exports and synthetic threads.
#include "iop/kernel.hpp"
#include "ps2/state.hpp"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {
namespace io = ps2::iop;
namespace k = io::kernel;
using Word = std::uint32_t;
constexpr Word params = 0x50000, result = params + 32;
int failures = 0;

void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", what);
        ++failures;
    }
}

// Look up existing IDs by name. Reinstall the real handlers before dispatch.
struct Exports {
    Word create = io::register_hle("thbase", 4, {});
    Word start = io::register_hle("thbase", 6, {});
    Word remove = io::register_hle("thbase", 5, {});
    Word alarm = io::register_hle("thbase", 35, {});
    Word cancel = io::register_hle("thbase", 37, {});
    Word sema = io::register_hle("thsemap", 4, {});
    Word signal = io::register_hle("thsemap", 6, {});
    Word wait = io::register_hle("thsemap", 8, {});
    Word poll = io::register_hle("thsemap", 9, {});
    Word event = io::register_hle("thevent", 4, {});
    Word set = io::register_hle("thevent", 6, {});
    Word wait_flag = io::register_hle("thevent", 10, {});
    Word poll_flag = io::register_hle("thevent", 11, {});
    Word heap = io::register_hle("heaplib", 4, {});
    Word destroy = io::register_hle("heaplib", 5, {});
    Word allocate = io::register_hle("heaplib", 6, {});
    Word release = io::register_hle("heaplib", 7, {});
    Exports() { k::install_libraries(); }
};

Word call(Word id, Word a = 0, Word b = 0, Word c = 0, Word d = 0) {
    io::Cpu cpu{};
    cpu.r[4] = a;
    cpu.r[5] = b;
    cpu.r[6] = c;
    cpu.r[7] = d;
    io::call_hle(cpu, id);
    return cpu.r[2];
}

void advance(Word ticks) { io::run(ticks * io::kClockDivider); }

void threads(const Exports &fn) {
    const Word free = k::free_total();
    io::set_ram32(params, 0);
    io::set_ram32(params + 4, 0);
    io::set_ram32(params + 8, 0);
    io::set_ram32(params + 12, 1);
    const Word sema = call(fn.sema, params);
    const Word flag = call(fn.event, params);
    std::vector<Word> order;
    const Word entry = k::hle_stub([&](io::Cpu &cpu) {
        const Word number = cpu.r[4];
        order.push_back(number);
        if (number == 1) {
            cpu.r[4] = flag;
            cpu.r[5] = 3;
            cpu.r[6] = 0x10; // all requested bits, clear those bits on success
            cpu.r[7] = result;
            io::call_hle(cpu, fn.wait_flag);
        } else {
            cpu.r[4] = sema;
            io::call_hle(cpu, fn.wait);
        }
    });
    io::set_ram32(params + 8, entry);
    io::set_ram32(params + 12, 0x310);
    Word ids[3];
    for (Word i = 0; i < 3; ++i) {
        io::set_ram32(params + 16, i == 1 ? 12 : 24);
        ids[i] = call(fn.create, params);
        check(call(fn.start, ids[i], i) == 0, "start synthetic waiter");
    }
    advance(64);
    check(order == std::vector<Word>{1, 0, 2}, "priority then ready order");
    check(k::free_total() == free - 3 * 0x400, "thread stacks round to 256 bytes");
    check(call(fn.remove, ids[1]) == Word(-414), "cannot delete waiting thread");
    check(call(fn.set, flag, 5) == 0 && call(fn.poll_flag, flag, 3) == Word(-421), "AND needs both bits");
    check(call(fn.poll_flag, flag, 3, 1, result) == 0 && io::ram32(result) == 5, "OR reports complete pattern");
    ps2::state::Writer state;
    state.set_version(10);
    io::state(state);
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) {
            ps2::state::Reader load(state.out.data(), state.out.size());
            load.set_version(10);
            io::state(load);
        }
        check(call(fn.signal, sema) == 0 && call(fn.poll, sema) == Word(-419), "waiter consumes signal");
        advance(32);
        check(call(fn.remove, ids[0]) == 0 && call(fn.remove, ids[2]) == Word(-414), "FIFO wakes one waiter");
        check(call(fn.set, flag, 2) == 0 && io::ram32(result) == 7, "report flags before clearing");
        check(call(fn.poll_flag, flag, 4, 0x20, result) == 0 && io::ram32(result) == 4, "preserve unrelated bit");
        check(call(fn.poll_flag, flag, 4) == Word(-421), "clear all on successful poll");
        call(fn.signal, sema);
        advance(32);
        check(call(fn.remove, ids[1]) == 0 && call(fn.remove, ids[2]) == 0, "woken threads exit");
        check(k::free_total() == free, "stack space returned after replay");
    }
}

void alarms(const Exports &fn) {
    std::vector<Word> fired;
    const Word handler = k::hle_stub([&](io::Cpu &cpu) {
        check(k::in_interrupt(), "alarm callback runs in interrupt context");
        fired.push_back(cpu.r[4]);
        cpu.r[2] = fired.size() == 1 ? 7 : 0;
    });
    io::set_ram32(params, 20);
    io::set_ram32(params + 4, 0);
    for (Word arg : {3, 4, 5}) check(call(fn.alarm, params, handler, arg) == 0, "schedule alarm");
    check(call(fn.cancel, handler, 4) == 0, "cancel middle alarm");
    advance(20);
    check(fired.empty(), "deadline excluded at slice boundary");
    advance(1);
    check(fired == std::vector<Word>{3, 5}, "simultaneous alarms preserve insertion order");
    advance(7);
    check(fired == std::vector<Word>{3, 5, 3}, "nonzero return rearms after requested delay");
    advance(100);
    check(fired.size() == 3, "zero return stops alarms");
}

void heap(const Exports &fn) {
    const Word free = k::free_total();
    const Word heap_id = call(fn.heap, 4096);
    const Word a = call(fn.allocate, heap_id, 1);
    const Word b = call(fn.allocate, heap_id, 257);
    check(a && b == a + 256 && k::free_total() == free - 768, "bottom allocation and rounding");
    check(k::alloc(256, 2, b) == 0, "fixed allocation rejects overlap");
    call(fn.release, heap_id, a);
    check(k::free_max() < k::free_total(), "hole splits free area");
    check(call(fn.allocate, heap_id, 256) == a, "reuse freed gap");
    call(fn.destroy, heap_id);
    check(k::free_total() == free && k::free_max() == free, "heap deletion releases all live blocks");
    check(!k::alloc(0xFFFFFF00u), "reject overflowing bottom allocation");
    check(!k::alloc(0xFFFFFFFFu, 1), "reject size that wraps when rounded");
    check(!k::alloc(256, 2, 0xFFFFFF00u), "reject fixed address whose end wraps");
    check(k::free_total() == free && k::free_max() == free, "failed allocations leave accounting intact");
}
} // namespace

int main() {
    io::reset();
    const Exports fn;
    threads(fn);
    alarms(fn);
    heap(fn);
    return failures ? 1 : 0;
}
