// Modified by the Rollback project on 2026-12-30. Based on Tekken 5 Native Recomp v0.2.0 patches 0004,0005,0015,0044,0046 to ps2-web-recomp (Apache-2.0).
#include "spu2.hpp"

#include "hw.hpp"
#include "iop.hpp"
#include "kernel.hpp"
#include "../tracked.hpp"

#include "ps2/rollback.hpp"
#include "ps2/state.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <deque>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ps2::iop::spu2 {

namespace {

constexpr std::uint32_t kRamWords = 1u << 20;
constexpr std::uint32_t kRamMask = kRamWords - 1;
constexpr std::uint64_t kCyclesPerSample = 768;
constexpr unsigned kBatch = 32;
constexpr unsigned kInputFrames = 512;
constexpr std::uint32_t kInputBase[2] = {0x2000u, 0x2400u};
constexpr unsigned kSpuLine = 9;
constexpr std::uint32_t kRingWords = 0x200;
static_assert(kRingWords % kBatch == 0, "a batch must not straddle the ring end");

enum Phase { kOff, kAttack, kDecay, kSustain, kRelease };

// Reverb runs at half rate (24 kHz) like the PSX SPU it inherits: this 39-tap half-band FIR (taps sum to 0x8000) decimates
// the wet input and interpolates the zero-stuffed reverb output back to 48 kHz (psx-spx, "SPU Reverb Formula"). Work
// area offsets are words from ESA, one word per 24 kHz step, wrapping at EEA.
constexpr unsigned kTaps = 39;
constexpr std::int32_t kHalfBand[kTaps] = {-0x0001, 0, 0x0002, 0, -0x000A, 0, 0x0023, 0, -0x0067, 0, 0x010A, 0, -0x0268, 0, 0x0534, 0, -0x0B90, 0, 0x2806, 0x4000,
                                           0x2806,  0, -0x0B90, 0, 0x0534, 0, -0x0268, 0, 0x010A, 0, -0x0067, 0, 0x0023, 0, -0x000A, 0, 0x0002, 0, -0x0001};
enum ReverbVolume { kIir, kComb1, kComb2, kComb3, kComb4, kWall, kApf1, kApf2, kInL, kInR };

struct Reverb {
    std::uint32_t pos = 0, head = 0, odd = 0;
    std::int16_t in[2][kTaps] = {}, out[2][kTaps] = {};
};

struct Envelope {
    int counter = 0;
    std::int32_t level = 0;

    void step(int rate, bool decrease, bool exponential) {
        const int shift = rate >> 2;
        int cycles = 1 << std::max(0, shift - 11);
        if (exponential && !decrease && level > 0x6000) cycles *= 4;
        if (++counter < cycles) return;
        counter = 0;
        int delta = (decrease ? -8 + (rate & 3) : 7 - (rate & 3)) << std::max(0, 11 - shift);
        if (exponential && decrease) delta = delta * level / 0x8000;
        level = std::clamp(level + delta, 0, 0x7FFF);
    }
};

struct Voice {
    std::uint16_t voll = 0, volr = 0, pitch = 0, adsr1 = 0, adsr2 = 0;
    Envelope vol[2];
    std::uint32_t ssa = 0, lsax = 0, next = 0, block[2] = {};
    bool lsax_written = false, key_on = false, end = false;
    Phase phase = kOff;
    Envelope env;
    std::int16_t buffer[56] = {};
    std::int32_t s1 = 0, s2 = 0;
    std::uint32_t position = 0;
};

struct Transfer {
    std::uint32_t madr = 0, bytes = 0;
    int channel = -1;
};

struct Core {
    Voice voices[24];
    std::uint16_t attr = 0, admas = 0;
    std::uint32_t irqa = 0x800u, tsa = 0;
    std::uint16_t mvol[2] = {0x3FFF, 0x3FFF}, bvol[2] = {0x7FFF, 0x7FFF}, avol[2] = {0x7FFF, 0x7FFF}, evol[2] = {};
    bool irq = false;
    std::int16_t input[kInputFrames][2] = {};
    unsigned input_read = 0, input_count = 0;
    std::deque<Transfer> transfers;
    std::uint16_t regs[0x200] = {};
    std::uint16_t rvol[10] = {};
    Reverb rev;
};

std::uint16_t *const g_ram = tracked::spu2_ram();  // in pages watched for writes (tracked.hpp)
Core g_cores[2];
std::uint32_t g_statx_settling[2] = {};
bool g_block_end[2][24][2];
// End flag without the repeat flag, per decoded block: the voice mutes when that block has been played (with ENDX), not
// when it is decoded one block ahead. DMA can overwrite the source before playback.
bool g_block_mute[2][24][2];

bool *block_end(const Voice &v) {
    const int c = &v >= g_cores[1].voices ? 1 : 0;
    return g_block_end[c][&v - g_cores[c].voices];
}
bool *block_mute(const Voice &v) {
    const int c = &v >= g_cores[1].voices ? 1 : 0;
    return g_block_mute[c][&v - g_cores[c].voices];
}
// Diagnostics (off by default): PS2_SPU2_LEGACY_END=1 restores the old timing (mute when the last block is decoded ahead,
// so ENDX is never set for one-shot samples), for A/B in one binary; PS2_SPU2_VOICE_STATS=1 counts, per voice, key-ons,
// ENDX events and output energy, printed at exit.
const bool g_legacy_end = std::getenv("PS2_SPU2_LEGACY_END") != nullptr;
const bool g_voice_stats = std::getenv("PS2_SPU2_VOICE_STATS") != nullptr;
// PS2_SPU2_KEYON_LOG=1: one line per key-on and per one-shot end (IOP time in seconds), for per-phase analysis.
const bool g_keyon_log = std::getenv("PS2_SPU2_KEYON_LOG") != nullptr;
struct VoiceStats {
    std::uint64_t key_ons = 0, endx = 0, samples = 0, cut = 0;  // cut: key-on while the voice was still sounding
    double energy = 0;
};
VoiceStats g_stats[2][24];
VoiceStats &stats(const Voice &v) {
    const int c = &v >= g_cores[1].voices ? 1 : 0;
    return g_stats[c][&v - g_cores[c].voices];
}
std::uint16_t g_spdif_out = 0, g_spdif_mode = 0, g_spdif_media = 0;
std::vector<std::int16_t> g_audio;
bool g_record = false;
std::function<void(const std::int16_t *, std::size_t)> g_sink;
std::uint64_t g_next_tick = 0;
bool g_tick_pending = false;

void check_irq(std::uint32_t address, std::uint32_t words) {
    for (Core &k : g_cores) {
        if (!(k.attr & 0x40u) || k.irq) continue;
        if (((k.irqa - address) & kRamMask) >= words) continue;
        k.irq = true;
        static const bool trace = std::getenv("PS2_TRACE_SPU2") != nullptr;
        if (trace) std::fprintf(stderr, "[spu2] core %d irq at 0x%05X (access 0x%05X+%u) time %llu\n", static_cast<int>(&k - g_cores), k.irqa, address, words,
                                static_cast<unsigned long long>(kernel::now()));
        hw::raise_interrupt(kSpuLine);
    }
}

void decode_block(Voice &v, std::int16_t *out, bool *end, bool *mute) {
    static const int kFilter[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
    const std::uint32_t at = v.next & kRamMask;
    const std::uint16_t header = g_ram[at];
    const int shift = (header & 0xF) > 12 ? 9 : header & 0xF, filter = std::min((header >> 4) & 0xF, 4);
    const unsigned flags = header >> 8;
    for (int i = 0; i < 28; ++i) {
        const std::uint16_t word = g_ram[(at + 1 + i / 4) & kRamMask];
        std::int32_t sample = static_cast<std::int16_t>(((word >> ((i & 3) * 4)) & 0xF) << 12) >> shift;
        sample += (v.s1 * kFilter[filter][0] + v.s2 * kFilter[filter][1] + 32) >> 6;
        sample = std::clamp(sample, -32768, 32767);
        v.s2 = v.s1;
        v.s1 = sample;
        out[i] = static_cast<std::int16_t>(sample);
    }
    v.block[out == v.buffer ? 0 : 1] = at;
    end[out == v.buffer ? 0 : 1] = (flags & 1u) != 0;
    mute[out == v.buffer ? 0 : 1] = !g_legacy_end && (flags & 1u) && !(flags & 2u);
    if ((flags & 4u) && !v.lsax_written) v.lsax = at;
    v.next = (flags & 1u) ? v.lsax : (at + 8) & kRamMask;
    if (g_legacy_end && (flags & 1u) && !(flags & 2u)) {
        v.phase = kRelease;
        v.env.level = 0;
    }
}
void decode_block(Voice &v, std::int16_t *out) { decode_block(v, out, block_end(v), block_mute(v)); }

// Sounds of a corrected past. A frame that is run again is not heard: its time was heard already, with the wrong guess. A voice
// keyed on in such a frame therefore
//   - goes on where it is when the wrong frames had started the same sample (nothing starts twice);
//   - is heard from its beginning, as many frames late as the correction reaches back, when they had not: by a copy only the
//     output knows. The machine's own voice stays what it must be; at the output the copy stands in its place.
// A sound only the wrong frames had plays on to its end the same way: cut off in the middle it would click.
struct Start {
    std::uint64_t time = 0, off = 0;  // key on, key off (0: not yet)
    std::uint32_t ssa = 0;
    int core = 0, index = 0;
};
struct Late {
    int core = 0, index = 0;
    std::uint64_t key = 0;     // the Start it belongs to
    std::uint64_t behind = 0;  // the machine's voice; 0 before it is first heard
    Voice v;
    bool end[2] = {}, mute[2] = {};
    bool plays_on = false;  // only the wrong frames had it
};
constexpr std::uint64_t kSameSound = 8 * 800 * kCyclesPerSample;  // eight frames
std::deque<Start> g_starts;  // the last ones, in the order of the machine's time
std::vector<Start> g_taken_back;  // heard in frames that no longer count
std::vector<Late> g_late;

void forget_sounds() {
    g_starts.clear();
    g_taken_back.clear();
    g_late.clear();
}

struct Voices {
    Voice v[2][24];
    bool end[2][24][2], mute[2][24][2];
};
void keep_voices(Voices &k) {
    for (int c = 0; c < 2; ++c) std::copy(std::begin(g_cores[c].voices), std::end(g_cores[c].voices), k.v[c]);
    std::memcpy(k.end, g_block_end, sizeof k.end);
    std::memcpy(k.mute, g_block_mute, sizeof k.mute);
}

// The machine is back at g_next_tick; `heard`: its voices as they were.
void sounds_went_back(const Voices &heard) {
    std::uint32_t seen[2] = {};
    while (!g_starts.empty() && g_starts.back().time >= g_next_tick) {
        const Start start = g_starts.back();
        g_starts.pop_back();
        g_taken_back.push_back(start);
        if (std::exchange(seen[start.core], seen[start.core] | 1u << start.index) >> start.index & 1u) continue;  // an older sound of the voice
        if (std::any_of(g_late.begin(), g_late.end(), [&](const Late &l) { return l.key == start.time && l.core == start.core && l.index == start.index; })) continue;
        Late late;
        late.core = start.core, late.index = start.index, late.key = start.time, late.behind = 1, late.plays_on = true;
        late.v = heard.v[start.core][start.index];
        if (late.v.phase == kOff) continue;
        std::memcpy(late.end, heard.end[start.core][start.index], sizeof late.end);
        std::memcpy(late.mute, heard.mute[start.core][start.index], sizeof late.mute);
        g_late.push_back(late);
    }
    for (Start &s : g_starts)
        if (s.off >= g_next_tick) s.off = 0;
}

// Returns how the voice is heard, for the log.
const char *sound_starts(const Voice &v, int core, int index) {
    const Start start{g_next_tick, 0, v.ssa, core, index};
    while (!g_starts.empty() && g_starts.front().time + 64 * kSameSound < g_next_tick) g_starts.pop_front();
    std::erase_if(g_taken_back, [](const Start &s) { return s.time + 2 * kSameSound < g_next_tick; });
    g_starts.push_back(start);
    if (!rollback::silent()) return "live";
    const auto distance = [&](const Start &s) { return s.time > start.time ? s.time - start.time : start.time - s.time; };
    auto same = g_taken_back.end();
    for (auto it = g_taken_back.begin(); it != g_taken_back.end(); ++it)
        if (it->ssa == start.ssa && distance(*it) <= kSameSound && (same == g_taken_back.end() || distance(*it) < distance(*same))) same = it;
    if (same != g_taken_back.end()) {
        const auto of_it = [&](const Late &l) { return l.key == same->time && l.core == same->core && l.index == same->index; };
        std::erase_if(g_late, [&](const Late &l) { return l.plays_on && of_it(l); });
        for (Late &l : g_late)
            if (of_it(l)) l.key = start.time, l.core = core, l.index = index;
        g_taken_back.erase(same);
        return "again";
    }
    Late late;
    late.core = core, late.index = index, late.key = start.time, late.v = v;
    for (int i = 0; i < 2; ++i) late.end[i] = block_end(v)[i], late.mute[i] = block_mute(v)[i];
    g_late.push_back(late);
    return "late";
}

Start *start_of(const Late &l) {  // null: the machine's voice has another sound by now
    for (auto it = g_starts.rbegin(); it != g_starts.rend(); ++it)
        if (it->core == l.core && it->index == l.index) return it->time == l.key ? &*it : nullptr;
    return nullptr;
}

void key_on(Voice &v) {
    if (g_voice_stats && v.phase != kOff && v.env.level > 0) ++stats(v).cut;
    const bool sounding = v.phase != kOff && v.env.level > 0;
    v.key_on = false;
    v.lsax_written = false;
    v.end = false;
    v.next = v.ssa;
    v.s1 = v.s2 = 0;
    v.position = 0;
    v.phase = kAttack;
    v.env = Envelope{};
    if (g_voice_stats) ++stats(v).key_ons;
    decode_block(v, v.buffer);
    decode_block(v, v.buffer + 28);
    const int core = &v >= g_cores[1].voices ? 1 : 0, index = static_cast<int>(&v - g_cores[core].voices);
    const char *const heard = sound_starts(v, core, index);
    if (g_keyon_log)
        std::fprintf(stderr, "[spu2] kon %.4f %d %d ssa %05X pitch %04X sounding %d %s\n", static_cast<double>(kernel::now()) / 36864000.0, core, index, v.ssa, v.pitch,
                     sounding ? 1 : 0, heard);
    check_irq(v.block[0], 8);
}

void update_envelope(Voice &v) {
    Envelope &e = v.env;
    switch (v.phase) {
    case kAttack:
        e.step((v.adsr1 >> 8) & 0x7F, false, v.adsr1 & 0x8000u);
        if (e.level >= 0x7FFF) v.phase = kDecay;
        break;
    case kDecay:
        e.step(((v.adsr1 >> 4) & 0xF) << 2, true, true);
        if (e.level <= ((v.adsr1 & 0xF) + 1) * 0x800) v.phase = kSustain;
        break;
    case kSustain:
        e.step((v.adsr2 >> 6) & 0x7F, v.adsr2 & 0x4000u, v.adsr2 & 0x8000u);
        break;
    case kRelease:
        e.step((v.adsr2 & 0x1F) << 2, true, v.adsr2 & 0x20u);
        if (e.level <= 0) v.phase = kOff;
        break;
    default:
        break;
    }
}

std::int32_t volume(std::uint16_t reg, Envelope &e) {
    if (!(reg & 0x8000u)) return static_cast<std::int16_t>(reg << 1);
    e.step(reg & 0x7F, reg & 0x2000u, reg & 0x4000u);
    return e.level;
}

std::int16_t clamp16(std::int32_t v) { return static_cast<std::int16_t>(std::clamp(v, -32768, 32767)); }

// A voice whose envelope has reached zero is silent, not stopped: it keeps reading its blocks, sets ENDX and trips IRQA.
// Tekken 1 Arcade's music driver takes its clock from two voices and, on the way out, waits for them after keying them off.
void walk_silent(Voice &v, unsigned samples) {
    if (!(v.block[0] | v.block[1])) return;  // never keyed on
    std::uint32_t position = v.position + std::min<std::uint32_t>(v.pitch, 0x3FFFu) * samples;
    while ((position >> 12) >= 28) {
        position -= 28u << 12;
        v.end |= block_end(v)[0];
        v.block[0] = v.block[1];
        block_end(v)[0] = block_end(v)[1];
        check_irq(v.block[0], 8);
        const std::uint32_t at = v.next & kRamMask;
        const unsigned flags = g_ram[at] >> 8;
        v.block[1] = at;
        block_end(v)[1] = (flags & 1u) != 0;
        if ((flags & 4u) && !v.lsax_written) v.lsax = at;
        v.next = (flags & 1u) ? v.lsax : (at + 8) & kRamMask;
    }
    v.position = position;
}

void render_voice(Voice &v, std::uint32_t gates, std::int32_t (*dry)[2], std::int32_t (*wet)[2], std::int16_t *raw) {
    if (v.key_on) key_on(v);
    const std::uint32_t step = std::min<std::uint32_t>(v.pitch, 0x3FFFu);
    const bool sweep_l = v.voll & 0x8000u, sweep_r = v.volr & 0x8000u;
    const std::int32_t fixed_l = static_cast<std::int16_t>(v.voll << 1), fixed_r = static_cast<std::int16_t>(v.volr << 1);
    std::uint32_t position = v.position;
    for (unsigned n = 0; n < kBatch; ++n) {
        if (v.phase == kOff) {
            v.position = position;
            walk_silent(v, kBatch - n);
            return;
        }
        const std::uint32_t index = position >> 12, frac = position & 0xFFFu;
        const std::int32_t sample = (v.buffer[index] * static_cast<std::int32_t>(0x1000 - frac) + v.buffer[index + 1] * static_cast<std::int32_t>(frac)) >> 12;
        position += step;
        while ((position >> 12) >= 28) {
            position -= 28u << 12;
            std::memmove(v.buffer, v.buffer + 28, 28 * sizeof(std::int16_t));
            if (g_voice_stats && block_end(v)[0]) ++stats(v).endx;
            v.end |= block_end(v)[0];
            if (block_mute(v)[0]) {  // a one-shot sample has played its last block: release at level 0 (mute)
                v.phase = kRelease;
                v.env.level = 0;
            }
            v.block[0] = v.block[1];
            block_end(v)[0] = block_end(v)[1];
            block_mute(v)[0] = block_mute(v)[1];
            v.position = position;
            check_irq(v.block[0], 8);
            decode_block(v, v.buffer + 28);
        }
        update_envelope(v);
        const std::int32_t out = sample * v.env.level >> 15;
        if (g_voice_stats) {
            VoiceStats &st = stats(v);
            ++st.samples;
            st.energy += static_cast<double>(out) * out;
        }
        if (raw) raw[n] = clamp16(out);
        const std::int32_t l = out * (sweep_l ? volume(v.voll, v.vol[0]) : fixed_l) >> 15, r = out * (sweep_r ? volume(v.volr, v.vol[1]) : fixed_r) >> 15;
        if (gates & 1u) dry[n][0] += l;
        if (gates & 2u) dry[n][1] += r;
        if (gates & 4u) wet[n][0] += l;
        if (gates & 8u) wet[n][1] += r;
    }
    v.position = position;
}

// What core `c` puts on side `s` of the output for a dry voice sample of 0x8000.
std::int32_t to_output(int c, int s) {
    const unsigned left = s ? 0u : 1u;
    const auto level = [](std::uint16_t reg) { return reg & 0x8000u ? 0x7FFF : static_cast<std::int32_t>(static_cast<std::int16_t>(reg << 1)); };
    if (!(g_cores[c].regs[0x198 >> 1] & (0x400u << left))) return 0;
    std::int32_t gain = level(g_cores[c].mvol[s]);
    if (!c) {
        if (!(g_cores[1].regs[0x198 >> 1] & (0x4u << left))) return 0;
        gain = (gain * static_cast<std::int16_t>(g_cores[1].avol[s]) >> 15) * level(g_cores[1].mvol[s]) >> 15;
    }
    return gain;
}

// One batch of a late sound added to `out`, in place of `own`, what the machine's voice gave. False when it is over.
bool render_late(Late &l, const std::int32_t (*own)[2], std::int16_t *out) {
    Voice &v = l.v;
    const Start *const start = start_of(l);
    if (!l.behind) l.behind = g_next_tick - l.key;
    if (start) {
        const Voice &m = g_cores[l.core].voices[l.index];
        v.pitch = m.pitch, v.adsr1 = m.adsr1, v.adsr2 = m.adsr2;
        for (int s = 0; s < 2; ++s) {
            std::uint16_t &to = s ? v.volr : v.voll;
            const std::uint16_t from = s ? m.volr : m.voll;
            if (to != from) to = from, v.vol[s] = m.vol[s];
        }
        if (start->off && g_next_tick >= start->off + l.behind) v.phase = kRelease;
    }
    const Core &k = g_cores[l.core];
    const std::uint32_t gate[2] = {(k.regs[0x188 >> 1] | (k.regs[0x18A >> 1] & 0xFFu) << 16) >> l.index & 1u, (k.regs[0x190 >> 1] | (k.regs[0x192 >> 1] & 0xFFu) << 16) >> l.index & 1u};
    const std::int32_t gain[2] = {to_output(l.core, 0), to_output(l.core, 1)};
    const std::uint32_t step = std::min<std::uint32_t>(v.pitch, 0x3FFFu);
    for (unsigned n = 0; n < kBatch; ++n) {
        std::int32_t sample[2] = {};
        if (v.phase != kOff) {
            const std::uint32_t index = v.position >> 12, frac = v.position & 0xFFFu;
            const std::int32_t raw = (v.buffer[index] * static_cast<std::int32_t>(0x1000 - frac) + v.buffer[index + 1] * static_cast<std::int32_t>(frac)) >> 12;
            v.position += step;
            while ((v.position >> 12) >= 28) {
                v.position -= 28u << 12;
                std::memmove(v.buffer, v.buffer + 28, 28 * sizeof(std::int16_t));
                if (l.mute[0]) v.phase = kRelease, v.env.level = 0;
                else if (l.end[0] && !start) v.phase = kRelease;  // a loop nobody would end
                v.block[0] = v.block[1];
                l.end[0] = l.end[1];
                l.mute[0] = l.mute[1];
                decode_block(v, v.buffer + 28, l.end, l.mute);
            }
            update_envelope(v);
            const std::int32_t level = raw * v.env.level >> 15;
            sample[0] = level * volume(v.voll, v.vol[0]) >> 15;
            sample[1] = level * volume(v.volr, v.vol[1]) >> 15;
        }
        for (int s = 0; s < 2; ++s) out[n * 2 + s] = clamp16(out[n * 2 + s] + (((gate[s] ? sample[s] : 0) - (start ? own[n][s] : 0)) * gain[s] >> 15));
    }
    return v.phase != kOff;
}

void feed_input(int core) {
    Core &k = g_cores[core];
    while (!k.transfers.empty() && k.input_count + 256 <= kInputFrames) {
        Transfer &t = k.transfers.front();
        const std::uint32_t chunk = std::min<std::uint32_t>(t.bytes, 1024);
        const std::uint32_t frames = std::max<std::uint32_t>(chunk / 4, 1);
        const std::uint8_t *src = ram_ptr(t.madr);
        for (std::uint32_t i = 0; i < frames; ++i) {
            std::int16_t l, r;
            std::memcpy(&l, src + i * 2, 2);
            std::memcpy(&r, src + chunk / 2 + i * 2, 2);
            const unsigned slot = (k.input_read + k.input_count + i) % kInputFrames;
            k.input[slot][0] = l;
            k.input[slot][1] = r;
            g_ram[kInputBase[core] + slot] = static_cast<std::uint16_t>(l);
            g_ram[kInputBase[core] + 0x200 + slot] = static_cast<std::uint16_t>(r);
        }
        k.input_count += frames;
        t.madr += chunk;
        t.bytes -= chunk;
        if (!t.bytes) {
            const int channel = t.channel;
            k.transfers.pop_front();
            if (channel >= 0) kernel::schedule(kernel::now() + 32, kernel::Job{kernel::kJobDmaDone, static_cast<std::uint32_t>(channel)});
        }
    }
}

void render_input(int core, std::int32_t &left, std::int32_t &right, std::int16_t &raw_l, std::int16_t &raw_r) {
    Core &k = g_cores[core];
    if (!k.input_count) return;
    const unsigned slot = k.input_read;
    check_irq(kInputBase[core] + slot, 1);
    raw_l = k.input[slot][0];
    raw_r = k.input[slot][1];
    left += k.input[slot][0] * static_cast<std::int16_t>(k.bvol[0]) >> 15;
    right += k.input[slot][1] * static_cast<std::int16_t>(k.bvol[1]) >> 15;
    k.input_read = (k.input_read + 1) % kInputFrames;
    --k.input_count;
}

std::int32_t master(std::uint16_t reg) { return reg & 0x8000u ? 0x7FFF : static_cast<std::int16_t>(reg << 1); }

std::uint32_t reg20(const Core &k, std::uint32_t off) { return ((k.regs[off >> 1] & 0xFu) << 16) | k.regs[(off + 2) >> 1]; }

std::int32_t fir(const std::int16_t *history, std::uint32_t head) {
    // Newest first against the table; the table is symmetric, so this is history[j] * table[(j - head - 1) mod 39], and
    // with the table twice in a row there is no modulo in the loop.
    static constexpr auto kTwice = [] {
        std::array<std::int16_t, 2 * kTaps> t{};
        for (unsigned i = 0; i < 2 * kTaps; ++i) t[i] = static_cast<std::int16_t>(kHalfBand[i % kTaps]);
        return t;
    }();
    static_assert([] {
        for (unsigned i = 0; i < kTaps; ++i)
            if (kHalfBand[i] != kHalfBand[kTaps - 1 - i]) return false;
        return true;
    }());
    const std::int16_t *coefficient = kTwice.data() + (kTaps - 1 - head);
    std::int32_t acc = 0;
    for (unsigned j = 0; j < kTaps; ++j) acc += history[j] * coefficient[j];
    return acc;
}

std::int32_t mul(std::int32_t a, std::int32_t b) { return a * b >> 15; }

// One 48 kHz sample of core k's reverb: takes the wet mix, returns the reverb output before EVOL. The work area is only
// touched every other sample and only while ATTR bit 7 enables effects; the zero-stuffed output decays to silence after.
void reverb(Core &k, std::int32_t wet_l, std::int32_t wet_r, std::int32_t &out_l, std::int32_t &out_r) {
    Reverb &r = k.rev;
    r.head = (r.head + 1) % kTaps;
    r.in[0][r.head] = clamp16(wet_l);
    r.in[1][r.head] = clamp16(wet_r);
    r.out[0][r.head] = r.out[1][r.head] = 0;
    const std::uint32_t esa = reg20(k, 0x2E0), eea = ((k.regs[0x33C >> 1] & 0xFu) << 16) | 0xFFFFu;
    if ((r.odd ^= 1u) && (k.attr & 0x80u) && eea > esa) {
        const std::uint32_t size = eea - esa + 1;
        if (r.pos >= size) r.pos = 0;
        const auto at = [&](std::uint32_t reg, std::uint32_t back) { return esa + ((r.pos + reg20(k, reg) % size) % size + size - back % size) % size; };
        const auto rd = [&](std::uint32_t reg, std::uint32_t back) {
            const std::uint32_t a = at(reg, back);
            check_irq(a, 1);
            return static_cast<std::int32_t>(static_cast<std::int16_t>(g_ram[a]));
        };
        const auto wr = [&](std::uint32_t reg, std::int32_t v) {
            const std::uint32_t a = at(reg, 0);
            check_irq(a, 1);
            g_ram[a] = static_cast<std::uint16_t>(clamp16(v));
        };
        const auto vol = [&](int i) { return static_cast<std::int32_t>(static_cast<std::int16_t>(k.rvol[i])); };
        const std::int32_t in[2] = {mul(clamp16(fir(r.in[0], r.head) >> 15), vol(kInL)), mul(clamp16(fir(r.in[1], r.head) >> 15), vol(kInR))};
        const auto iir = [&](std::uint32_t m, std::uint32_t d, std::int32_t x) {
            const std::int32_t prev = rd(m, 1);
            wr(m, mul(clamp16(x + mul(rd(d, 0), vol(kWall))) - prev, vol(kIir)) + prev);
        };
        iir(0x2EC, 0x304, in[0]); // same side: mLSAME from dLSAME, mRSAME from dRSAME
        iir(0x2F0, 0x308, in[1]);
        iir(0x30C, 0x328, in[0]); // cross: mLDIFF from dRDIFF, mRDIFF from dLDIFF
        iir(0x310, 0x324, in[1]);
        const std::uint32_t apf_delay[2] = {reg20(k, 0x2E4), reg20(k, 0x2E8)};
        for (int s = 0; s < 2; ++s) {
            const std::uint32_t o = s * 4u;
            std::int32_t y = clamp16(mul(vol(kComb1), rd(0x2F4 + o, 0)) + mul(vol(kComb2), rd(0x2FC + o, 0)) + mul(vol(kComb3), rd(0x314 + o, 0)) +
                                     mul(vol(kComb4), rd(0x31C + o, 0)));
            for (int a = 0; a < 2; ++a) {
                const std::uint32_t m = (a ? 0x334u : 0x32Cu) + o;
                const std::int32_t t = rd(m, apf_delay[a]), g = vol(a ? kApf2 : kApf1);
                y = clamp16(y - mul(g, t));
                wr(m, y);
                y = clamp16(mul(y, g) + t);
            }
            r.out[s][r.head] = static_cast<std::int16_t>(y);
        }
        r.pos = (r.pos + 1) % size;
    }
    out_l = clamp16(fir(r.out[0], r.head) >> 14);
    out_r = clamp16(fir(r.out[1], r.head) >> 14);
}

std::uint32_t mask24(const Core &k, std::uint32_t off) { return k.regs[off >> 1] | ((k.regs[(off + 2) >> 1] & 0xFFu) << 16); }

// Each core streams every sample into fixed rings in SPU RAM, per core c at c*0x800: input L/R (core 1's input is core 0's
// output), voice 1, voice 3; at 0x1000+c*0x800: dry L/R, wet L/R. Those writes trip IRQA, and some games (Burnout 3:
// IRQA 0x400) use that as their audio clock. One range check per ring per batch keeps it cheap.
void write_rings(int core, const std::int16_t (*rings)[kBatch]) {
    const auto pos = static_cast<std::uint32_t>(g_next_tick / (kBatch * kCyclesPerSample) % (kRingWords / kBatch) * kBatch);
    for (std::uint32_t r = 0; r < 8; ++r) {
        const std::uint32_t at = (r < 4 ? 0u : 0x1000u) + core * 0x800u + (r & 3u) * kRingWords + pos;
        for (unsigned n = 0; n < kBatch; ++n) g_ram[at + n] = static_cast<std::uint16_t>(rings[r][n]);
        check_irq(at, kBatch);
    }
}

void tick() {
    std::int16_t out[kBatch * 2];
    std::int32_t dry[2][kBatch][2] = {}, wet[2][kBatch][2] = {}, inp[2][kBatch][2] = {};
    std::int16_t rings[2][8][kBatch] = {};
    // What the machine's own voices gave where late sounds stand in for them, only when this batch is heard. In a frame that runs
    // again a voice keyed on below may take entries out of g_late: the ones behind them would then share a place here, and the
    // capture rings get a voice twice.
    static std::vector<std::array<std::int32_t[2], kBatch>> own;
    own.assign(rollback::silent() ? 0 : g_late.size(), {});
    static const bool count = std::getenv("PS2_SPU2_COUNT") != nullptr;
    static std::uint64_t ticks = 0, active = 0, phases[5] = {};
    static const char *const mute = std::getenv("PS2_SPU2_MUTE");
    static const bool mute_music = mute && std::strcmp(mute, "music") == 0, mute_voices = mute && std::strcmp(mute, "voices") == 0;
    static const bool levels = std::getenv("PS2_SPU2_LEVELS") != nullptr;
    static double voice_energy = 0, music_energy = 0, reverb_energy = 0;
    static std::uint64_t level_samples = 0, clipped = 0;
    for (int c = 0; c < 2; ++c) {
        Core &k = g_cores[c];
        const std::uint32_t vl = mask24(k, 0x188), el = mask24(k, 0x18C), vr = mask24(k, 0x190), er = mask24(k, 0x194);
        for (int i = 0; i < 24; ++i) {
            Voice &v = k.voices[i];
            if (!v.key_on && v.phase == kOff) {
                walk_silent(v, kBatch);
                continue;
            }
            if (count) {
                ++active;
                ++phases[v.phase];
            }
            const std::uint32_t gates = (vl >> i & 1u) | (vr >> i & 1u) << 1 | (el >> i & 1u) << 2 | (er >> i & 1u) << 3;
            std::int16_t *const raw = i == 1 ? rings[c][2] : i == 3 ? rings[c][3] : nullptr;
            std::size_t late = 0;
            while (late < own.size() && !(g_late[late].core == c && g_late[late].index == i && start_of(g_late[late]))) ++late;
            if (late == own.size()) {
                render_voice(v, gates, dry[c], wet[c], raw);
                continue;
            }
            render_voice(v, gates, own[late].data(), wet[c], raw);
            for (unsigned n = 0; n < kBatch; ++n)
                for (int s = 0; s < 2; ++s) dry[c][n][s] += own[late][n][s];
        }
        for (unsigned n = 0; n < kBatch; ++n) {
            rings[c][4][n] = clamp16(dry[c][n][0]);
            rings[c][5][n] = clamp16(dry[c][n][1]);
            rings[c][6][n] = clamp16(wet[c][n][0]);
            rings[c][7][n] = clamp16(wet[c][n][1]);
        }
        std::int16_t unused[2];
        for (unsigned n = 0; n < kBatch; ++n)
            render_input(c, inp[c][n][0], inp[c][n][1], c ? unused[0] : rings[0][0][n], c ? unused[1] : rings[0][1][n]);
        if (mute_music) std::memset(inp[c], 0, sizeof inp[c]);
        if (mute_voices) {
            std::memset(dry[c], 0, sizeof dry[c]);
            std::memset(wet[c], 0, sizeof wet[c]);
        }
    }
    // MMIX routes, per core and side, voices (bits 11/10 dry, 9/8 wet), the ADMA input (7/6, 5/4) and the other core's
    // output (3/2, 1/0) into the dry and wet buses; core 0's output, after its MVOL, is core 1's external input and only
    // core 1 reaches the DAC.
    for (unsigned n = 0; n < kBatch; ++n) {
        std::int32_t ext[2] = {};
        for (int c = 0; c < 2; ++c) {
            Core &k = g_cores[c];
            const std::uint32_t mmix = k.regs[0x198 >> 1];
            std::int32_t td[2], tw[2], rv[2];
            for (int s = 0; s < 2; ++s) {
                const unsigned left = s ? 0u : 1u;
                td[s] = clamp16((mmix & (0x400u << left) ? dry[c][n][s] : 0) + (mmix & (0x40u << left) ? inp[c][n][s] : 0) + (mmix & (0x4u << left) ? ext[s] : 0));
                tw[s] = clamp16((mmix & (0x100u << left) ? wet[c][n][s] : 0) + (mmix & (0x10u << left) ? inp[c][n][s] : 0) + (mmix & (0x1u << left) ? ext[s] : 0));
            }
            reverb(k, tw[0], tw[1], rv[0], rv[1]);
            for (int s = 0; s < 2; ++s) {
                const std::int32_t effect = mul(rv[s], static_cast<std::int16_t>(k.evol[s]));
                const std::int32_t mixed = td[s] + effect;
                if (c && (mixed > 32767 || mixed < -32768)) ++clipped;
                const std::int32_t core_out = clamp16(mul(clamp16(mixed), master(k.mvol[s])));
                if (levels) {
                    const double v = static_cast<double>(dry[c][n][s]), m = static_cast<double>(inp[c][n][s]), e = static_cast<double>(effect);
                    voice_energy += v * v;
                    music_energy += m * m;
                    reverb_energy += e * e;
                }
                if (!c) {
                    rings[1][s][n] = static_cast<std::int16_t>(core_out);
                    ext[s] = mul(core_out, static_cast<std::int16_t>(g_cores[1].avol[s]));
                } else out[n * 2 + s] = static_cast<std::int16_t>(core_out);
            }
        }
    }
    if (levels && (level_samples += kBatch) >= 48000u * 2u) {
        const double samples = static_cast<double>(level_samples * 4);
        std::fprintf(stderr, "[spu2] levels: voices %.0f, music %.0f, reverb %.0f, clipped %llu, mvol core0 %04X/%04X core1 %04X/%04X evol %04X/%04X %04X/%04X\n",
                     std::sqrt(voice_energy / samples), std::sqrt(music_energy / samples), std::sqrt(reverb_energy / samples), static_cast<unsigned long long>(clipped),
                     g_cores[0].mvol[0], g_cores[0].mvol[1], g_cores[1].mvol[0], g_cores[1].mvol[1], g_cores[0].evol[0], g_cores[0].evol[1], g_cores[1].evol[0],
                     g_cores[1].evol[1]);
        voice_energy = music_energy = reverb_energy = 0;
        level_samples = clipped = 0;
    }
    write_rings(0, rings[0]);
    write_rings(1, rings[1]);
    if (count && ++ticks % 15000 == 0)
        std::fprintf(stderr, "[spu2] %.1f voices per batch (attack %.1f decay %.1f sustain %.1f release %.1f)\n", static_cast<double>(active) / ticks,
                     static_cast<double>(phases[1]) / ticks, static_cast<double>(phases[2]) / ticks, static_cast<double>(phases[3]) / ticks, static_cast<double>(phases[4]) / ticks);
    if (!rollback::silent())
        for (std::size_t i = own.size(); i-- > 0;)
            if (!render_late(g_late[i], own[i].data(), out)) g_late.erase(g_late.begin() + static_cast<std::ptrdiff_t>(i));
    if (g_record && !rollback::silent()) g_audio.insert(g_audio.end(), out, out + kBatch * 2);
    if (g_sink && !rollback::silent()) g_sink(out, kBatch);  // a frame run again after a rollback was heard already
    feed_input(0);
    feed_input(1);
    g_next_tick += kBatch * kCyclesPerSample;
    kernel::schedule(g_next_tick, kernel::Job{kernel::kJobSpuTick});
}

void keep_ticking() {
    if (g_tick_pending) return;
    g_tick_pending = true;
    g_next_tick = kernel::now() + kBatch * kCyclesPerSample;
    kernel::schedule(g_next_tick, kernel::Job{kernel::kJobSpuTick});
}

std::uint32_t set_hi(std::uint32_t address, std::uint32_t v) { return ((v & 0xFu) << 16) | (address & 0xFFFFu); }
std::uint32_t set_lo(std::uint32_t address, std::uint32_t v) { return (address & 0xF0000u) | (v & 0xFFFFu); }

std::uint32_t read_voice(Core &k, std::uint32_t off) {
    if (off < 0x180u) {
        const Voice &v = k.voices[off >> 4];
        switch (off & 0xFu) {
        case 0x0: return v.voll;
        case 0x2: return v.volr;
        case 0x4: return v.pitch;
        case 0x6: return v.adsr1;
        case 0x8: return v.adsr2;
        case 0xA: return static_cast<std::uint32_t>(v.env.level);
        case 0xC: return static_cast<std::uint32_t>(v.vol[0].level);
        default: return static_cast<std::uint32_t>(v.vol[1].level);
        }
    }
    const Voice &v = k.voices[(off - 0x1C0u) / 12];
    const std::uint32_t nax = (v.block[0] + 1 + (v.position >> 14)) & kRamMask;
    switch ((off - 0x1C0u) % 12) {
    case 0: return v.ssa >> 16;
    case 2: return v.ssa & 0xFFFFu;
    case 4: return v.lsax >> 16;
    case 6: return v.lsax & 0xFFFFu;
    case 8: return nax >> 16;
    default: return nax & 0xFFFFu;
    }
}

void write_voice(Core &k, std::uint32_t off, std::uint32_t value) {
    if (off < 0x180u) {
        Voice &v = k.voices[off >> 4];
        switch (off & 0xFu) {
        case 0x0:
            v.voll = static_cast<std::uint16_t>(value);
            if (!(value & 0x8000u)) v.vol[0].level = static_cast<std::int16_t>(value << 1);
            break;
        case 0x2:
            v.volr = static_cast<std::uint16_t>(value);
            if (!(value & 0x8000u)) v.vol[1].level = static_cast<std::int16_t>(value << 1);
            break;
        case 0x4: v.pitch = static_cast<std::uint16_t>(value); break;
        case 0x6: v.adsr1 = static_cast<std::uint16_t>(value); break;
        case 0x8: v.adsr2 = static_cast<std::uint16_t>(value); break;
        case 0xA: v.env.level = static_cast<std::int16_t>(value); break;
        default: break;
        }
        return;
    }
    Voice &v = k.voices[(off - 0x1C0u) / 12];
    switch ((off - 0x1C0u) % 12) {
    case 0: v.ssa = set_hi(v.ssa, value); break;
    case 2: v.ssa = set_lo(v.ssa, value); break;
    case 4: v.lsax = set_hi(v.lsax, value); v.lsax_written = true; break;
    case 6: v.lsax = set_lo(v.lsax, value); v.lsax_written = true; break;
    case 8: v.next = set_hi(v.next, value); break;
    default: v.next = set_lo(v.next, value); break;
    }
}

void key(Core &k, std::uint32_t mask, bool on) {
    for (int i = 0; i < 24; ++i) {
        if (!(mask & (1u << i))) continue;
        Voice &v = k.voices[i];
        if (on) {
            v.key_on = true;
            // KON clears ENDX when it is written, not when the voice starts: a driver that polls right after keying on must
            // not take the end of the voice's previous sound for the end of this one.
            v.end = false;
        } else if (v.key_on) v.key_on = false;
        else if (v.phase != kOff) {
            v.phase = kRelease;
            for (auto it = g_starts.rbegin(); it != g_starts.rend(); ++it)
                if (it->core == (&k == &g_cores[1]) && it->index == i) {
                    if (!it->off) it->off = g_next_tick;
                    break;
                }
        }
    }
}

std::uint32_t read_core(int core, std::uint32_t off) {
    Core &k = g_cores[core];
    if (off < 0x180u || (off >= 0x1C0u && off < 0x2E0u)) return read_voice(k, off);
    switch (off) {
    case 0x19A: return k.attr;
    case 0x19C: return k.irqa >> 16;
    case 0x19E: return k.irqa & 0xFFFFu;
    case 0x1A8: return k.tsa >> 16;
    case 0x1AA: return k.tsa & 0xFFFFu;
    case 0x1B0: return k.admas;
    case 0x340:
    case 0x342: {
        std::uint32_t endx = 0;
        for (int i = 0; i < 24; ++i)
            if (k.voices[i].end) endx |= 1u << i;
        return off == 0x340 ? endx & 0xFFFFu : endx >> 16;
    }
    case 0x344:
        if (g_statx_settling[core]) {
            --g_statx_settling[core];
            return 0;
        }
        return 0x80u;
    default: return k.regs[off >> 1];
    }
}

void write_core(int core, std::uint32_t off, std::uint32_t value) {
    Core &k = g_cores[core];
    static const bool trace = std::getenv("PS2_TRACE_SPU2") != nullptr;
    if (trace && off >= 0x180u && !(off >= 0x1C0u && off < 0x2E0u) && off != 0x1AC)
        std::fprintf(stderr, "[spu2] core %d reg 0x%03X = 0x%04X\n", core, off, value);
    if (off < 0x180u || (off >= 0x1C0u && off < 0x2E0u)) {
        write_voice(k, off, value);
        return;
    }
    k.regs[off >> 1] = static_cast<std::uint16_t>(value);
    switch (off) {
    case 0x19A:
        if ((value & 0x8000u) && !(k.attr & 0x8000u)) g_statx_settling[core] = 16;
        k.attr = static_cast<std::uint16_t>(value);
        if (!(value & 0x40u)) k.irq = false;
        break;
    case 0x19C: k.irqa = set_hi(k.irqa, value); break;
    case 0x19E: k.irqa = set_lo(k.irqa, value); break;
    case 0x1A0: key(k, value, true); break;
    case 0x1A2: key(k, value << 16, true); break;
    case 0x1A4: key(k, value, false); break;
    case 0x1A6: key(k, value << 16, false); break;
    case 0x1A8: k.tsa = set_hi(k.tsa, value); break;
    case 0x1AA: k.tsa = set_lo(k.tsa, value); break;
    case 0x1AC:
        check_irq(k.tsa, 1);
        g_ram[k.tsa] = static_cast<std::uint16_t>(value);
        k.tsa = (k.tsa + 1) & kRamMask;
        break;
    case 0x1B0:
        k.admas = static_cast<std::uint16_t>(value);
        if (!value) k.input_count = k.input_read = 0;
        break;
    case 0x340:
        for (int i = 0; i < 16; ++i) k.voices[i].end = false;
        break;
    case 0x342:
        for (int i = 16; i < 24; ++i) k.voices[i].end = false;
        break;
    default: break;
    }
}

std::uint16_t *master_reg(int core, std::uint32_t off) {
    Core &k = g_cores[core];
    switch (off) {
    case 0x0: return &k.mvol[0];
    case 0x2: return &k.mvol[1];
    case 0x4: return &k.evol[0];
    case 0x6: return &k.evol[1];
    case 0x8: return &k.avol[0];
    case 0xA: return &k.avol[1];
    case 0xC: return &k.bvol[0];
    case 0xE: return &k.bvol[1];
    default: return off >= 0x14u && off < 0x28u ? &k.rvol[(off - 0x14u) / 2] : nullptr;
    }
}

std::uint32_t read_global(std::uint32_t off) {
    switch (off) {
    case 0x7C0: return g_spdif_out;
    case 0x7C2: return (g_cores[0].irq ? 4u : 0u) | (g_cores[1].irq ? 8u : 0u);
    case 0x7C6: return g_spdif_mode;
    case 0x7C8: return g_spdif_media;
    default: return 0;
    }
}

void write_global(std::uint32_t off, std::uint32_t value) {
    switch (off) {
    case 0x7C0: g_spdif_out = static_cast<std::uint16_t>(value); break;
    case 0x7C6: g_spdif_mode = static_cast<std::uint16_t>(value); break;
    case 0x7C8: g_spdif_media = static_cast<std::uint16_t>(value); break;
    default: break;
    }
}

}

void reset() {
    kernel::register_job(kernel::kJobSpuTick, [](const kernel::Job &) {
        const auto start = std::chrono::steady_clock::now();
        tick();
        add_subsystem_ns(Subsystem::spu2, static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count()));
    });
    std::fill(g_ram, g_ram + kRamWords, 0);
    for (Core &k : g_cores) k = Core{};
    std::memset(g_statx_settling, 0, sizeof g_statx_settling);
    std::memset(g_block_end, 0, sizeof g_block_end);
    std::memset(g_block_mute, 0, sizeof g_block_mute);
    g_spdif_out = g_spdif_mode = g_spdif_media = 0;
    g_audio.clear();
    forget_sounds();
    g_record = std::getenv("PS2_DUMP_AUDIO") != nullptr;
    g_next_tick = 0;
    g_tick_pending = false;
}

std::uint16_t *ram() { return g_ram; }

std::uint32_t read(std::uint32_t a, unsigned size) {
    keep_ticking();
    const std::uint32_t off = a & 0x7FEu;
    std::uint32_t value = 0;
    if (off < 0x760u) value = read_core((off & 0x400u) ? 1 : 0, off & 0x3FEu);
    else if (off < 0x7B0u) {
        if (const std::uint16_t *reg = master_reg((off - 0x760u) / 0x28, (off - 0x760u) % 0x28)) value = *reg;
    } else value = read_global(off);
    if (size == 4) value |= read(a + 2, 2) << 16;
    return value;
}

void write(std::uint32_t a, std::uint32_t v, unsigned size) {
    keep_ticking();
    if (size == 4) {
        write(a, v & 0xFFFFu, 2);
        write(a + 2, v >> 16, 2);
        return;
    }
    const std::uint32_t off = a & 0x7FEu;
    v &= 0xFFFFu;
    if (off < 0x760u) write_core((off & 0x400u) ? 1 : 0, off & 0x3FEu, v);
    else if (off < 0x7B0u) {
        static const bool trace = std::getenv("PS2_TRACE_SPU2") != nullptr;
        if (trace) std::fprintf(stderr, "[spu2] master 0x%03X = 0x%04X\n", off, v);
        if (std::uint16_t *reg = master_reg((off - 0x760u) / 0x28, (off - 0x760u) % 0x28)) *reg = static_cast<std::uint16_t>(v);
    } else write_global(off, v);
}

void dma(int core, std::uint32_t madr, std::uint32_t words, bool to_spu, int channel) {
    keep_ticking();
    Core &k = g_cores[core];
    if (to_spu && (k.admas & (1u << core))) {
        k.transfers.push_back(Transfer{madr, words * 4, channel});
        feed_input(core);
        return;
    }
    const std::uint32_t halfwords = words * 2;
    if (to_spu) check_irq(k.tsa, halfwords);
    for (std::uint32_t i = 0; i < halfwords; ++i) {
        std::uint16_t *spu = &g_ram[(k.tsa + i) & kRamMask];
        std::uint8_t *iop = ram_ptr(madr + i * 2);
        if (to_spu) std::memcpy(spu, iop, 2);
        else std::memcpy(iop, spu, 2);
    }
    k.tsa = (k.tsa + halfwords) & kRamMask;
    if (channel >= 0) kernel::schedule(kernel::now() + 64 + words / 4, kernel::Job{kernel::kJobDmaDone, static_cast<std::uint32_t>(channel)});
}

void stop_dma(int core) { g_cores[core].transfers.clear(); }

void set_sink(std::function<void(const std::int16_t *, std::size_t)> sink) { g_sink = std::move(sink); }

void dump_voices() {
    if (g_voice_stats)
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 24; ++i) {
                const VoiceStats &st = g_stats[c][i];
                if (!st.key_ons) continue;
                std::fprintf(stderr, "[spu2] stats core %d voice %d key_ons %llu cut %llu endx %llu samples %llu rms %.0f energy %.4g\n", c, i,
                             static_cast<unsigned long long>(st.key_ons), static_cast<unsigned long long>(st.cut), static_cast<unsigned long long>(st.endx),
                             static_cast<unsigned long long>(st.samples), st.samples ? std::sqrt(st.energy / static_cast<double>(st.samples)) : 0.0,
                             st.energy);
            }
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < 24; ++i) {
            const Voice &v = g_cores[c].voices[i];
            if (v.phase == kOff && !v.end) continue;
            const std::uint16_t header = g_ram[v.block[0] & kRamMask];
            std::fprintf(stderr, "[spu2] core %d voice %d phase %d ssa 0x%05X lsax 0x%05X block 0x%05X flags %X next 0x%05X pitch 0x%04X env %d end %d\n", c, i,
                         static_cast<int>(v.phase), v.ssa, v.lsax, v.block[0], header >> 8, v.next, v.pitch, v.env.level, v.end ? 1 : 0);
        }
}

void dump_audio(const char *path) {
    std::FILE *f = std::fopen(path, "wb");
    if (!f) return;
    const std::uint32_t bytes = static_cast<std::uint32_t>(g_audio.size() * 2);
    const std::uint32_t header[] = {0x46464952u, 36 + bytes, 0x45564157u, 0x20746D66u, 16,         0x00020001u,
                                    48000,       48000 * 4,  0x00100004u, 0x61746164u, bytes};
    std::fwrite(header, 4, sizeof header / 4, f);
    std::fwrite(g_audio.data(), 2, g_audio.size(), f);
    std::fclose(f);
}

}

namespace ps2::iop::spu2 {

void state(ps2::state::Stream &s) {
    s.tag("spu2");
    static Voices heard;
    if (s.loading() && s.rollback()) keep_voices(heard);
    if (!s.rollback()) {
        std::uint32_t words = kRamWords;  // as the vector this memory once was
        s.pod(words);
        if (words != kRamWords) throw std::runtime_error("state with another SPU2 memory size");
        s.bytes(g_ram, kRamWords * 2);
    }
    for (Core &k : g_cores) {
        s.pod(k.voices);
        if (s.loading() && s.version() < 11)
            for (const Voice &v : k.voices)
                for (int i = 0; i < 2; ++i) {
                    const unsigned flags = g_ram[v.block[i] & kRamMask] >> 8;
                    block_end(v)[i] = flags & 1u;
                    block_mute(v)[i] = (flags & 1u) && !(flags & 2u);
                }
        s.pod(k.attr);
        s.pod(k.admas);
        s.pod(k.irqa);
        s.pod(k.tsa);
        s.pod(k.mvol);
        s.pod(k.bvol);
        s.pod(k.avol);
        s.pod(k.evol);
        s.pod(k.irq);
        s.pod(k.input);
        s.pod(k.input_read);
        s.pod(k.input_count);
        s.deque(k.transfers, [&s](Transfer &t) {
            s.pod(t.madr);
            s.pod(t.bytes);
            s.pod(t.channel);
        });
        s.pod(k.regs);
        if (s.version() >= 8) {
            s.pod(k.rvol);
            s.pod(k.rev);
        } else if (s.loading()) {
            std::fill(std::begin(k.rvol), std::end(k.rvol), std::uint16_t{0});
            k.rev = Reverb{};
        }
    }
    s.pod(g_spdif_out);
    s.pod(g_spdif_mode);
    s.pod(g_spdif_media);
    s.pod(g_next_tick);
    s.pod(g_tick_pending);
    if (s.version() >= 11) {
        s.pod(g_statx_settling);
        s.pod(g_block_end);
        s.pod(g_block_mute);
    } else if (s.loading()) {
        std::memset(g_statx_settling, 0, sizeof g_statx_settling);
    }
    if (s.loading()) {
        if (s.rollback()) sounds_went_back(heard);
        else forget_sounds();
    }
}

}
