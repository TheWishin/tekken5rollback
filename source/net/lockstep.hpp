// SPDX-License-Identifier: GPL-3.0-or-later
// Delay-based netplay driver: two game processes run the same machine frame by frame and exchange both players'
// pads per frame number through net::Transport. It only hooks the host's VBlank; the transport knows nothing of it,
// so a rollback driver can replace this file and keep the transport.
//
// PS2G_NET=host:<port> or join:<ip>:<port>, PS2G_NET_PEER, _PORT, _BIND, _KEY,
// _BUILD, _SEED, _MATCH, _ROUNDS, _DELAY (auto or 0..4), _TIMEOUT (seconds), PS2G_FIGHT,
// _ROLLBACK (missing or 1: rollback when the peer wants it too, 0: input delay),
// PS2G_RESULT_FILE and optionally PS2G_CTL_DIR. See tests/net/lockstep_pair.py for lab options.
// t5run exit codes: 0 finished, 10 handshake, 11 peer quit, 12 silence, 13 desync, 14 quit,
// 15 other peer error, 3 local error. The player maps local quit to its window-close code.
#pragma once

#include "ps2/system.hpp"
#include "wire.hpp"

#include <functional>

#include <string>
#include <vector>

namespace net::lockstep {

struct Setup {
    std::string game;                       // t5ps2 or tag1 (default inferred from boot_path)
    std::function<PadInput()> read_pad;     // this PC's controller, sampled once per live frame
    std::function<bool()> closing;          // nonblocking, also checked inside network waits
    std::string boot_path;                 // the game's boot file: which game, and part of the build id
    std::vector<ps2::Press> script[2];     // [0] this process's --press-file, [1] --press-file2 (offline: player 2)
    std::string settings;                  // host-program settings both sides must share (video mode, language, ...)
    std::uint64_t end_frame = 0;           // --frames
    bool can_go_back = true;               // VU1 has its own thread, which rollback needs
};

// Call after the ELF is loaded and before ps2::boot(). Returns false when the session could not be set up (the
// result file is written, exit_code() says why); true otherwise, also when netplay is off.
bool start(const Setup &setup);
bool active();
// While this PC prepares its graphics before the first frame, every few milliseconds: the launcher reads the ping and
// that the game is at work. False: the session is over (closed, or the opponent went), finish() says the rest.
bool preparing(bool still);
bool live();     // pace and present the fight, fast-forward boot and menus
// Lab: PS2G_NET_PAD_LOG=<file>: "frame microseconds" for every read of this player's pad; `frame` is the one it is for.
void log_pad(std::uint64_t frame);
// The session itself waits for each frame's time (a rollback fight): the program's own pacing stays out of it.
bool paces();
int exit_code();  // after a failed start()
void vblank();   // in the host's VBlank hook, on the emulation thread
int finish();    // after the run: goodbye, result file; returns the process exit code (-1 = netplay was off)

}
