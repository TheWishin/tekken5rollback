// SPDX-License-Identifier: GPL-3.0-or-later
// Netplay wire format: what two game instances send each other over UDP. Pure functions on byte buffers, no sockets
// and no state, so the parser can be tested with random and cut packets (tests/net/net_test.cpp).
// Ported from our Tekken 4 port (runtime/tekken4_net.cpp, MIT: see LICENSE-MIT-tekken4_net.txt): HELLO / INPUT /
// PING / BYE / REJECT, a per-process nonce, an optional SipHash-2-4 tag on every packet. New here: HELLO carries the
// game and a settings fingerprint, BYE a reason. Little-endian on the wire. Any change of a layout raises kNetVersion.
#pragma once

#include <cstddef>
#include <cstdint>

namespace net {

inline constexpr std::uint8_t kNetVersion = 3;
inline constexpr std::uint32_t kMagic = 0x504E4B54u;  // "TKNP"
inline constexpr unsigned kMaxBatch = 64;             // inputs in one INPUT packet
inline constexpr unsigned kMaxHashes = 8;             // state hashes in one INPUT packet
inline constexpr unsigned kTagBytes = 8;              // SipHash-2-4 tag of a keyed session
inline constexpr unsigned kMaxDelay = 15;             // input delay frames
inline constexpr std::uint8_t kNoDelay = 0xFF;        // "no pick yet" / "auto"
inline constexpr std::size_t kMaxPacket = 600;        // every packet we build fits (the largest INPUT is 522 bytes)

// One player's pad for one frame: buttons active-high in the pad's bit order (bit 0 Select, 3 Start, 4 Up, 5 Right,
// 6 Down, 7 Left, 8 L2, 9 R2, 10 L1, 11 R1, 12 Triangle, 13 Circle, 14 Cross, 15 Square), axes rx ry lx ly (0x80 centre).
struct PadInput {
    std::uint16_t buttons = 0;
    std::uint8_t axes[4] = {0x80, 0x80, 0x80, 0x80};
    bool operator==(const PadInput &o) const {
        return buttons == o.buttons && axes[0] == o.axes[0] && axes[1] == o.axes[1] && axes[2] == o.axes[2] && axes[3] == o.axes[3];
    }
};

enum : std::uint8_t { kHello = 1, kInput = 2, kBye = 3, kPing = 4, kReject = 5, kBarrier = 6 };
enum : std::uint8_t { kRejectBuild = 1, kRejectSession = 2, kRejectGame = 3, kRejectSettings = 4 };
enum : std::uint8_t { kByeQuit = 0, kByeEnd = 1, kByeDesync = 2, kByeError = 3 };

// Hello::features. Rollback: the sender's player wants it and this PC can do it. A session rolls back when both sides say so and
// is delay-based otherwise, so one player's choice never costs the match.
enum : std::uint32_t { kFeatureRollback = 1 };

struct Header {
    std::uint8_t type = 0, ver = kNetVersion;
    std::uint8_t delay = 0;  // the sender's session delay (informative)
    std::uint8_t slot = 0;   // 0 host (player 1), 1 joiner (player 2)
    std::uint32_t session = 0;
    std::uint32_t nonce = 0;  // the sender's per-process id, never 0
};

struct Hello {
    std::uint64_t build = 0;     // translated code + runtime + protocol: another build is refused
    std::uint64_t game = 0;      // which game (hash of its tag)
    std::uint64_t settings = 0;  // everything both machines must start with: clock rule, card, video mode, driver
    std::uint32_t seed = 0;      // the host's session seed
    std::uint32_t features = 0;  // optional abilities of the sender; a session uses what both have
    std::uint8_t delay_setting = kNoDelay;
};

struct Ping {
    std::uint32_t frame = 0;  // the sender's own inputs are known for frames < this
    std::uint32_t t_us = 0;   // the sender's clock
    std::uint32_t echo_us = 0, hold_us = 0;  // the t_us of the last PING it got, and how long it held it
    std::uint8_t delay = kNoDelay;           // the host's delay pick
    std::uint16_t again = 0;                 // rollback: what the sender needs to run a frame again, in 0.01 ms (0: not measured yet)
};

struct WireHash {
    std::uint32_t frame = 0;
    std::uint64_t hash = 0;
};

struct Barrier {
    std::uint32_t id = 0, frame = 0;
    std::uint64_t state = 0, settings = 0;
    std::uint8_t ack = 0;
};

struct Input {
    std::uint32_t ack = 0;    // the sender has our inputs for frames < ack
    std::uint32_t first = 0;  // frame of in[0]
    std::uint8_t count = 0, nhash = 0;
    std::int8_t lead = 0;     // the sender's frame advantage estimate (time sync)
    std::uint8_t delay = kNoDelay;
    std::uint16_t period = 0;  // rollback: how long a frame takes on the sender's PC by itself, in 0.01 ms (0: not measured)
    std::uint32_t epoch = 0;  // ignore late datagrams from an earlier match
    PadInput in[kMaxBatch];
    WireHash hashes[kMaxHashes];
};

struct Desync {
    std::uint32_t frame = 0;
    std::uint64_t local = 0, remote = 0;
};

struct Packet {
    Header h;
    Hello hello;
    Ping ping;
    Input input;
    Barrier barrier;
    std::uint8_t reason = 0;  // BYE and REJECT
    Desync desync;
};

enum class Parse {
    ok,
    too_short,      // not even a header, or a body cut off
    bad_magic,
    bad_tag,        // keyed session: the tag is missing or wrong
    other_version,  // header valid (and the tag, when keyed), body not read
    bad_type,
    bad_field,      // a count, slot, delay or nonce out of range
};
const char *parse_name(Parse p);

// key: 16 bytes for a keyed session, else nullptr. Never reads past p + n, never writes outside `out`.
Parse parse(const std::uint8_t *p, std::size_t n, const std::uint8_t *key, Packet &out);

// Each returns the packet's size (tag included when keyed); `out` must hold kMaxPacket bytes.
std::size_t build_hello(std::uint8_t *out, const Header &h, const Hello &x, const std::uint8_t *key);
std::size_t build_ping(std::uint8_t *out, const Header &h, const Ping &x, const std::uint8_t *key);
std::size_t build_barrier(std::uint8_t *out, const Header &h, const Barrier &x, const std::uint8_t *key);
std::size_t build_input(std::uint8_t *out, const Header &h, const Input &x, const std::uint8_t *key);
std::size_t build_reason(std::uint8_t *out, const Header &h, std::uint8_t reason, const std::uint8_t *key,
                         const Desync &desync = {});  // BYE, REJECT

std::uint64_t siphash24(const std::uint8_t key[16], const std::uint8_t *in, std::size_t len);
void derive_key(const char *secret, std::size_t len, std::uint8_t out[16]);
// FNV-1a, for ids made of text and for fingerprints (not for the state hash).
std::uint64_t fnv1a(const void *data, std::size_t bytes, std::uint64_t h = 0xCBF29CE484222325ull);

}
