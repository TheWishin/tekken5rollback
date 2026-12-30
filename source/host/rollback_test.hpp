// SPDX-License-Identifier: GPL-3.0-or-later
// Rollback self-test in a running game (rollback_test.cpp): T5_ROLLBACK=first=<frame>,mode=record|replay|net,depth=<n>,...
#pragma once
namespace t5::rollback_test {
void install_from_env();
void vblank();  // the host's VBlank hook, on the EE thread
bool silent();  // the frame that starts is one run again after a rollback: no pacing, no picture
int report();   // 0 = nothing asked for or every hash equal, 1 = a difference
}
