// SPDX-License-Identifier: GPL-3.0-or-later
// Hostile packets into the packet reader and into two running sessions, for as many seconds as asked (default 60).
//   clang++ -std=c++20 -O1 -g -fsanitize=address,undefined tests/net/fuzz_test.cpp net/session.cpp net/wire.cpp
// The packets are real ones of the session with bits, bytes, lengths and whole numbers changed; with the right key and, unkeyed,
// from the right address, so that they get past the door. An altered game may end the session. It must not crash, write
// beside its memory, or change a pad that has arrived.
#include "../../net/session.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <vector>

using namespace net;

namespace {
std::mt19937 g_rng(12345);
std::uint32_t rnd(std::uint32_t n) { return n ? g_rng() % n : 0; }
const Addr kHost{0x7F000001u, 7400}, kJoin{0x7F000001u, 7401};

std::uint32_t number() {
    static const std::uint32_t odd[] = {0, 1, 15, 16, 255, 256, 511, 512, 513, 1023, 1024, 1025, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF, 0xFFFFFFF0, 0xFFFFFC00};
    return rnd(3) ? odd[rnd(sizeof odd / sizeof *odd)] : g_rng();
}

using Bytes = std::vector<std::uint8_t>;

// `key`: packets are signed again after the change, as an altered game would.
Bytes change(const Bytes &real, const std::uint8_t *key, const Header &like) {
    Bytes b = real;
    if (rnd(4) == 0) {  // well-formed, with hostile numbers
        std::uint8_t buf[kMaxPacket];
        Header h = like;
        std::size_t n = 0;
        switch (rnd(4)) {
        case 0: {
            Input x;
            h.type = kInput;
            x.epoch = static_cast<decltype(x.epoch)>(rnd(3)), x.first = rnd(2) ? rnd(900) : number(), x.ack = rnd(2) ? rnd(900) : number();
            x.count = static_cast<std::uint8_t>(rnd(kMaxBatch + 1)), x.nhash = static_cast<std::uint8_t>(rnd(kMaxHashes + 1));
            x.lead = static_cast<decltype(x.lead)>(g_rng()), x.period = static_cast<decltype(x.period)>(g_rng()), x.delay = static_cast<std::uint8_t>(g_rng());
            for (std::uint32_t i = 0; i < x.nhash; ++i) x.hashes[i] = {number(), g_rng()};
            n = build_input(buf, h, x, key);
            break;
        }
        case 1: {
            Ping x;
            h.type = kPing;
            x.t_us = number(), x.echo_us = number(), x.hold_us = number(), x.frame = number(), x.delay = static_cast<std::uint8_t>(g_rng());
            n = build_ping(buf, h, x, key);
            break;
        }
        case 2: {
            Barrier x;
            h.type = kBarrier;
            x.id = rnd(2) ? rnd(4) : number(), x.frame = number(), x.state = g_rng(), x.settings = g_rng(), x.ack = static_cast<std::uint8_t>(rnd(2));
            n = build_barrier(buf, h, x, key);
            break;
        }
        default: {
            Hello x;
            h.type = kHello;
            x.build = 1, x.game = 2, x.settings = 3, x.delay_setting = static_cast<std::uint8_t>(g_rng()), x.features = g_rng();
            n = build_hello(buf, h, x, key);
        }
        }
        return Bytes(buf, buf + n);
    }
    for (std::uint32_t i = rnd(4) + 1; i-- && !b.empty();) {
        const std::uint32_t at = rnd(static_cast<std::uint32_t>(b.size()));
        switch (rnd(5)) {
        case 0: b[at] ^= static_cast<std::uint8_t>(1u << rnd(8)); break;
        case 1: b[at] = static_cast<std::uint8_t>(g_rng()); break;
        case 2: b.resize(at); break;
        case 3: b.insert(b.end(), rnd(40), static_cast<std::uint8_t>(g_rng())); break;
        default:
            if (at + 4 <= b.size()) {
                const std::uint32_t v = number();
                std::memcpy(&b[at], &v, 4);
            }
        }
    }
    return b;
}
}

int main(int argc, char **argv) {
    const double seconds = argc > 1 ? std::atof(argv[1]) : 60;
    const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
    unsigned long long packets = 0, sessions = 0, ended = 0, parsed = 0, wrong = 0;
    while (std::chrono::steady_clock::now() < until) {
        const bool keyed = sessions % 2;
        ++sessions;
        SessionConfig c;
        c.build = 1, c.game = 2, c.settings = 3, c.features = kFeatureRollback;
        if (keyed) c.key = "fuzz";
        std::vector<Bytes> wire[2];  // to host, to join
        std::unique_ptr<Session> s[2];
        for (int i = 0; i < 2; ++i) {
            SessionConfig m = c;
            m.role = i ? Role::join : Role::host, m.nonce = 0x11u + static_cast<std::uint32_t>(i), m.session = i ? 0 : 0xABCDu;
            m.has_peer = i, m.peer = kHost;
            s[i] = std::make_unique<Session>(m, [&wire, i](const std::uint8_t *d, std::size_t n, const Addr &) { wire[1 - i].emplace_back(d, d + n); }, [](const std::string &) {});
        }
        std::uint64_t now = 1000000;
        for (auto &p : s) p->start(now);
        const auto deliver = [&](bool hostile) {
            for (int i = 0; i < 2; ++i) {
                std::vector<Bytes> in;
                in.swap(wire[i]);
                for (const Bytes &b : in) {
                    const Addr from = i ? kHost : kJoin;
                    s[i]->on_packet(b.data(), b.size(), from, now);
                    for (int k = hostile && i == 0 ? 6 : 0; k--;) {
                        Header h;
                        h.slot = 1, h.nonce = 0x12, h.session = 0xABCD;
                        // Exactly as long as it says, on the heap: reading one byte too many is seen.
                        const Bytes bad = change(b, nullptr, h);
                        const auto copy = std::make_unique<std::uint8_t[]>(bad.size());
                        std::copy(bad.begin(), bad.end(), copy.get());
                        Packet out;
                        parsed += parse(copy.get(), bad.size(), nullptr, out) == Parse::ok;
                        s[0]->on_packet(copy.get(), bad.size(), kJoin, now);
                        ++packets;
                    }
                }
            }
        };
        for (int i = 0; i < 40; ++i) {
            now += 5000;
            deliver(false);
            for (auto &p : s) p->tick(now);
        }
        if (!s[0]->connected() || !s[1]->connected()) return std::printf("FAILED: no connection\n"), 1;
        for (auto &p : s) p->set_input_base(1);
        for (std::uint32_t f = 1; f < 700 && !s[0]->lost() && s[0]->failure().empty(); ++f) {
            now += 16667;
            for (auto &p : s) {
                PadInput pad;
                pad.buttons = static_cast<std::uint16_t>(f * 0x10);
                p->set_local(f, pad, now);
                if (f % 10 == 0) p->push_hash(f, f);
                p->tick(now);
            }
            deliver(f > 5);
            // What the driver asks every frame.
            PadInput pad;
            volatile int known = 0;
            known = static_cast<int>(s[0]->remote_or_predict(f + 3, &pad)) + s[0]->hash_agreement(f);
            if (keyed && (!s[0]->remote(f, &pad) || pad.buttons != static_cast<std::uint16_t>(f * 0x10))) ++wrong, std::printf("keyed: frame %u\n", f);  // unsigned packets change nothing
            if (s[0]->peer_frame() > s[0]->remote_contig() + 512 + kMaxBatch) ++wrong, std::printf("far: frame %u, peer %u, here %u\n", f, s[0]->peer_frame(), s[0]->remote_contig());  // time sync works with this number
        }
        ended += s[0]->lost();
        if (keyed && s[0]->lost()) ++wrong, std::printf("ended: %s\n", s[0]->lost_reason().c_str());
    }
    std::printf("%s: %llu hostile packets (%llu well-formed) into %llu sessions, %llu ended by them, %llu wrong\n", wrong ? "FAILED" : "OK", packets, parsed, sessions, ended, wrong);
    return wrong ? 1 : 0;
}
