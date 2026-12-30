// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic SIO2 transactions. Exercise the wire bytes, including polls split by a save.
#include "iop/iop.hpp"
#include "iop/sio2.hpp"
#include "ps2/state.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
namespace sio = ps2::iop::sio2;
using Bytes = std::initializer_list<std::uint8_t>;
constexpr std::uint32_t send3 = 0x1F808200, data_in = 0x1F808260, data_out = 0x1F808264;
constexpr std::uint32_t control = 0x1F808268, status = 0x1F80826C;

void check(const char *what, unsigned index, unsigned actual, unsigned expected) {
    if (actual == expected) return;
    std::fprintf(stderr, "%s[%u] got %#x, expected %#x\n", what, index, actual, expected);
    std::exit(1);
}

void begin(unsigned port, unsigned in, unsigned out) {
    sio::write(control, 0x0C);
    sio::write(send3, port | (in << 8) | (out << 18));
}

void receive(const char *what, Bytes expected) {
    unsigned i = 0;
    for (auto byte : expected) check(what, i++, sio::read(data_out), byte);
    check(what, i, sio::read(data_out), 0xFF);
}

void exchange(const char *what, unsigned port, Bytes request, Bytes expected) {
    begin(port, static_cast<unsigned>(request.size()), static_cast<unsigned>(expected.size()));
    for (auto byte : request) sio::write(data_in, byte);
    receive(what, expected);
}

void two_ports() {
    sio::set_connected(0, true);
    sio::set_connected(1, false);
    sio::reset();
    sio::set_buttons(0, 0x4008); // Cross + Start
    exchange("digital", 0, {1, 0x42}, {0xFF, 0x41, 0x5A, 0xF7, 0xBF});
    check("present", 0, sio::read(status), 0x1100);
    exchange("unplugged", 1, {1, 0x42}, {0xFF, 0xFF, 0xFF, 0xFF, 0xFF});
    check("missing first descriptor", 0, sio::read(status), 0x1D100);
    sio::set_connected(1, true);
    sio::set_buttons(1, 0x2020); // Circle + Right
    exchange("enter config", 1, {1, 0x43, 0, 1}, {0xFF, 0x41, 0x5A, 0xDF, 0xDF});
    exchange("select analog", 1, {1, 0x44, 0, 1, 3}, {0xFF, 0xF3, 0x5A, 0, 0, 0, 0, 0, 0});
    exchange("query model", 1, {1, 0x45}, {0xFF, 0xF3, 0x5A, 3, 2, 1, 2, 1, 0});
    exchange("map motors", 1, {1, 0x4D, 0, 1, 0, 255, 255, 255, 255},
             {0xFF, 0xF3, 0x5A, 255, 255, 255, 255, 255, 255});
    exchange("exit config", 1, {1, 0x43, 0, 0}, {0xFF, 0xF3, 0x5A});
    for (int axis = 0; axis < 4; ++axis) sio::set_axis(1, axis, static_cast<std::uint8_t>(axis * 85));
    exchange("analog", 1, {1, 0x42, 0, 0xAC, 3}, {0xFF, 0x73, 0x5A, 0xDF, 0xDF, 0, 85, 170, 255});
    check("rumble", 1, sio::rumble(1), 0xAC01);
    check("rumble", 0, sio::rumble(0), 0);
    exchange("port isolation", 0, {1, 0x42}, {0xFF, 0x41, 0x5A, 0xF7, 0xBF});
}

void pressure() {
    exchange("re-enter", 1, {1, 0x43, 0, 1}, {0xFF, 0x73, 0x5A});
    exchange("native mode", 1, {1, 0x4F, 0, 255, 255, 3}, {0xFF, 0xF3, 0x5A, 0, 0, 0, 0, 0, 0x5A});
    exchange("mask", 1, {1, 0x41}, {0xFF, 0xF3, 0x5A, 255, 255, 3, 0, 0, 0x5A});
    exchange("leave", 1, {1, 0x43, 0, 0}, {0xFF, 0xF3, 0x5A});
    for (int bit = 0; bit < 16; ++bit) sio::set_pressure(1, bit, static_cast<std::uint8_t>(16 + bit));
    sio::set_buttons(1, 0xFFFF);
    // Right, left, up, down, triangle, circle, cross, square, L1, R1, L2, R2.
    exchange("all pressures", 1, {1, 0x42}, {0xFF, 0x79, 0x5A, 0, 0, 0, 85, 170, 255,
                                             21, 23, 20, 22, 28, 29, 30, 31, 26, 27, 24, 25});
    sio::set_buttons(1, 0x0100);
    exchange("only L2", 1, {1, 0x42}, {0xFF, 0x79, 0x5A, 255, 254, 0, 85, 170, 255,
                                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 24, 0});
}

void queued_state() {
    begin(1, 2, 9);
    sio::write(send3 + 4, (2 << 8) | (5 << 18)); // next request goes to port zero
    sio::write(data_in, 1);
    sio::write(data_in, 0x42);
    check("first byte", 0, sio::read(data_out), 0xFF);
    sio::write(data_in, 1);
    ps2::state::Writer save;
    sio::state(save);
    sio::reset();
    ps2::state::Reader load(save.out.data(), save.out.size());
    sio::state(load);
    sio::write(data_in, 0x42);
    receive("both queues", {0x79, 0x5A, 255, 254, 0, 85, 170, 255, 0xFF, 0x41, 0x5A, 0xF7, 0xBF});
}

void dma_padding() {
    // SEND3 clocks only three bytes. The spare byte in the DMA word must not enter config mode.
    exchange("short config FIFO", 0, {1, 0x43, 0}, {0xFF, 0x41, 0x5A});
    exchange("after FIFO", 0, {1, 0x42}, {0xFF, 0x41, 0x5A});
    begin(0, 3, 3);
    ps2::iop::set_ram32(0x1000, 0x01004301);
    sio::arm_dma(11, 0x1000, 1, 1);
    sio::write(control, 1);
    receive("short config DMA", {0xFF, 0x41, 0x5A});
    exchange("after DMA", 0, {1, 0x42}, {0xFF, 0x41, 0x5A});
}
} // namespace

int main() {
    two_ports();
    pressure();
    queued_state();
    dma_padding();
}
