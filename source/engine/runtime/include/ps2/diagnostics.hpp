#pragma once

// Observation points for a host that audits a port: what the guest executes, uploads and overwrites. Nothing here
// feeds back into the emulation, except that enter() may refuse to run code (the machine then halts). Called on the
// emulation thread. Without an observer the cost is one test per dispatch, system call and VU start.

#include "cpu.hpp"

#include <cstdint>

namespace ps2 {

struct Diagnostics {
    virtual ~Diagnostics() = default;
    // Translated code is about to be entered at pc through the dispatcher. false: halt.
    virtual bool enter(std::uint32_t pc) = 0;
    // A guest store (before it happens) or a bulk copy (after it) inside the watched range (set_diagnostics).
    virtual void write(std::uint32_t address, std::uint32_t bytes, std::uint32_t value, const char *via) = 0;
    virtual void syscall(std::uint32_t number, const char *name, std::uint32_t pc) = 0;
    // MPG: count doublewords to VU code memory, in the order the VIF executes them.
    virtual void vu_upload(int unit, std::uint32_t address, const std::uint32_t *data, std::uint32_t count) = 0;
    virtual void vu_start(int unit, std::uint32_t address) = 0;
    virtual void vu_end(int unit) = 0;
    // With the VU thread on, unit 1's uploads and starts are reported from that thread. The emulation thread calls this
    // at the point of its own sequence each of them belongs to.
    virtual void vu_deferred() {}
};

extern Diagnostics *g_diagnostics;
// Writes inside [watch_base, watch_end) of main memory are reported.
void set_diagnostics(Diagnostics *d, std::uint32_t watch_base, std::uint32_t watch_end);
const Vu0Regs &vu1_registers();

}
