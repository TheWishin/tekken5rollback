// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 IronGS contributors.
//
// Lab: HLE of an indexed three-pass stage material. A game draws the same geometry three
// times (base without blend, lerp ALPHA 0x44, modulate ALPHA 0x89; ATE GEQUAL 0x80 AFAIL FB_ONLY, ZTST GEQUAL). Under the
// conditions below, one invocation that reads the frame and depth words once, tests depth once, runs the three colour
// stages in registers and stores once gives the words the three sequential hw_process_pixel calls give:
//   - same pixel, same Z for the three passes, same frame and Z formats, ZTE equal, ZTST NEVER/ALWAYS/GEQUAL (GREATER
//     would fail a pass after an earlier one wrote the same Z), DATE off (it would read the alpha an earlier pass wrote).
// Everything else may differ per pass (alpha test, FBMSK, blend, PABE, FBA, COLCLAMP, dither). The equivalence is checked
// bit for bit against hw_process_pixel by hw_material3_exact.comp (fixture test hw_gpu_material3).
// Requires hw_pixel_core.glsl.

bool hw_material3_eligible(HwPixelState s0, HwPixelState s1, HwPixelState s2) {
    return s0.format == s1.format && s0.format == s2.format && s0.zformat == s1.zformat && s0.zformat == s2.zformat &&
           s0.ztest == s1.ztest && s0.ztest == s2.ztest && s0.ztst == s1.ztst && s0.ztst == s2.ztst &&
           s0.ztst != 3u && s0.date_on == 0u && s1.date_on == 0u && s2.date_on == 0u;
}

// One colour stage on a frame word kept in a register. Returns the merged (unpacked) word, sets wrote_frame / wrote_depth.
uint hw_material3_stage(HwPixelState s, uint x, uint y, ivec4 source, uint old_word, inout bool wrote_frame, inout bool wrote_depth) {
    uint format = s.format;
    HwWrite e = hw_alpha_test_write(s.ate, s.atst, s.afail, int(s.aref), source.a, format);
    e.depth = e.depth && s.ztest != 0u && s.zmsk == 0u;
    wrote_depth = wrote_depth || e.depth;
    if (!(e.rgb || e.alpha)) {
        return old_word;
    }
    ivec4 result = source;
    if (s.blend_on != 0u && !(s.pabe != 0u && (source.a & 0x80) == 0)) {
        result = hw_blend_unclamped(s, source, hw_frame_word_to_colour(old_word), source.a, hw_destination_alpha(format, old_word));
    }
    if (format == HW_FORMAT_CT16 && s.dither != 0u) {
        int dither = hw_dither_entry(s.dimx_lo, s.dimx_hi, x, y);
        result.r += dither;
        result.g += dither;
        result.b += dither;
    }
    bool clamp_enable = s.colclamp != 0u;
    result.r = hw_colour_clamp_or_wrap(result.r, clamp_enable);
    result.g = hw_colour_clamp_or_wrap(result.g, clamp_enable);
    result.b = hw_colour_clamp_or_wrap(result.b, clamp_enable);
    if (s.fba != 0u) {
        result.a |= 0x80;
    }
    wrote_frame = true;
    // pack then unpack: the next stage reads what memory would hold (CT16 keeps 5 bits a channel, CT24 no alpha).
    return hw_unpack_frame_word(format, hw_pack_frame_word(format, hw_merge_frame_word(format, old_word, hw_colour_to_frame_word(format, result), s.fbmsk, e)));
}

HwOutcome hw_material3_fused(HwPixelState s0, HwPixelState s1, HwPixelState s2, uint x, uint y, ivec4 c0, ivec4 c1, ivec4 c2,
                             uint z_in, uint frame_old_stored, uint depth_old_stored) {
    HwOutcome o;
    o.frame_written = false;
    o.frame_stored = frame_old_stored;
    o.depth_written = false;
    o.depth_stored = depth_old_stored;
    uint z = hw_clamp_z(z_in, s0.zformat);
    if (s0.ztest != 0u && !hw_depth_passes(s0.ztst, z, depth_old_stored, s0.zformat)) {
        return o;   // the first pass fails depth: with the same Z and an unchanged depth word the other two fail as well
    }
    uint word = hw_unpack_frame_word(s0.format, frame_old_stored);
    bool wrote_frame = false, wrote_depth = false;
    word = hw_material3_stage(s0, x, y, c0, word, wrote_frame, wrote_depth);
    word = hw_material3_stage(s1, x, y, c1, word, wrote_frame, wrote_depth);
    word = hw_material3_stage(s2, x, y, c2, word, wrote_frame, wrote_depth);
    if (wrote_frame) {
        o.frame_written = true;
        o.frame_stored = hw_pack_frame_word(s0.format, word);
    }
    if (wrote_depth) {
        o.depth_written = true;
        o.depth_stored = hw_write_depth_raw(depth_old_stored, z, s0.zformat);
    }
    return o;
}
