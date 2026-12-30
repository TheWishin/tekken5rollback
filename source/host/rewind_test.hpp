// SPDX-License-Identifier: GPL-3.0-or-later
// Online groundwork: is the machine the same after it was put back? T5_REWIND=<first frame>:<length>:<times>[:<blocks>]
#pragma once
namespace t5::rewind_test {
void install_from_env();
void vblank();  // the host's VBlank hook, on the EE thread
int report();   // 0 = nothing asked for or every frame equal, 1 = a difference
}
