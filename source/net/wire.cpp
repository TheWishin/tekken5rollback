// SPDX-License-Identifier: GPL-3.0-or-later
// See wire.hpp. Fields are copied one by one: no packed structs, no reads past the end.
#include "wire.hpp"

#include <bit>
#include <cstring>

namespace net {

static_assert(std::endian::native == std::endian::little, "the wire format is little-endian and written by memcpy");

namespace {

constexpr std::size_t kHeaderBytes = 16, kPadBytes = 6, kHashBytes = 12;

struct Reader {
    const std::uint8_t *p;
    std::size_t left;
    bool ok = true;
    template <class T>
    T get() {
        T v{};
        if (left < sizeof v) {
            ok = false;
            left = 0;
            return v;
        }
        std::memcpy(&v, p, sizeof v);
        p += sizeof v, left -= sizeof v;
        return v;
    }
};

struct Writer {
    std::uint8_t *p;
    std::size_t n = 0;
    template <class T>
    void put(T v) {
        std::memcpy(p + n, &v, sizeof v);
        n += sizeof v;
    }
};

Writer begin(std::uint8_t *out, const Header &h) {
    Writer w{out};
    w.put<std::uint32_t>(kMagic);
    w.put(h.type), w.put(h.ver), w.put(h.delay), w.put(h.slot);
    w.put(h.session), w.put(h.nonce);
    return w;
}

std::size_t finish(Writer &w, const std::uint8_t *key) {
    if (key) w.put<std::uint64_t>(siphash24(key, w.p, w.n));
    return w.n;
}

bool delay_ok(std::uint8_t d) { return d == kNoDelay || d <= kMaxDelay; }

std::uint64_t rotl(std::uint64_t x, int b) { return (x << b) | (x >> (64 - b)); }

}

const char *parse_name(Parse p) {
    switch (p) {
    case Parse::ok: return "ok";
    case Parse::too_short: return "too short";
    case Parse::bad_magic: return "not a netplay packet";
    case Parse::bad_tag: return "wrong authentication tag";
    case Parse::other_version: return "another protocol version";
    case Parse::bad_type: return "unknown packet type";
    case Parse::bad_field: return "a field out of range";
    }
    return "?";
}

Parse parse(const std::uint8_t *p, std::size_t n, const std::uint8_t *key, Packet &out) {
    if (n < kHeaderBytes) return Parse::too_short;
    Reader r{p, n};
    if (r.get<std::uint32_t>() != kMagic) return Parse::bad_magic;
    if (key) {
        if (n < kHeaderBytes + kTagBytes) return Parse::bad_tag;
        std::uint64_t tag;
        std::memcpy(&tag, p + n - kTagBytes, kTagBytes);
        if (tag != siphash24(key, p, n - kTagBytes)) return Parse::bad_tag;
        r.left -= kTagBytes;
    }
    Header &h = out.h;
    h.type = r.get<std::uint8_t>(), h.ver = r.get<std::uint8_t>(), h.delay = r.get<std::uint8_t>(), h.slot = r.get<std::uint8_t>();
    h.session = r.get<std::uint32_t>(), h.nonce = r.get<std::uint32_t>();
    if (h.ver != kNetVersion) return Parse::other_version;
    if (h.type < kHello || h.type > kBarrier) return Parse::bad_type;
    if (h.slot > 1 || !h.nonce) return Parse::bad_field;
    switch (h.type) {
    case kHello: {
        Hello &x = out.hello;
        x.build = r.get<std::uint64_t>(), x.game = r.get<std::uint64_t>(), x.settings = r.get<std::uint64_t>();
        x.seed = r.get<std::uint32_t>(), x.features = r.get<std::uint32_t>(), x.delay_setting = r.get<std::uint8_t>();
        if (!r.ok) return Parse::too_short;
        if (!delay_ok(x.delay_setting)) return Parse::bad_field;
        break;
    }
    case kPing: {
        Ping &x = out.ping;
        x.frame = r.get<std::uint32_t>(), x.t_us = r.get<std::uint32_t>(), x.echo_us = r.get<std::uint32_t>(), x.hold_us = r.get<std::uint32_t>();
        x.delay = r.get<std::uint8_t>(), x.again = r.get<std::uint16_t>();
        if (!r.ok) return Parse::too_short;
        if (!delay_ok(x.delay)) return Parse::bad_field;
        break;
    }
    case kBarrier: {
        Barrier &x = out.barrier;
        x.id = r.get<std::uint32_t>(), x.frame = r.get<std::uint32_t>();
        x.state = r.get<std::uint64_t>(), x.settings = r.get<std::uint64_t>(), x.ack = r.get<std::uint8_t>();
        if (!r.ok) return Parse::too_short;
        if (!x.id || x.ack > 1) return Parse::bad_field;
        break;
    }
    case kInput: {
        Input &x = out.input;
        x.ack = r.get<std::uint32_t>(), x.first = r.get<std::uint32_t>();
        x.count = r.get<std::uint8_t>(), x.nhash = r.get<std::uint8_t>(), x.lead = r.get<std::int8_t>(), x.delay = r.get<std::uint8_t>();
        x.period = r.get<std::uint16_t>(), x.epoch = r.get<std::uint32_t>();
        if (!r.ok) return Parse::too_short;
        if (x.count > kMaxBatch || x.nhash > kMaxHashes || !delay_ok(x.delay) || x.first > 0xFFFFFFFFu - x.count) return Parse::bad_field;
        if (r.left < x.count * kPadBytes + x.nhash * kHashBytes) return Parse::too_short;
        for (unsigned i = 0; i < x.count; ++i) {
            x.in[i].buttons = r.get<std::uint16_t>();
            for (std::uint8_t &a : x.in[i].axes) a = r.get<std::uint8_t>();
        }
        for (unsigned i = 0; i < x.nhash; ++i) x.hashes[i].frame = r.get<std::uint32_t>(), x.hashes[i].hash = r.get<std::uint64_t>();
        break;
    }
    default:  // BYE, REJECT
        out.reason = r.get<std::uint8_t>();
        if (h.type == kBye && out.reason == kByeDesync) {
            out.desync.frame = r.get<std::uint32_t>();
            out.desync.local = r.get<std::uint64_t>(), out.desync.remote = r.get<std::uint64_t>();
        }
        if (!r.ok) return Parse::too_short;
        break;
    }
    return Parse::ok;
}

std::size_t build_hello(std::uint8_t *out, const Header &h, const Hello &x, const std::uint8_t *key) {
    Writer w = begin(out, h);
    w.put(x.build), w.put(x.game), w.put(x.settings), w.put(x.seed), w.put(x.features), w.put(x.delay_setting);
    return finish(w, key);
}

std::size_t build_ping(std::uint8_t *out, const Header &h, const Ping &x, const std::uint8_t *key) {
    Writer w = begin(out, h);
    w.put(x.frame), w.put(x.t_us), w.put(x.echo_us), w.put(x.hold_us), w.put(x.delay), w.put(x.again);
    return finish(w, key);
}

std::size_t build_barrier(std::uint8_t *out, const Header &h, const Barrier &x, const std::uint8_t *key) {
    Writer w = begin(out, h);
    w.put(x.id), w.put(x.frame), w.put(x.state), w.put(x.settings), w.put(x.ack);
    return finish(w, key);
}

std::size_t build_input(std::uint8_t *out, const Header &h, const Input &x, const std::uint8_t *key) {
    Writer w = begin(out, h);
    const std::uint8_t count = x.count > kMaxBatch ? kMaxBatch : x.count, nhash = x.nhash > kMaxHashes ? kMaxHashes : x.nhash;
    w.put(x.ack), w.put(x.first), w.put(count), w.put(nhash), w.put(x.lead), w.put(x.delay), w.put(x.period), w.put(x.epoch);
    for (unsigned i = 0; i < count; ++i) {
        w.put(x.in[i].buttons);
        for (const std::uint8_t a : x.in[i].axes) w.put(a);
    }
    for (unsigned i = 0; i < nhash; ++i) w.put(x.hashes[i].frame), w.put(x.hashes[i].hash);
    return finish(w, key);
}

std::size_t build_reason(std::uint8_t *out, const Header &h, std::uint8_t reason, const std::uint8_t *key, const Desync &desync) {
    Writer w = begin(out, h);
    w.put(reason);
    if (h.type == kBye && reason == kByeDesync) w.put(desync.frame), w.put(desync.local), w.put(desync.remote);
    return finish(w, key);
}

std::uint64_t siphash24(const std::uint8_t key[16], const std::uint8_t *in, std::size_t len) {
    std::uint64_t k0, k1;
    std::memcpy(&k0, key, 8);
    std::memcpy(&k1, key + 8, 8);
    std::uint64_t v0 = 0x736f6d6570736575ull ^ k0, v1 = 0x646f72616e646f6dull ^ k1, v2 = 0x6c7967656e657261ull ^ k0, v3 = 0x7465646279746573ull ^ k1;
    const auto round = [&] {
        v0 += v1, v1 = rotl(v1, 13), v1 ^= v0, v0 = rotl(v0, 32);
        v2 += v3, v3 = rotl(v3, 16), v3 ^= v2;
        v0 += v3, v3 = rotl(v3, 21), v3 ^= v0;
        v2 += v1, v1 = rotl(v1, 17), v1 ^= v2, v2 = rotl(v2, 32);
    };
    const std::size_t end = len - (len % 8);
    for (std::size_t i = 0; i < end; i += 8) {
        std::uint64_t m;
        std::memcpy(&m, in + i, 8);
        v3 ^= m, round(), round(), v0 ^= m;
    }
    std::uint64_t b = static_cast<std::uint64_t>(len) << 56;
    for (std::size_t i = 0; i < len % 8; ++i) b |= static_cast<std::uint64_t>(in[end + i]) << (8 * i);
    v3 ^= b, round(), round(), v0 ^= b;
    v2 ^= 0xff;
    round(), round(), round(), round();
    return v0 ^ v1 ^ v2 ^ v3;
}

void derive_key(const char *secret, std::size_t len, std::uint8_t out[16]) {
    static const std::uint8_t k1[16] = {'T', 'K', 'N', 'P', '-', 'k', 'e', 'y', '-', 'd', 'e', 'r', 'i', 'v', 'e', '1'};
    static const std::uint8_t k2[16] = {'T', 'K', 'N', 'P', '-', 'k', 'e', 'y', '-', 'd', 'e', 'r', 'i', 'v', 'e', '2'};
    const std::uint64_t a = siphash24(k1, reinterpret_cast<const std::uint8_t *>(secret), len);
    const std::uint64_t b = siphash24(k2, reinterpret_cast<const std::uint8_t *>(secret), len);
    std::memcpy(out, &a, 8);
    std::memcpy(out + 8, &b, 8);
}

std::uint64_t fnv1a(const void *data, std::size_t bytes, std::uint64_t h) {
    const auto *p = static_cast<const std::uint8_t *>(data);
    for (std::size_t i = 0; i < bytes; ++i) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

}
