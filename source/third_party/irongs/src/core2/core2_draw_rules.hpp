// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 João Alano and GT4Recomp contributors.
// Copyright (c) 2026 IronGS Core contributors
// Written from docs/hw-renderer-spec/CORE2-SPEC.md and CORE2-DESIGN.md, clean room (decision 0070).
//
// G4: what a GsDevice decides about a batch before any graphics API is involved, moved out of IronVKGS (core2_gpu.cpp) so
// that every backend takes the same decision from the same code: the words the shaders read, which draws may go through
// the GPU's output merger, which state makes a shader variant, which primitives may share a pixel, which pixels a constant
// fill covers, and which accesses depend on one another. No graphics API here.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "coregs/profile.h"
#include "../config/irongs_config.hpp"
#include "../memory/hw_memory.hpp"
#include "../writeback/hw_gs_writeback_gpu.hpp"
#include "core2_scale.hpp"
#include "core2_whole_clear.hpp"
#include "gs_device.hpp"

namespace coregs::core2 {

inline std::uint32_t FloatBits(float value) {
  std::uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof bits);
  return bits;
}

// IN-471: the pixels a primitive of a batch can cover, in 12.4 native units, for deciding without the pixel interlock
// whether it must wait for earlier ones. A triangle, or (lines, points) only a box.
struct PrimitiveShape {
  std::int32_t x[3] = {}, y[3] = {};
  std::int32_t minX = 0, minY = 0, maxX = 0, maxY = 0;
  bool triangle = false;
};

// Whether an edge of `a` has all of `b` on its outer side. A vertex of `b` that is also a vertex of `a` may lie on the
// edge: identical vertices snap identically and the rasteriser's fill rule gives each sample of a shared edge or vertex
// to one triangle. Any other vertex needs a gap of 1/16 native pixel, more than the GPU's vertex snapping can close.
inline bool EdgeSeparates(const PrimitiveShape &a, const PrimitiveShape &b) {
  for (int i = 0; i < 3; ++i) {
    const int j = (i + 1) % 3, k = (i + 2) % 3;
    const std::int64_t ex = a.x[j] - a.x[i], ey = a.y[j] - a.y[i];
    const std::int64_t third = ex * (a.y[k] - a.y[i]) - ey * (a.x[k] - a.x[i]);
    if (third == 0) return true;  // no area: covers nothing
    const std::int64_t sign = third > 0 ? 1 : -1;
    const std::int64_t gap = (ex < 0 ? -ex : ex) + (ey < 0 ? -ey : ey);
    bool outside = true;
    for (int m = 0; m < 3 && outside; ++m) {
      const bool sharedVertex = (b.x[m] == a.x[0] && b.y[m] == a.y[0]) || (b.x[m] == a.x[1] && b.y[m] == a.y[1]) ||
                                (b.x[m] == a.x[2] && b.y[m] == a.y[2]);
      outside = sign * (ex * (b.y[m] - a.y[i]) - ey * (b.x[m] - a.x[i])) <= (sharedVertex ? 0 : -gap);
    }
    if (outside) return true;
  }
  return false;
}

inline bool ShapesMayShareAPixel(const PrimitiveShape &a, const PrimitiveShape &b) {
  if (a.maxX < b.minX || b.maxX < a.minX || a.maxY < b.minY || b.maxY < a.minY) return false;
  if (!a.triangle || !b.triangle) return true;
  return !EdgeSeparates(a, b) && !EdgeSeparates(b, a);
}

// IN-464: a set of the GLM's 512 pages of 8 KiB (32 blocks each), for page-granular GLM hazards (Impl::order).
struct GlmPages {
  std::array<std::uint64_t, 8> bits{};
  static GlmPages all() {
    GlmPages pages;
    pages.bits.fill(~std::uint64_t{0});
    return pages;
  }
  // Pages [first, first + count) of the 512, wrapping at the end of GS memory.
  void add_run(std::uint32_t first, std::uint32_t count) {
    if (count >= 512u) {
      bits.fill(~std::uint64_t{0});
      return;
    }
    for (std::uint32_t i = 0; i < count; ++i) {
      const std::uint32_t page = (first + i) % 512u;
      bits[page >> 6] |= std::uint64_t{1} << (page & 63u);
    }
  }
  bool meets(const GlmPages &other) const {
    for (std::size_t i = 0; i < bits.size(); ++i) {
      if ((bits[i] & other.bits[i]) != 0) return true;
    }
    return false;
  }
  void merge(const GlmPages &other) {
    for (std::size_t i = 0; i < bits.size(); ++i) bits[i] |= other.bits[i];
  }
  void clear() { bits.fill(0); }
};

// IN-496: the key's ROP slot for a batch of an interlock GPU drawn with the plain module: its primitives share no pixel,
// so they need no order among them, and a read-modify-write of one image costs half on the HD 620 without the interlock
// (the game's full-screen colour passes). A wait before and after keeps it in order with the other batches.
inline constexpr std::uint32_t kPlainWord = 0x80000000u;
// The plain variant of the profile's effect pass: a fragment that cannot contribute leaves before it
// samples or stores (an exact early-out for that pass's blend equation).
inline constexpr std::uint32_t kPlainEffectWord = 0xC0000000u;

// IN-481: the ROP word: bit 0 set, bits 1-4 the frame's RGBA lanes, bits 5-8 the depth word's lanes.
inline std::uint32_t rop_frame_mask(std::uint32_t word) { return (word >> 1) & 15u; }
inline std::uint32_t rop_depth_mask(std::uint32_t word) { return (word >> 5) & 15u; }
// IN-482: bits 9-12 of the word: 0 no blend, else 1 + an entry of kRopBlends. ((A - B) * F) + D of the GS with A, B, D
// in {Cs 0, Cd 1, zero 2} and F the shader's second output (As or FIX over 128). The forms the GPU's equation can hold.
enum class BlendFactor : std::uint8_t { Zero, One, SecondAlpha, OneMinusSecondAlpha };  // of the second output
enum class BlendOp : std::uint8_t { Add, Subtract, ReverseSubtract };
struct RopBlend {
  std::uint8_t a, b, d;
  BlendFactor source, destination;
  BlendOp op;
};
inline constexpr RopBlend kRopBlends[] = {
    {0, 1, 1, BlendFactor::SecondAlpha, BlendFactor::OneMinusSecondAlpha, BlendOp::Add},       // (Cs - Cd) F + Cd
    {1, 0, 0, BlendFactor::OneMinusSecondAlpha, BlendFactor::SecondAlpha, BlendOp::Add},       // (Cd - Cs) F + Cs
    {0, 2, 2, BlendFactor::SecondAlpha, BlendFactor::Zero, BlendOp::Add},                       // Cs F
    {0, 2, 1, BlendFactor::SecondAlpha, BlendFactor::One, BlendOp::Add},                        // Cs F + Cd
    {1, 2, 2, BlendFactor::Zero, BlendFactor::SecondAlpha, BlendOp::Add},                       // Cd F
    {1, 2, 0, BlendFactor::One, BlendFactor::SecondAlpha, BlendOp::Add},                        // Cd F + Cs
    {0, 1, 2, BlendFactor::SecondAlpha, BlendFactor::SecondAlpha, BlendOp::Subtract},            // (Cs - Cd) F
    {1, 0, 2, BlendFactor::SecondAlpha, BlendFactor::SecondAlpha, BlendOp::ReverseSubtract},    // (Cd - Cs) F
    {2, 0, 1, BlendFactor::SecondAlpha, BlendFactor::One, BlendOp::ReverseSubtract},           // Cd - Cs F
    {2, 1, 0, BlendFactor::One, BlendFactor::SecondAlpha, BlendOp::Subtract},                   // Cs - Cd F
};
inline const RopBlend *rop_blend_mode(std::uint32_t word) {
  const std::uint32_t index = (word >> 9) & 15u;
  return index == 0 ? nullptr : &kRopBlends[index - 1];
}
// The ROP word of a draw state that reads neither word back, or 0: no blend, no DATE, no depth test but ALWAYS, FBMSK in
// whole bytes, and what the alpha test decides per fragment is all or nothing. The lanes the shader would keep from the
// old word are masked, so the result is the word it would store.
inline std::uint32_t rop_word(const std::uint32_t *f, bool allowBlend) {
  namespace g = gpu::gpufield;
  const std::uint32_t format = f[g::Format];
  if (format > 2u || f[g::DateOn] != 0) return 0;  // CT32, CT24, CT16
  // IN-499: a CT16 word replaces all it stores, so its lanes are not the FBMSK's: it qualifies only with nothing to keep.
  static const bool ct16Allowed = ::irongs::config::Flag(::irongs::config::Switch::COREGS_CORE2_ROP_CT16);
  const bool whole16 = format == 2u;
  if (whole16 && (!ct16Allowed || f[g::BlendOn] != 0 || (f[g::Fbmsk] & 0x80F8F8F8u) != 0)) return 0;
  std::uint32_t blendIndex = 0;
  // IN-494: with every lane kept the blend has no effect (the game writes depth through such a textured pass).
  if (f[g::BlendOn] != 0 && (f[g::Fbmsk] & (format == 0u ? 0xFFFFFFFFu : 0x00FFFFFFu)) != (format == 0u ? 0xFFFFFFFFu : 0x00FFFFFFu)) {
    // No PABE, no wrapping past 255, a factor the shader can give (not Ad, which the GPU would read over 255).
    if (!allowBlend || f[g::Pabe] != 0 || f[g::Colclamp] == 0 || f[g::BlendC] == 1u) return 0;
    if (f[g::BlendC] == 2u && f[g::Fix] > 128u) return 0;  // a gain over 1: the GPU clamps its factor
    for (std::uint32_t i = 0; i < sizeof kRopBlends / sizeof kRopBlends[0]; ++i) {
      if (kRopBlends[i].a == f[g::BlendA] && kRopBlends[i].b == f[g::BlendB] && kRopBlends[i].d == f[g::BlendD]) blendIndex = i + 1;
    }
    if (blendIndex == 0) return 0;
  }
  if (f[g::Ztest] != 0 && f[g::Ztst] != 1u) return 0;                    // HW_DEPTH_ALWAYS
  bool writeDepth = f[g::Ztest] != 0 && f[g::Zmsk] == 0;
  std::uint32_t frameMask = 15u;
  const std::uint32_t fbmsk = f[g::Fbmsk];
  for (std::uint32_t lane = 0; !whole16 && lane < (format == 0u ? 4u : 3u); ++lane) {
    const std::uint32_t kept = (fbmsk >> (8u * lane)) & 0xFFu;
    if (kept == 0xFFu) {
      frameMask &= ~(1u << lane);
    } else if (kept != 0u) {
      return 0;
    }
  }
  if (format == 1u && f[g::KeepTopByte] != 0) frameMask &= 7u;
  if (f[g::Ate] != 0 && f[g::Atst] != 1u) {  // not ALWAYS
    const std::uint32_t afail = f[g::Afail];
    if (f[g::Atst] == 0u) {  // NEVER: every fragment takes the fail path
      if (afail == 0u) return 0;
      if (afail == 2u) {  // ZB_ONLY
        frameMask = 0;
      } else {  // FB_ONLY; RGB_ONLY keeps the alpha lane of CT32 and acts as FB_ONLY otherwise
        writeDepth = false;
        if (afail == 3u && format == 0u) frameMask &= 7u;
      }
    } else if (afail == 1u && !writeDepth) {
      // A failing fragment still writes the whole frame word: the test decides nothing here.
    } else if (afail != 0u) {
      return 0;  // the fail path writes other lanes than the pass path
    }
  }
  std::uint32_t depthMask = 0;
  if (writeDepth) depthMask = f[g::Zformat] == 0u ? 15u : f[g::Zformat] == 1u ? 7u : 3u;
  if (frameMask == 0 && depthMask == 0) return 0;
  if (blendIndex != 0 && (depthMask != 0 || frameMask == 0)) return 0;  // two outputs for one attachment: the frame alone
  return 1u | frameMask << 1 | depthMask << 5 | blendIndex << 9;
}

inline constexpr std::uint32_t kSpecFieldCount = 30;
// The specialised fields, then the push word, then the anisotropy (tex_origin_x bits 21-23) of a mipmapped draw.
// Slot kSpecFieldCount + 2: the ROP word of a draw through colour attachments (rop_word), 0 for storage writes.
using SpecKey = std::array<std::uint32_t, kSpecFieldCount + 3>;
struct SpecKeyHash {
  std::size_t operator()(const SpecKey &key) const {
    std::uint64_t h = 1469598103934665603ull;
    for (std::uint32_t v : key) h = (h ^ v) * 1099511628211ull;
    return static_cast<std::size_t>(h);
  }
};

// IN-437: the state block fields that hw_pixel_uber.frag reads as specialization constants (constant id = 1 + the
// field index), in key order.
inline constexpr std::uint32_t kSpecFields[kSpecFieldCount] = {
    gpu::gpufield::Format,  gpu::gpufield::Fba,   gpu::gpufield::Dither,    gpu::gpufield::Ate,
    gpu::gpufield::Atst,    gpu::gpufield::Afail, gpu::gpufield::DateOn,    gpu::gpufield::Datm,
    gpu::gpufield::Ztest,   gpu::gpufield::Ztst,  gpu::gpufield::Zmsk,      gpu::gpufield::Zformat,
    gpu::gpufield::BlendOn, gpu::gpufield::Pabe,  gpu::gpufield::BlendA,    gpu::gpufield::BlendB,
    gpu::gpufield::BlendC,  gpu::gpufield::BlendD, gpu::gpufield::Colclamp, gpu::gpufield::TexOn,
    gpu::gpufield::Tfx,     gpu::gpufield::Tcc,   gpu::gpufield::TexelKind, gpu::gpufield::Aem,
    gpu::gpufield::FogOn,   gpu::gpufield::TexFst, gpu::gpufield::TexLinear, gpu::gpufield::WrapS,
    gpu::gpufield::WrapT,   gpu::gpufield::KeepTopByte};

// IN-437: the key of a draw state. Fields the draw cannot reach are zeroed so equal draws share one variant: the
// texture fields without TexOn, the blend selectors without BlendOn, the alpha test fields without Ate, DATM
// without DATE, the depth fields without Ztest, dither unless CT16, the kept top byte unless CT24; of the push word
// bit 29 (read by the vertex stage only), the texture bits without TexOn, the position depth without Ztest and the
// fine dither without dither. The shader never reads a zeroed value in that state.
inline SpecKey spec_key(const std::uint32_t *fields, std::uint32_t pushWord) {
  namespace g = gpu::gpufield;
  std::uint32_t f[g::Count] = {};
  for (std::uint32_t index : kSpecFields) f[index] = fields[index];
  std::uint32_t push = pushWord & ~0x20000000u;
  if (f[g::TexOn] == 0) {
    f[g::Tfx] = f[g::Tcc] = f[g::TexelKind] = f[g::Aem] = f[g::TexFst] = f[g::TexLinear] = f[g::WrapS] = f[g::WrapT] = 0;
    push = (push & ~(0x004FFFFFu | 0x01000000u | 0x00800000u | 0x04000000u | 0x80000000u)) | 1u;  // not SCANMSK
  }
  if (f[g::BlendOn] == 0) f[g::Pabe] = f[g::BlendA] = f[g::BlendB] = f[g::BlendC] = f[g::BlendD] = 0;
  if (f[g::Ate] == 0) f[g::Atst] = f[g::Afail] = 0;
  if (f[g::DateOn] == 0) f[g::Datm] = 0;
  if (f[g::Ztest] == 0) {
    f[g::Ztst] = f[g::Zmsk] = f[g::Zformat] = 0;
    push &= ~0x10000000u;
  }
  if (f[g::Format] != 2u) f[g::Dither] = 0;  // HW_FORMAT_CT16
  if (f[g::Dither] == 0) push &= ~0x40000000u;
  if (f[g::Format] != 1u) f[g::KeepTopByte] = 0;  // HW_FORMAT_CT24
  SpecKey key{};
  for (std::uint32_t i = 0; i < kSpecFieldCount; ++i) key[i] = f[kSpecFields[i]];
  key[kSpecFieldCount] = push;
  key[kSpecFieldCount + 1] = (push & 0x00800000u) != 0 ? (fields[g::TexOriginX] >> 21) & 7u : 0u;
  return key;
}

// TASK-170c: the field names of a SpecKey in key order (the kSpecFields, then push, anisotropy and ROP words).
inline constexpr const char *kSpecKeyNames[] = {
    "Format",  "Fba",      "Dither", "Ate",     "Atst",      "Afail",  "DateOn", "Datm",    "Ztest",   "Ztst",
    "Zmsk",    "Zformat",  "BlendOn", "Pabe",   "BlendA",    "BlendB", "BlendC", "BlendD",  "Colclamp", "TexOn",
    "Tfx",     "Tcc",      "TexelKind", "Aem",  "FogOn",     "TexFst", "TexLinear", "WrapS", "WrapT",   "KeepTopByte",
    "push",    "aniso",    "rop"};
static_assert(std::size(kSpecKeyNames) == kSpecFieldCount + 3, "a name per SpecKey word");

// The key as "Name=value ..." (values in hex), for the game log.
inline std::string describe_key(const SpecKey &key) {
  std::string text;
  char piece[48];
  for (std::uint32_t i = 0; i < kSpecFieldCount + 3; ++i) {
    std::snprintf(piece, sizeof piece, "%s%s=%x", i == 0 ? "" : " ", kSpecKeyNames[i], key[i]);
    text += piece;
  }
  return text;
}

inline constexpr std::uint32_t kWholeImage = 0xFFFFFFFFu;
struct Use {
  std::uint32_t serial = 0;  // 0: no image
  std::uint32_t region = kWholeImage;
  template <typename Image> Use(const Image *image) : serial(image ? image->serial : 0u) {}
  template <typename Image> Use(const Image *image, std::uint32_t row) : serial(image ? image->serial : 0u), region(row) {}
};
// IN-447 (TASK-027 CPU survey, front R2): the images a set touches live in a flat table with generation stamps (an
// open-addressing index by serial into an entry array), so clear() frees nothing and adding an image after a barrier
// allocates nothing once the arrays are warm. The answers are those of the former unordered_map of row vectors.
struct AccessSet {
  struct Entry {
    std::uint32_t serial = 0;
    bool whole = false;
    std::vector<std::uint32_t> rows;  // kept allocated across clears
  };
  struct Slot {
    std::uint32_t serial = 0;
    std::uint32_t generation = 0;  // the slot is in use when this equals the set's generation
    std::uint32_t entry = 0;
  };
  std::vector<Slot> slots = std::vector<Slot>(2048);  // a power of two; doubled when half full
  std::vector<Entry> entries;  // entries[0, live) are this generation's
  std::size_t live = 0;
  std::uint32_t generation = 1;

  std::size_t size() const { return live; }
  std::size_t home(std::uint32_t serial) const { return (serial * 2654435761u) & (slots.size() - 1); }
  const Entry *find(std::uint32_t serial) const {
    for (std::size_t i = home(serial);; i = (i + 1) & (slots.size() - 1)) {
      const Slot &slot = slots[i];
      if (slot.generation != generation) return nullptr;
      if (slot.serial == serial) return &entries[slot.entry];
    }
  }
  Entry &insert(std::uint32_t serial) {
    if (2 * (live + 1) > slots.size()) grow();
    for (std::size_t i = home(serial);; i = (i + 1) & (slots.size() - 1)) {
      Slot &slot = slots[i];
      if (slot.generation == generation) {
        if (slot.serial == serial) return entries[slot.entry];
        continue;
      }
      if (live == entries.size()) entries.emplace_back();
      Entry &entry = entries[live];
      entry.serial = serial;
      entry.whole = false;
      entry.rows.clear();
      slot = Slot{serial, generation, static_cast<std::uint32_t>(live)};
      ++live;
      return entry;
    }
  }
  // Doubles the index and re-inserts this generation's entries (a probe always finds a free slot).
  void grow() {
    std::vector<Slot> bigger(slots.size() * 2);
    slots.swap(bigger);
    for (std::size_t e = 0; e < live; ++e) {
      std::size_t i = home(entries[e].serial);
      while (slots[i].generation == generation) i = (i + 1) & (slots.size() - 1);
      slots[i] = Slot{entries[e].serial, generation, static_cast<std::uint32_t>(e)};
    }
  }
  void add(std::uint32_t serial, std::uint32_t region) {
    if (serial == 0) return;
    Entry &entry = insert(serial);
    if (region == kWholeImage) {
      entry.whole = true;
    } else if (!entry.whole && std::find(entry.rows.begin(), entry.rows.end(), region) == entry.rows.end()) {
      entry.rows.push_back(region);
    }
  }
  bool conflicts(std::uint32_t serial, std::uint32_t region) const {
    if (serial == 0) return false;
    const Entry *entry = find(serial);
    if (!entry) return false;
    return entry->whole || region == kWholeImage ||
           std::find(entry->rows.begin(), entry->rows.end(), region) != entry->rows.end();
  }
  void merge(const AccessSet &other) {
    for (std::size_t i = 0; i < other.live; ++i) {
      const Entry &entry = other.entries[i];
      if (entry.whole) add(entry.serial, kWholeImage);
      for (std::uint32_t row : entry.rows) add(entry.serial, row);
    }
  }
  void clear() {
    live = 0;
    if (++generation == 0) {  // after 2^32 clears: reset the stamps once
      for (Slot &slot : slots) slot.generation = 0;
      generation = 1;
    }
  }
};

// `glmPages` false: every access is all pages (COREGS_CORE2_GLM_PAGES=0).
// The pages of rectangle [x0, x1] x [y0, y1] of buffer (bp, bw, psm), conservatively: every page of the page rows
// it crosses (more rows when it runs past the buffer width) and one more page when bp is not page aligned, as the
// renderer's SpanOfRect counts them. An unknown format or a rectangle outside 2048 x 2048 is every page.
inline GlmPages glm_pages_of_rect(bool glmPages, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::int32_t x0, std::int32_t y0,
                           std::int32_t x1, std::int32_t y1) {
  const std::optional<memory::Psm> format = memory::decodePsm(psm);
  if (!glmPages || !format || x0 < 0 || y0 < 0 || x1 >= 2048 || y1 >= 2048) return GlmPages::all();
  GlmPages pages;
  if (x1 < x0 || y1 < y0) return pages;
  const memory::PsmInfo &info = memory::psmInfo(*format);
  const std::uint32_t bufferWidth = std::max<std::uint32_t>(bw, 1u) * 64u;
  const std::uint32_t pagesPerRow = std::max<std::uint32_t>(1u, (bufferWidth + info.pageWidth - 1u) / info.pageWidth);
  const std::uint32_t firstRow = static_cast<std::uint32_t>(y0) / info.pageHeight;
  std::uint32_t rows = static_cast<std::uint32_t>(y1) / info.pageHeight - firstRow + 1u;
  if (static_cast<std::uint32_t>(x1) >= bufferWidth) rows += 1u + static_cast<std::uint32_t>(x1) / bufferWidth;
  const std::uint64_t count = static_cast<std::uint64_t>(rows) * pagesPerRow + (bp % 32u != 0 ? 1u : 0u);
  pages.add_run((bp / 32u + firstRow * pagesPerRow) % 512u,
                static_cast<std::uint32_t>(std::min<std::uint64_t>(count, 512u)));
  return pages;
}

// Blocks [first, first + count), wrapping.
inline GlmPages glm_pages_of_blocks(bool glmPages, std::uint32_t first, std::uint32_t count) {
  if (!glmPages) return GlmPages::all();
  GlmPages pages;
  if (count == 0) return pages;
  const std::uint32_t firstPage = (first % 16384u) / 32u;
  const std::uint32_t lastPage = ((first % 16384u) + count - 1u) / 32u;
  pages.add_run(firstPage, static_cast<std::uint32_t>(std::min<std::uint64_t>(lastPage - firstPage + 1u, 512u)));
  return pages;
}

// Whether the profile names this batch as its full-screen effect pass (the generic profile names none).
inline bool is_effect_pass(const coregs::GameProfile &profile, const DrawBatch &batch, std::uint32_t frameWidth, std::uint32_t frameHeight) {
  if (!profile.is_effect_pass || batch.texture == kNoImage) return false;
  namespace g = gpu::gpufield;
  const auto &f = batch.state.fields;
  std::uint64_t area = 0;
  for (const gpu::GpuDraw &draw : *batch.draws) {
    const std::int64_t w = std::max(draw.x1 - draw.x0 + 1, 0);
    const std::int64_t h = std::max(draw.y1 - draw.y0 + 1, 0);
    area += static_cast<std::uint64_t>(w) * static_cast<std::uint64_t>(h);
  }
  coregs::GameProfile::EffectPassView view;
  view.frame_width = frameWidth;
  view.frame_height = frameHeight;
  view.covered_area = area;
  view.textured = true;
  view.blends = f[g::BlendOn] != 0;
  view.blend_a = f[g::BlendA];
  view.blend_b = f[g::BlendB];
  view.blend_c = f[g::BlendC];
  view.blend_d = f[g::BlendD];
  view.depth_never = f[g::Ztest] == 0;
  view.depth_always = f[g::Ztest] != 0 && f[g::Ztst] == 1u;
  view.format = f[g::Format];
  view.fbmsk = f[g::Fbmsk];
  return profile.is_effect_pass(view);
}

// The state block as hw_pixel_uber.frag reads it.
inline bool is_paletted(const DrawBatch &batch) { return batch.paletteRow >= 0 && batch.palettes != kNoImage; }
inline gpu::GpuPixelState shader_state(const DrawBatch &batch) {
  const bool paletted = is_paletted(batch);
  gpu::GpuPixelState state = batch.state;
  state.fields[gpu::gpufield::TexOriginX] = batch.mipInfo;  // IN-428: the mip parameters (0 without mips)
  state.fields[gpu::gpufield::TexOriginY] = paletted ? static_cast<std::uint32_t>(batch.paletteRow) : 0u;
  if (paletted) state.fields[gpu::gpufield::TexelKind] = 3u;  // HW_TEXEL_INDEXED
  if (batch.replacedWidth != 0) {  // IN-470: these fields mean nothing else for RGBA8 words (hw_pixel_uber.frag)
    state.fields[gpu::gpufield::TexelKind] = 0u;
    state.fields[gpu::gpufield::TexOriginX] = batch.replacedWidth | (batch.replacedHeight << 16);
    state.fields[gpu::gpufield::TexOriginY] = batch.logicalWidth | (batch.logicalHeight << 16);
    state.fields[gpu::gpufield::Ta0] = batch.logicalX | (batch.logicalY << 16);
  }
  state.fields[gpu::gpufield::KeepTopByte] = 1u;
  return state;
}

// The push word `tex_scale` of both stages. `textureScale`: the scale of the target sampled (binding 4).
inline std::uint32_t tex_scale_word(const DrawBatch &batch, RasterScale frameScale, RasterScale textureScale) {
  return (batch.texture != kNoImage ? (textureScale.ShaderWord() | 0x01000000u) : 1u) |
         (frameScale.Above1x() ? (0x40000000u | 0x10000000u) : 0u) |
         (batch.mipInfo != 0 ? 0x00800000u : 0u) |  // IN-428: tex_origin_x holds the mip parameters
         (batch.replacedWidth != 0 ? 0x00400000u : 0u) |  // IN-470: a replacement image
         (batch.forceLinear ? 0x80000000u : 0u) |         // IN-433: forced bilinear
         ((batch.scanmsk & 3u) << 20) |                   // IN-530: SCANMSK
         (batch.spriteExactUv ? 0x00010000u : 0u) |  // G3
         (batch.spriteNativeTexels && batch.replacedWidth == 0 && !batch.forceLinear ? 0x00020000u : 0u) |  // G3
         (batch.spriteUvClamp && batch.replacedWidth == 0 ? 0x00080000u : 0u);  // per-sprite UV clamp
}

struct FillRect { std::int32_t x0, y0, x1, y1; };  // IN-442 constant fills: output pixels [x0, x1) x [y0, y1)

// IN-442: the covered pixels of a constant fill, clipped as the draw's scissor clips them. False when its primitives are not
// all one constant fragment over rectangles that are disjoint or repeated: the rasteriser then draws it. hw_vertex.vert puts
// an edge at scale * X + shift / 2 - 1/320, and a pixel is covered when its centre lies on or right of the left edge and
// left of the right one; the 1/320 keeps every edge further from a centre than the float rounding of the edge.
inline bool constant_fill_rects(const DrawBatch &batch, RasterScale sc, float shift, std::int32_t limitX, std::int32_t limitY,
                                std::vector<FillRect> &rects) {
  const std::vector<gpu::GpuVertex> &verts = *batch.vertices;
  const gpu::GpuVertex &v0 = verts[batch.draws->front().first];
  rects.clear();
  bool eligible = true;
  for (const gpu::GpuDraw &draw : *batch.draws) {
    if (draw.topology != gpu::GpuTopology::Triangles || draw.count == 0 || draw.first + draw.count > verts.size()) {
      eligible = false;
      break;
    }
    std::int32_t nx0 = INT32_MAX, ny0 = INT32_MAX, nx1 = INT32_MIN, ny1 = INT32_MIN;
    for (std::uint32_t i = draw.first; i < draw.first + draw.count && eligible; ++i) {
      const gpu::GpuVertex &v = verts[i];
      const std::int32_t xi = static_cast<std::int16_t>(v.x) + batch.vertexBiasX,
                         yi = static_cast<std::int16_t>(v.y) + batch.vertexBiasY;
      eligible = std::memcmp(v.rgba, v0.rgba, 4) == 0 && v.z == v0.z;
      nx0 = std::min(nx0, xi);  // 12.4 units (the vertices already carry XYOFFSET)
      ny0 = std::min(ny0, yi);
      nx1 = std::max(nx1, xi);
      ny1 = std::max(ny1, yi);
    }
    for (std::uint32_t i = draw.first; i < draw.first + draw.count && eligible; ++i) {  // corners only
      const std::int32_t x = static_cast<std::int16_t>(verts[i].x) + batch.vertexBiasX,
                         y = static_cast<std::int16_t>(verts[i].y) + batch.vertexBiasY;
      eligible = (x == nx0 || x == nx1) && (y == ny0 || y == ny1);
    }
    if (!eligible) break;
    // Covered output pixels [px0, px1) x [py0, py1): centres k + 0.5 in [edge0, edge1).
    auto edge = [&](std::int32_t coordinate) {
      return static_cast<double>(sc.Value()) * (coordinate / 16.0) + 0.5 * static_cast<double>(shift) - 1.0 / 320.0;
    };
    const std::int32_t px0 = static_cast<std::int32_t>(std::ceil(edge(nx0) - 0.5));
    const std::int32_t px1 = static_cast<std::int32_t>(std::ceil(edge(nx1) - 0.5));
    const std::int32_t py0 = static_cast<std::int32_t>(std::ceil(edge(ny0) - 0.5));
    const std::int32_t py1 = static_cast<std::int32_t>(std::ceil(edge(ny1) - 0.5));
    if (px1 <= px0 || py1 <= py0) continue;  // covers no pixel
    // The draw's scissor (the recording below): the scaled pass's own native rectangle when it has one.
    const bool own = draw.scaledX1 >= draw.scaledX0 && draw.scaledY1 >= draw.scaledY0;
    const std::int32_t cx0 = own ? draw.scaledX0 : draw.x0, cy0 = own ? draw.scaledY0 : draw.y0;
    const std::int32_t cx1 = own ? draw.scaledX1 : draw.x1, cy1 = own ? draw.scaledY1 : draw.y1;
    FillRect r{std::max({px0, std::clamp(sc.First(cx0), 0, limitX), 0}), std::max({py0, std::clamp(sc.First(cy0), 0, limitY), 0}),
           std::min(px1, std::clamp(sc.First(cx1 + 1), 0, limitX)), std::min(py1, std::clamp(sc.First(cy1 + 1), 0, limitY))};
    if (r.x1 <= r.x0 || r.y1 <= r.y0) continue;
    bool repeated = false;
    for (const FillRect &o : rects) {
      if (o.x0 == r.x0 && o.y0 == r.y0 && o.x1 == r.x1 && o.y1 == r.y1) {
        repeated = true;
      } else if (r.x0 < o.x1 && o.x0 < r.x1 && r.y0 < o.y1 && o.y0 < r.y1) {
        eligible = false;  // partly overlapping rectangles: drawn in order by the rasteriser
      }
    }
    if (!eligible) break;
    if (!repeated) rects.push_back(r);
  }
  return eligible;
}

// The native rectangle a primitive may touch: the scaled pass's own when it has one.
inline void draw_bounds(const gpu::GpuDraw &draw, std::int32_t &x0, std::int32_t &y0, std::int32_t &x1, std::int32_t &y1) {
  const bool own = draw.scaledX1 >= draw.scaledX0 && draw.scaledY1 >= draw.scaledY0;
  x0 = own ? draw.scaledX0 : draw.x0;
  y0 = own ? draw.scaledY0 : draw.y0;
  x1 = own ? draw.scaledX1 : draw.x1;
  y1 = own ? draw.scaledY1 : draw.y1;
}

// The output pixels of native rectangle [x0, x1] x [y0, y1] inside the target; false when none. Rect: VkRect2D's shape.
template <typename Rect>
bool scissor_rect(RasterScale sc, std::int32_t limitX, std::int32_t limitY, std::int32_t x0, std::int32_t y0, std::int32_t x1,
                  std::int32_t y1, Rect &out) {
  const std::int32_t left = std::clamp(sc.First(x0), 0, limitX);
  const std::int32_t top = std::clamp(sc.First(y0), 0, limitY);
  const std::int32_t right = std::clamp(sc.First(x1 + 1), 0, limitX);
  const std::int32_t bottom = std::clamp(sc.First(y1 + 1), 0, limitY);
  if (right <= left || bottom <= top) return false;
  out = {{left, top}, {static_cast<std::uint32_t>(right - left), static_cast<std::uint32_t>(bottom - top)}};
  return true;
}
template <typename Rect>
void unite_scissors(Rect &previous, const Rect &next) {
  const std::int32_t right = std::max(previous.offset.x + static_cast<std::int32_t>(previous.extent.width),
                                      next.offset.x + static_cast<std::int32_t>(next.extent.width));
  const std::int32_t bottom = std::max(previous.offset.y + static_cast<std::int32_t>(previous.extent.height),
                                       next.offset.y + static_cast<std::int32_t>(next.extent.height));
  previous.offset.x = std::min(previous.offset.x, next.offset.x);
  previous.offset.y = std::min(previous.offset.y, next.offset.y);
  previous.extent = {static_cast<std::uint32_t>(right - previous.offset.x), static_cast<std::uint32_t>(bottom - previous.offset.y)};
}

// The triangle (or the one vertex) at `first`, in 12.4 native units with the batch's bias undone.
inline PrimitiveShape shape_of(const DrawBatch &batch, std::uint32_t first, bool triangle) {
  const std::vector<gpu::GpuVertex> &vertexList = *batch.vertices;
  PrimitiveShape shape;
  shape.triangle = triangle;
  shape.minX = shape.minY = INT32_MAX;
  shape.maxX = shape.maxY = INT32_MIN;
  for (std::uint32_t v = 0; v < (triangle ? 3u : 1u); ++v) {
    shape.x[v] = static_cast<std::int16_t>(vertexList[first + v].x) + batch.vertexBiasX;
    shape.y[v] = static_cast<std::int16_t>(vertexList[first + v].y) + batch.vertexBiasY;
    shape.minX = std::min(shape.minX, shape.x[v]);
    shape.minY = std::min(shape.minY, shape.y[v]);
    shape.maxX = std::max(shape.maxX, shape.x[v]);
    shape.maxY = std::max(shape.maxY, shape.y[v]);
  }
  return shape;
}

// IN-496: whether no two triangles of the batch may share a pixel (batches of up to 128 triangles). `shapes`: scratch.
inline bool batch_is_disjoint(const DrawBatch &batch, std::vector<PrimitiveShape> &shapes) {
  shapes.clear();
  for (const gpu::GpuDraw &draw : *batch.draws) {
    if (draw.count == 0 || draw.first + draw.count > batch.vertices->size()) continue;
    for (std::uint32_t v = draw.first; v + 3u <= draw.first + draw.count; v += 3u) {
      shapes.push_back(shape_of(batch, v, true));
    }
  }
  bool disjoint = shapes.size() <= 128u;
  for (std::size_t a = 0; a < shapes.size() && disjoint; ++a) {
    for (std::size_t b = a + 1; b < shapes.size() && disjoint; ++b) disjoint = !ShapesMayShareAPixel(shapes[a], shapes[b]);
  }
  shapes.clear();
  return disjoint;
}

// The shapes of one draw: up to two triangles, or a box with a native pixel of slack (lines, points).
inline std::size_t shapes_of_draw(const DrawBatch &batch, const gpu::GpuDraw &draw, std::array<PrimitiveShape, 2> &shapes) {
  std::size_t shapeCount = 0;
  if (draw.topology == gpu::GpuTopology::Triangles) {
    for (std::uint32_t v = 0; v + 3u <= draw.count && shapeCount < shapes.size(); v += 3u) {
      shapes[shapeCount++] = shape_of(batch, draw.first + v, true);
    }
  } else {  // a box with a native pixel of slack
    PrimitiveShape box = shape_of(batch, draw.first, false);
    const PrimitiveShape end = shape_of(batch, draw.first + draw.count - 1u, false);
    box.minX = std::min(box.minX, end.minX) - 16;
    box.minY = std::min(box.minY, end.minY) - 16;
    box.maxX = std::max(box.maxX, end.maxX) + 16;
    box.maxY = std::max(box.maxY, end.maxY) + 16;
    shapes[shapeCount++] = box;
  }
  return shapeCount;
}

// IN-466, IN-471: whether a draw must wait for the ones since the last wait (it may share a pixel with one of them, or the
// group is full), after which it is part of the group.
inline constexpr std::size_t kDisjointGroupMax = 256;
inline bool waits_for_group(std::vector<PrimitiveShape> &group, const std::array<PrimitiveShape, 2> &shapes, std::size_t shapeCount) {
  bool wait = true;
  if (!group.empty() && group.size() + shapeCount <= kDisjointGroupMax) {
    bool overlaps = false;
    for (const PrimitiveShape &earlier : group) {
      for (std::size_t n = 0; n < shapeCount && !overlaps; ++n) overlaps = ShapesMayShareAPixel(earlier, shapes[n]);
      if (overlaps) break;
    }
    wait = overlaps;
  }
  if (wait) group.clear();
  group.insert(group.end(), shapes.begin(), shapes.begin() + static_cast<std::ptrdiff_t>(shapeCount));
  return wait;
}

// The words both stages take as push constants (hw_vertex.vert VertexPush). The batch's vertices already carry XYOFFSET; the
// shader subtracts words 4 and 5, so they undo the IN-542 bias. `texScale`: tex_scale_word.
inline void draw_push(const DrawBatch &batch, std::uint32_t width, std::uint32_t height, RasterScale sc, float shift,
                      std::uint32_t texScale, std::uint32_t push[8]) {
  push[0] = FloatBits(static_cast<float>(width));
  push[1] = FloatBits(static_cast<float>(height));
  push[2] = FloatBits(sc.Value());
  push[3] = FloatBits(shift);
  push[4] = static_cast<std::uint32_t>(-batch.vertexBiasX);
  push[5] = static_cast<std::uint32_t>(-batch.vertexBiasY);
  push[6] = batch.zMax;
  push[7] = texScale;
}

// The RGBA8 word of a vertex colour.
inline std::uint32_t colour_word(const gpu::GpuVertex &v) {
  return static_cast<std::uint32_t>(v.rgba[0]) | static_cast<std::uint32_t>(v.rgba[1]) << 8 |
         static_cast<std::uint32_t>(v.rgba[2]) << 16 | static_cast<std::uint32_t>(v.rgba[3]) << 24;
}

inline WholeClearFields whole_clear_fields(const gpu::GpuPixelState &state) {
  namespace g = gpu::gpufield;
  const auto &f = state.fields;
  WholeClearFields wf;
  wf.ate = f[g::Ate], wf.atst = f[g::Atst], wf.afail = f[g::Afail], wf.fbmsk = f[g::Fbmsk], wf.format = f[g::Format];
  wf.dither = f[g::Dither], wf.fba = f[g::Fba], wf.ztest = f[g::Ztest], wf.ztst = f[g::Ztst], wf.zmsk = f[g::Zmsk];
  wf.zformat = f[g::Zformat];
  return wf;
}

// IN-492: what a batch does with its depth image. `peeks`: the shader may reject a fragment from a depth read before the
// ordered section, which stands only while depth only rises; `lowers`: it may write a depth that is not higher.
struct DepthUse { bool writes = false, peeks = false, lowers = false; };
inline DepthUse depth_use(const gpu::GpuPixelState &state) {
  namespace g = gpu::gpufield;
  const auto &f = state.fields;
  const bool rising = f[g::Ztst] == 2u || f[g::Ztst] == 3u;  // HW_DEPTH_GEQUAL, HW_DEPTH_GREATER
  DepthUse use;
  use.writes = f[g::Ztest] != 0 && f[g::Zmsk] == 0;
  use.peeks = f[g::Ztest] != 0 && rising;
  use.lowers = use.writes && !rising;
  return use;
}

// IN-481: the ROP word of a batch, 0 when it cannot go through the output merger. Only triangles do.
// IN-495: sampling the frame is safe through its attachment only when no lane of it is written. A depth write needs an
// attachment of its own (`depthAttachable`: not the frame, not the texture, the frame's size).
inline std::uint32_t rop_word_of_batch(const DrawBatch &batch, const gpu::GpuPixelState &state, bool blend, bool samplesFrame,
                                       bool depthAttachable) {
  for (const gpu::GpuDraw &draw : *batch.draws) {
    if (draw.topology != gpu::GpuTopology::Triangles) return 0;
  }
  const std::uint32_t word = rop_word(state.fields, blend);
  if (samplesFrame && rop_frame_mask(word) != 0) return 0;
  if (word != 0 && rop_depth_mask(word) != 0 && !depthAttachable) return 0;
  return word;
}

// IN-496: native rectangle [x0, x1] x [y0, y1] is at least `percent` of a target of width x height output pixels.
inline bool covers_much_of_target(std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, RasterScale sc,
                                  std::uint32_t width, std::uint32_t height, std::uint32_t percent = 40) {
  return static_cast<std::int64_t>(x1 - x0 + 1) * (y1 - y0 + 1) * sc.Q() * sc.Q() * 100 >= static_cast<std::int64_t>(width) * height * 16 * percent;
}

}  // namespace coregs::core2
