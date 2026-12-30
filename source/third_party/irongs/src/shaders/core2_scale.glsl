// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// G3: the rules of src/core2/core2_scale.hpp (RasterScale). q: the internal scale in quarters.

const uint SCALE_FRACTIONAL = 0x00040000u;

uint scale_quarters(uint word) { return (word & SCALE_FRACTIONAL) != 0u ? word & 0xFFu : word * 4u; }
uint scale_first(uint native, uint q) { return (native * q + 1u) >> 2; }  // first output pixel of a native one
uint scale_owner(uint pixel, uint q) { return (4u * pixel + 2u) / q; }     // the native pixel an output pixel is in
