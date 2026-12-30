// SPDX-License-Identifier: GPL-3.0-or-later
// Rollback: a ring of snapshots of the emulation side of the machine, taken at frame boundaries and cheap enough to take every
// frame, and a way to run frames again without a trace outside the machine.
//
// What a snapshot holds: main memory, IOP memory and SPU2 memory (only the pages written since the snapshot before, tracked.hpp)
// and everything else the emulation thread owns (EE, kernel, timers, DMAC, VIF's guest-visible side, VU0, IPU, the GS registers
// the guest reads, IOP, SIF). VU1 and the renderer go back too, on their own threads (gs/redo.hpp): keep_output() before the machine
// starts, show(frame) at every boundary. A frame run on guessed pads is drawn and shown like any other. The memory card image is not held: rewind() refuses to go
// back across a write to it.
//
// A netplay driver, at each frame boundary (inside ps2::at_boundary() work, the only place where any of this may be called):
//     save(frame);                          // before the frame runs with inputs that may turn out wrong
//     set_pads(...);                        // the inputs of the frame that starts
// and when inputs of an earlier frame G turn out different:
//     rewind(G); set_silent(true); set_pads(G's inputs)        -> the machine runs frame G again
//     at each boundary reached: save(frame) again, set_pads()  -> ... until the present
//     set_silent(false)                                        -> the next frame is drawn and heard
// The VU1 thread is needed (ps2::start_vu_thread): on the emulation thread VU1 would have to be part of every snapshot.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace ps2::state { class Stream; }

namespace ps2::rollback {

struct Stats {
    std::uint64_t saves = 0, rewinds = 0, hashes = 0, evicted = 0;
    std::uint64_t pages_saved = 0, pages_restored = 0;  // 4 KB pages copied
    std::uint32_t pages_max = 0;                        // most pages in one save
    std::uint32_t state_bytes = 0;                      // everything but the three memories, last save
    // Microseconds on the emulation thread; watch + copy + state = save, pages + state = rewind.
    double save_us = 0, save_watch_us = 0, save_copy_us = 0, save_state_us = 0;
    double rewind_us = 0, rewind_pages_us = 0, rewind_state_us = 0, hash_us = 0;
};

struct Pads {
    std::uint16_t buttons[2] = {0, 0};
    std::uint8_t axes[2][4] = {{0x80, 0x80, 0x80, 0x80}, {0x80, 0x80, 0x80, 0x80}};
};

// The ring: `snapshots` frames at most (2..64), `log_megabytes` of written pages at most; the oldest frames go when either is full.
// False (reason on stderr) when this run cannot be rolled back.
bool init(unsigned snapshots = 12, std::size_t log_megabytes = 64);
bool ready();
// At a new fight forget the old history and include the deterministic match driver in saves and hashes.
void new_fight(std::function<void(state::Stream &)> match = {});
// For network replay bypass the host's normal VBlank (physical pads, audio pump and pacer).
void replay_at_boundary(void (*work)());
// Once, before the machine starts: the renderer's side keeps what it needs to go back.
void keep_output();
// Tells the output threads which frame starts now: every fight frame, after save() or rewind(). What a silent frame draws is not
// shown; only the last one before the present is drawn at all, the others leave their uploads, registers and microprograms.
void show(std::uint64_t frame);
// What going back cost the output threads, on stderr.
void report_output();
// Keeps the machine as it is now under `frame`; frames must rise from save to save.
bool save(std::uint64_t frame);
// The machine becomes what it was at save(frame); later snapshots are gone. The pads are the snapshot's: set them again.
bool rewind(std::uint64_t frame);
bool has(std::uint64_t frame);
// Frames run from here on are not drawn, heard, paced or written to the memory card file.
void set_silent(bool on);
// Hash of the emulation side as of the newest snapshot (after save() or rewind()): equal on any PC for equal machines.
std::uint64_t hash();
// For a desync report: "name=hash" of every section of the newest snapshot's state and of the three memories.
std::string parts();
// For tests: the newest snapshot's state stream into <path>, one line "offset name" per section into <path>.txt, the
// hash of every 4 KB page of the three memories into <path>.pages and, with memory, the pages into <path>.ram. All of it holds
// game data: for this PC only.
bool dump_state(const std::string &path, bool memory);
// Slow, for tests, right after save(): every page of memory equals the ring's copy and the page hashes are those of memory.
bool verify();
const Stats &stats();
void reset_stats();

Pads pads();
void set_pads(const Pads &pads);

namespace detail {
extern bool g_silent;
}
inline bool silent() { return detail::g_silent; }

}
