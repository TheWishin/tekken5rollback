// SPDX-License-Identifier: GPL-3.0-or-later
// Link a synthetic IRX, call its imports, then exercise the module lifecycle.
#include "iop/io.hpp"
#include "iop/kernel.hpp"
#include "ps2/state.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
using namespace ps2::iop;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return false; } } while (false)

std::vector<std::uint8_t> image() {
    constexpr unsigned segment = 0x100;
    std::vector<std::uint8_t> data(0x200);
    auto put = [&](unsigned at, std::uint32_t value) { std::memcpy(data.data() + at, &value, 4); };
    std::memcpy(data.data(), "\x7f" "ELF\1\1\1", 7);
    put(16, 0x0008ff81); // MIPS, IRX v2
    put(20, 1);
    put(28, 52);
    put(32, 0xc0);
    put(40, 52 | (32 << 16));
    put(44, 2 | (40 << 16));
    put(48, 1);
    put(52, 0x70000080); // IOP module description
    put(56, 0x80);
    put(84, 1); // PT_LOAD
    put(88, segment);
    put(100, 0x100);
    put(104, 0x180);
    put(0x88, 0x20); // gp
    put(0x8c, 0x100);
    put(0x94, 0x80);
    std::memcpy(data.data() + 0x9a, "fixture", 7);
    put(0xc4, 9); // SHT_REL, one R_MIPS_32 relocation
    put(0xd0, 0xf0);
    put(0xd4, 8);
    put(0xf0, 0x18);
    put(0xf4, 2);
    put(segment + 0x18, 0x34);

    // Return 2 for start (removable) or 1 for stop (negative argc).
    put(segment,      0x0080102a); // slt v0,a0,zero
    put(segment + 4,  0x00021023); // subu v0,zero,v0
    put(segment + 8,  0x03e00008); // jr ra
    put(segment + 12, 0x24420002); // addiu v0,v0,2
    auto import_stub = [&](unsigned offset, const char *library, unsigned index) {
        put(segment + offset, 0x41e00000);
        std::memcpy(data.data() + segment + offset + 12, library, std::strlen(library));
        put(segment + offset + 20, 0x03e00008);
        put(segment + offset + 24, 0x24000000 | index);
    };
    import_stub(0x20, "sysmem", 6);
    import_stub(0x40, "custom", 4);
    import_stub(0x60, "dmacman", 28);
    import_stub(0x80, "dmacman", 32);
    return data;
}

bool dma_reset() {
    reset();
    const int id = link_module(image(), "buffer");
    CHECK(id > 0 && find_module("fixture") == id);
    const auto base = kernel::modules().at(id).base;
    Cpu c{};
    c.r[29] = 0x1000;
    set_ram32(c.r[29] + 16, 1); // direction, fifth argument of sceSetSliceDMA
    CHECK(ram32(base + 0x74) >> 26 == kHleOpcode);
    call_hle(c, ram32(base + 0x74) & 0x03ffffff);
    CHECK(c.r[2] == 1);
    CHECK(kernel::call_guest(base + 0x94, 0) == 1);
    CHECK((read32(0x1f801088) & 1) == 1);
    reset();
    const int next = link_module(image(), "buffer");
    CHECK(next > 0);
    CHECK(kernel::call_guest(kernel::modules().at(next).base + 0x94, 0) == 1);
    CHECK((read32(0x1f801088) & 1) == 0);
    return true;
}

bool lifecycle() {
    reset();
    CHECK(link_module({}, "empty") < 0);
    CHECK(kernel::modules().empty());
    constexpr char path[] = "cdrom0:\\IRX\\Demo.IRX;1";
    const auto table = kernel::alloc(64);
    set_ram32(table + 20 + 4 * 4, table + 48);
    set_ram32(table + 48, 0x03e00008); // jr ra
    set_ram32(table + 52, 0x2402002a); // addiu v0,zero,42
    kernel::register_library("custom", table);
    const int id = link_module(image(), path);
    CHECK(id > 0 && find_module("demo") == id);
    const auto base = kernel::modules().at(id).base;
    CHECK(ram32(base + 0x18) == base + 0x34);
    CHECK(ram32(base + 0x17c) == 0);
    CHECK(kernel::call_guest(base + 0x34) == kRamSize);
    CHECK(kernel::call_guest(base + 0x54) == 42);
    CHECK(stop_module(id, "", {}) == -209 && unload_module(id) == -210);

    const int fd = io::open("ROM0:ROMVER", 1);
    CHECK(fd == 3);
    CHECK(io::seek(fd, -3, 2) == 12);
    ps2::state::Writer save;
    save.set_version(11);
    ps2::iop::state(save);
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) {
            ps2::state::Reader load(save.out.data(), save.out.size());
            load.set_version(save.version());
            ps2::iop::state(load);
        }
        std::uint8_t bytes[4]{};
        CHECK(io::read(fd, bytes, 4) == 3 && std::memcmp(bytes, "10\n", 3) == 0);
        CHECK(io::read(fd, bytes, 1) == 0);
        CHECK(io::close(fd) == 0 && io::read(fd, bytes, 1) == -9);
        CHECK(find_module("DEMO") == id);
        int result = -1;
        auto done = [&](int module, int rc) { result = module == id ? rc : -2; };
        CHECK(start_module(id, std::string("foo\0bar", 7), done));
        CHECK(!kernel::threads().empty());
        const auto &cpu = kernel::threads().rbegin()->second.context;
        const auto argv = cpu.r[5];
        CHECK(cpu.r[4] == 3 && cpu.r[28] == base + 0x20);
        CHECK(ram_string(ram32(argv)) == path);
        CHECK(ram_string(ram32(argv + 4)) == "foo" && ram_string(ram32(argv + 8)) == "bar");
        CHECK(ram32(argv + 12) == 0);
        run(1024);
        CHECK(result == 2);
        CHECK(stop_module(id, "", done) == 0);
        run(1024);
        CHECK(result == 1 && stop_module(id, "", {}) == -208);
        CHECK(unload_module(id) == id);
        CHECK(find_module("demo") == -202 && !start_module(id, "", {}));
    }
    return true;
}
}

int main() {
    const bool modules = lifecycle();
    const bool dma = dma_reset();
    return modules && dma ? 0 : 1;
}
