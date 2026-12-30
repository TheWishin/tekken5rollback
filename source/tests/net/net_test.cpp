// SPDX-License-Identifier: GPL-3.0-or-later
// Unit tests of the netplay wire format and session (net/wire.cpp, net/session.cpp): no socket, no thread, no clock.
//   parser: round trips, every cut of every packet, random bytes, flipped bits under a key; each buffer ends at a
//           no-access page, so a read past the end stops the test
//   session: two sessions over a link in memory with loss, jitter, reordering and duplicates
// Build and run: devtools/net_test.cmd (or: clang++ -std=c++20 -O1 net/wire.cpp net/session.cpp tests/net/net_test.cpp)
#include "../../net/delay.hpp"
#include "../../net/pace.hpp"
#include "../../net/outcome.hpp"
#include "../../net/session.hpp"
#include "../../net/transport.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/mman.h>
#endif

using namespace net;

namespace {

int g_failed = 0;
unsigned long long g_checks = 0;
#define CHECK(x) \
    do { \
        ++g_checks; \
        if (!(x)) { \
            if (++g_failed <= 20) std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); \
        } \
    } while (0)

// A buffer whose last byte is the last byte before a page nobody may touch.
struct Guarded {
    static constexpr std::size_t kPage = 4096, kSize = 4 * kPage;
    std::uint8_t *base;
    Guarded() {
#ifdef _WIN32
        base = static_cast<std::uint8_t *>(VirtualAlloc(nullptr, kSize + kPage, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        DWORD old;
        if (!base || !VirtualProtect(base + kSize, kPage, PAGE_NOACCESS, &old)) std::abort();
#else
        base = static_cast<std::uint8_t *>(mmap(nullptr, kSize + kPage, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
        if (base == MAP_FAILED || mprotect(base + kSize, kPage, PROT_NONE)) std::abort();
#endif
    }
    ~Guarded() {
#ifdef _WIN32
        VirtualFree(base, 0, MEM_RELEASE);
#else
        munmap(base, kSize + kPage);
#endif
    }
    const std::uint8_t *place(const std::uint8_t *data, std::size_t n) {
        std::uint8_t *p = base + kSize - n;
        if (n) std::memcpy(p, data, n);
        return p;
    }
};

std::mt19937_64 g_rng(20261229);
std::uint64_t rnd() { return g_rng(); }
std::uint32_t rnd(std::uint32_t below) { return static_cast<std::uint32_t>(rnd() % below); }

Header random_header(std::uint8_t type) {
    Header h;
    h.type = type, h.delay = static_cast<std::uint8_t>(rnd(16)), h.slot = static_cast<std::uint8_t>(rnd(2));
    h.session = static_cast<std::uint32_t>(rnd()), h.nonce = static_cast<std::uint32_t>(rnd()) | 1u;
    return h;
}

std::uint8_t random_delay() { return rnd(4) ? static_cast<std::uint8_t>(rnd(kMaxDelay + 1)) : kNoDelay; }

PadInput random_pad() {
    PadInput p;
    p.buttons = static_cast<std::uint16_t>(rnd());
    for (std::uint8_t &a : p.axes) a = static_cast<std::uint8_t>(rnd());
    return p;
}

// One valid packet of a random kind; `k` gets what was put in.
std::size_t random_packet(std::uint8_t *out, Packet &k, const std::uint8_t *key) {
    const std::uint8_t type = static_cast<std::uint8_t>(1 + rnd(kBarrier));
    k = Packet{};
    k.h = random_header(type);
    switch (type) {
    case kHello:
        k.hello.build = rnd(), k.hello.game = rnd(), k.hello.settings = rnd(), k.hello.seed = static_cast<std::uint32_t>(rnd());
        k.hello.features = static_cast<std::uint32_t>(rnd()), k.hello.delay_setting = random_delay();
        return build_hello(out, k.h, k.hello, key);
    case kPing:
        k.ping.frame = static_cast<std::uint32_t>(rnd()), k.ping.t_us = static_cast<std::uint32_t>(rnd()), k.ping.echo_us = static_cast<std::uint32_t>(rnd());
        k.ping.hold_us = static_cast<std::uint32_t>(rnd()), k.ping.delay = random_delay(), k.ping.again = static_cast<std::uint16_t>(rnd());
        return build_ping(out, k.h, k.ping, key);
    case kBarrier:
        k.barrier.id = static_cast<std::uint32_t>(rnd()) | 1u;
        k.barrier.frame = static_cast<std::uint32_t>(rnd());
        k.barrier.state = rnd(), k.barrier.settings = rnd(), k.barrier.ack = static_cast<std::uint8_t>(rnd(2));
        return build_barrier(out, k.h, k.barrier, key);
    case kInput:
        k.input.epoch = static_cast<std::uint32_t>(rnd());
        k.input.ack = static_cast<std::uint32_t>(rnd()), k.input.first = static_cast<std::uint32_t>(rnd() % 0xFFFFFF00u);
        k.input.count = static_cast<std::uint8_t>(rnd(kMaxBatch + 1)), k.input.nhash = static_cast<std::uint8_t>(rnd(kMaxHashes + 1));
        k.input.lead = static_cast<std::int8_t>(rnd()), k.input.delay = random_delay(), k.input.period = static_cast<std::uint16_t>(rnd());
        for (unsigned i = 0; i < k.input.count; ++i) k.input.in[i] = random_pad();
        for (unsigned i = 0; i < k.input.nhash; ++i) k.input.hashes[i] = {static_cast<std::uint32_t>(rnd()), rnd()};
        return build_input(out, k.h, k.input, key);
    default:
        k.reason = static_cast<std::uint8_t>(rnd());
        if (type == kBye && rnd(2)) {
            k.reason = kByeDesync;
            k.desync.frame = static_cast<std::uint32_t>(rnd()) | 1u;
            k.desync.local = rnd(), k.desync.remote = rnd();
        }
        return build_reason(out, k.h, k.reason, key, k.desync);
    }
}

bool same(const Packet &a, const Packet &b) {
    if (a.h.type != b.h.type || a.h.ver != b.h.ver || a.h.delay != b.h.delay || a.h.slot != b.h.slot || a.h.session != b.h.session || a.h.nonce != b.h.nonce) return false;
    switch (a.h.type) {
    case kHello:
        return a.hello.build == b.hello.build && a.hello.game == b.hello.game && a.hello.settings == b.hello.settings && a.hello.seed == b.hello.seed &&
               a.hello.features == b.hello.features && a.hello.delay_setting == b.hello.delay_setting;
    case kPing:
        return a.ping.frame == b.ping.frame && a.ping.t_us == b.ping.t_us && a.ping.echo_us == b.ping.echo_us && a.ping.hold_us == b.ping.hold_us && a.ping.delay == b.ping.delay && a.ping.again == b.ping.again;
    case kBarrier:
        return a.barrier.id == b.barrier.id && a.barrier.frame == b.barrier.frame && a.barrier.state == b.barrier.state &&
               a.barrier.settings == b.barrier.settings && a.barrier.ack == b.barrier.ack;
    case kInput: {
        if (a.input.epoch != b.input.epoch) return false;
        if (a.input.ack != b.input.ack || a.input.first != b.input.first || a.input.count != b.input.count || a.input.nhash != b.input.nhash || a.input.lead != b.input.lead ||
            a.input.delay != b.input.delay || a.input.period != b.input.period)
            return false;
        for (unsigned i = 0; i < a.input.count; ++i)
            if (!(a.input.in[i] == b.input.in[i])) return false;
        for (unsigned i = 0; i < a.input.nhash; ++i)
            if (a.input.hashes[i].frame != b.input.hashes[i].frame || a.input.hashes[i].hash != b.input.hashes[i].hash) return false;
        return true;
    }
    default:
        return a.reason == b.reason && a.desync.frame == b.desync.frame && a.desync.local == b.desync.local &&
               a.desync.remote == b.desync.remote;
    }
}

void test_parser() {
    Guarded g;
    std::uint8_t key[16];
    derive_key("match secret", 12, key);
    std::uint8_t buf[kMaxPacket + 64];
    unsigned long long cuts = 0, flips = 0, randoms = 0, accepted_random = 0;
    for (int round = 0; round < 6000; ++round) {
        const std::uint8_t *k = round & 1 ? key : nullptr;
        Packet in, out;
        const std::size_t n = random_packet(buf, in, k);
        CHECK(n <= kMaxPacket);
        // round trip
        CHECK(parse(g.place(buf, n), n, k, out) == Parse::ok && same(in, out));
        // a keyed packet is not accepted without the key's tag check passing; an unkeyed one never under a key
        if (!k) CHECK(parse(g.place(buf, n), n, key, out) == Parse::bad_tag);
        // every cut: never accepted
        for (std::size_t cut = 0; cut < n; ++cut) {
            const Parse r = parse(g.place(buf, cut), cut, k, out);
            CHECK(r != Parse::ok);
            if (!k && cut >= 16) CHECK(r == Parse::too_short);
            ++cuts;
        }
        // bytes after the packet are ignored without a key, refused with one
        buf[n] = static_cast<std::uint8_t>(rnd());
        CHECK((parse(g.place(buf, n + 1), n + 1, k, out) == Parse::ok) == !k);
        // one flipped bit under a key: always refused
        if (k)
            for (int i = 0; i < 24; ++i) {
                const std::size_t bit = rnd(static_cast<std::uint32_t>(n * 8));
                buf[bit / 8] ^= static_cast<std::uint8_t>(1u << (bit % 8));
                CHECK(parse(g.place(buf, n), n, k, out) != Parse::ok);
                buf[bit / 8] ^= static_cast<std::uint8_t>(1u << (bit % 8));
                ++flips;
            }
        // without a key a flipped bit is either refused or parsed inside the limits
        else
            for (int i = 0; i < 24; ++i) {
                const std::size_t bit = rnd(static_cast<std::uint32_t>(n * 8));
                buf[bit / 8] ^= static_cast<std::uint8_t>(1u << (bit % 8));
                if (parse(g.place(buf, n), n, nullptr, out) == Parse::ok) {
                    CHECK(out.h.slot <= 1 && out.h.nonce != 0 && out.h.type >= kHello && out.h.type <= kBarrier);
                    if (out.h.type == kInput) CHECK(out.input.count <= kMaxBatch && out.input.nhash <= kMaxHashes);
                }
                buf[bit / 8] ^= static_cast<std::uint8_t>(1u << (bit % 8));
                ++flips;
            }
    }
    // random bytes of every length, with and without a plausible start
    std::vector<std::uint8_t> junk(700);
    for (int round = 0; round < 400000; ++round) {
        const std::size_t n = rnd(700);
        for (std::size_t i = 0; i < n; ++i) junk[i] = static_cast<std::uint8_t>(rnd());
        const int shape = static_cast<int>(rnd(4));
        if (shape >= 1 && n >= 4) std::memcpy(junk.data(), &kMagic, 4);
        if (shape >= 2 && n >= 8) junk[4] = static_cast<std::uint8_t>(1 + rnd(kBarrier)), junk[5] = kNetVersion, junk[7] = static_cast<std::uint8_t>(rnd(2));
        if (shape == 3 && n >= 28 && junk[4] == kInput) junk[24] = static_cast<std::uint8_t>(rnd(80)), junk[25] = static_cast<std::uint8_t>(rnd(10));
        Packet out;
        const Parse r = parse(g.place(junk.data(), n), n, round % 5 == 0 ? key : nullptr, out);
        ++randoms;
        if (r == Parse::ok) {
            ++accepted_random;
            CHECK(shape >= 1 && n >= 17 && out.h.ver == kNetVersion && out.h.slot <= 1 && out.h.nonce != 0);
            if (out.h.type == kInput) CHECK(out.input.count <= kMaxBatch && out.input.nhash <= kMaxHashes && n >= 32u + out.input.count * 6u + out.input.nhash * 12u);
        }
        if (round % 5 == 0) CHECK(r != Parse::ok);  // 2^-64 for a random tag
    }
    std::printf("parser: 6000 packets round trip, %llu cuts, %llu flipped bits, %llu random packets (%llu well-formed by chance)\n", cuts, flips, randoms, accepted_random);
}

void test_packet_limits() {
    Guarded g;
    std::uint8_t buf[kMaxPacket];
    Packet out;
    Header h;
    h.type = kInput;
    h.nonce = 1;
    Input input;
    input.count = kMaxBatch;
    input.nhash = kMaxHashes;
    input.first = UINT32_MAX - kMaxBatch;
    auto n = build_input(buf, h, input, nullptr);
    CHECK(n <= kMaxPacket && parse(g.place(buf, n), n, nullptr, out) == Parse::ok);
    CHECK(out.input.count == kMaxBatch && out.input.nhash == kMaxHashes && out.input.first == input.first);
    for (std::size_t cut = 0; cut < n; ++cut)
        CHECK(parse(g.place(buf, cut), cut, nullptr, out) == Parse::too_short);
    ++input.first;
    n = build_input(buf, h, input, nullptr);
    CHECK(parse(g.place(buf, n), n, nullptr, out) == Parse::bad_field);
    h.type = kBarrier;
    for (const Barrier &b : {Barrier{}, Barrier{1, 30, 5, 6, 2}}) {
        n = build_barrier(buf, h, b, nullptr);
        CHECK(parse(g.place(buf, n), n, nullptr, out) == Parse::bad_field);
    }
}

// ---- two sessions over a link in memory ----

struct Link {
    struct Item {
        std::uint64_t due;
        int to;  // 0 host, 1 join
        std::vector<std::uint8_t> bytes;
        Addr from;
    };
    std::multimap<std::uint64_t, Item> queue;
    double loss = 0;
    std::uint64_t delay_us = 0, jitter_us = 0;
    double duplicate = 0;
    std::uint64_t now = 1000;
    bool cut[2] = {false, false};  // nothing from this side leaves any more
    unsigned long long sent = 0, lost = 0;
    void send(int from_side, const std::uint8_t *data, std::size_t n, const Addr &from) {
        ++sent;
        if (cut[from_side] || static_cast<double>(rnd(1000000)) < loss * 1e6) {
            ++lost;
            return;
        }
        const int copies = static_cast<double>(rnd(1000000)) < duplicate * 1e6 ? 2 : 1;
        for (int c = 0; c < copies; ++c) {
            const std::uint64_t due = now + delay_us + (jitter_us ? rnd(static_cast<std::uint32_t>(jitter_us)) : 0);
            queue.emplace(due, Item{due, 1 - from_side, {data, data + n}, from});
        }
    }
};

const Addr kHostAddr{0x7F000001u, 7400}, kJoinAddr{0x7F000001u, 7401};

struct Pair {
    Link link;
    Session *s[2];
    std::vector<std::string> log[2];
    Pair(SessionConfig host, SessionConfig join) {
        host.role = Role::host, host.nonce = 0x1111, host.session = 0xABCD0001u;
        join.role = Role::join, join.nonce = 0x2222, join.has_peer = true, join.peer = kHostAddr;
        s[0] = new Session(host, [this](const std::uint8_t *d, std::size_t n, const Addr &) { link.send(0, d, n, kHostAddr); }, [this](const std::string &t) { log[0].push_back(t); });
        s[1] = new Session(join, [this](const std::uint8_t *d, std::size_t n, const Addr &) { link.send(1, d, n, kJoinAddr); }, [this](const std::string &t) { log[1].push_back(t); });
        s[0]->start(link.now), s[1]->start(link.now);
    }
    ~Pair() { delete s[0], delete s[1]; }
    // Moves time on by `us` in steps of 1 ms: deliveries, then both ticks every 5 ms.
    void run(std::uint64_t us) {
        for (const std::uint64_t end = link.now + us; link.now < end;) {
            link.now += 1000;
            while (!link.queue.empty() && link.queue.begin()->first <= link.now) {
                const Link::Item item = std::move(link.queue.begin()->second);
                link.queue.erase(link.queue.begin());
                s[item.to]->on_packet(item.bytes.data(), item.bytes.size(), item.from, link.now);
            }
            if (link.now / 1000 % 5 == 0) s[0]->tick(link.now), s[1]->tick(link.now);
        }
    }
};

SessionConfig base_config() {
    SessionConfig c;
    c.build = 0xB111D, c.game = 0x6A3E, c.settings = 0x5E77;
    c.timeout_s = 5, c.connect_timeout_s = 10;
    return c;
}

// A whole lockstep exchange over a bad link: every input arrives, in order, unchanged; equal hashes agree.
void test_exchange(double loss, std::uint64_t delay_us, std::uint64_t jitter_us, const char *key, std::uint32_t frames) {
    SessionConfig c = base_config();
    if (key) c.key = key;
    Pair p(c, c);
    p.link.loss = loss, p.link.delay_us = delay_us, p.link.jitter_us = jitter_us, p.link.duplicate = 0.02;
    p.run(3000000);
    CHECK(p.s[0]->connected() && p.s[1]->connected());
    CHECK(p.s[1]->seed() == p.s[0]->seed() && p.s[1]->session_id() == p.s[0]->session_id());
    p.s[0]->decide_delay(3, p.link.now);
    p.run(2000000);
    CHECK(p.s[1]->delay() == 3);
    if (delay_us + jitter_us > 0) {
        const int rtt = p.s[0]->rtt_ms();
        CHECK(rtt >= static_cast<int>(2 * delay_us / 1000) - 1 && rtt <= static_cast<int>((2 * delay_us + 2 * jitter_us) / 1000) + 12);
    }
    const std::uint32_t base = 4;
    p.s[0]->set_input_base(base), p.s[1]->set_input_base(base);
    std::vector<PadInput> in[2];
    in[0].resize(frames + 8), in[1].resize(frames + 8);
    std::uint32_t frame[2] = {1, 1};  // the frame each side runs next
    std::uint32_t contig_before[2] = {0, 0};
    unsigned long long stalls = 0;
    for (int step = 0; step < 4000000 && (frame[0] <= frames || frame[1] <= frames); ++step) {
        for (int side = 0; side < 2; ++side) {
            const std::uint32_t f = frame[side];
            if (f > frames) continue;
            if (p.s[side]->local_max() <= f + 3) {  // this frame's sample, 3 frames ahead
                in[side][f + 3] = random_pad();
                p.s[side]->set_local(f + 3, in[side][f + 3], p.link.now);
            }
            if (p.s[side]->remote_contig() <= f) {
                ++stalls;
                if (step % 15 == 0) p.s[side]->send_inputs(p.link.now);
                continue;
            }
            PadInput mine, theirs;
            CHECK(p.s[side]->local(f, &mine) && p.s[side]->remote(f, &theirs));
            if (f >= base) CHECK(mine == in[side][f] && theirs == in[1 - side][f]);
            else CHECK(mine == PadInput{} && theirs == PadInput{});
            if (f % 10 == 0) p.s[side]->push_hash(f, 0x1234567800000000ull + f);
            CHECK(p.s[side]->remote_contig() >= contig_before[side] && p.s[side]->peer_ack() <= p.s[side]->local_max());
            contig_before[side] = p.s[side]->remote_contig();
            ++frame[side];
        }
        p.run(1000);
        if (p.s[0]->lost() || p.s[1]->lost()) break;
    }
    CHECK(frame[0] == frames + 1 && frame[1] == frames + 1);
    CHECK(!p.s[0]->lost() && !p.s[1]->lost());
    // the end: the last hash and the last inputs still get through
    for (int i = 0; i < 400; ++i) {
        p.s[0]->send_inputs(p.link.now), p.s[1]->send_inputs(p.link.now);
        p.run(15000);
    }
    const std::uint32_t last = frames - frames % 10;
    CHECK(p.s[0]->hash_agreement(last) == 1 && p.s[1]->hash_agreement(last) == 1);
    CHECK(p.s[0]->hash_mismatches() == 0 && p.s[1]->hash_mismatches() == 0 && p.s[0]->hashes_compared() > frames / 10 * 8 / 10);
    CHECK(p.s[0]->peer_ack() == p.s[0]->local_max() && p.s[1]->peer_ack() == p.s[1]->local_max());
    // planned goodbye: the peer is not "lost", its inputs stay
    p.s[0]->bye(kByeEnd);
    p.link.loss = 0;
    p.s[0]->bye(kByeEnd);
    p.run(500000);
    CHECK(p.s[1]->peer_ended() && !p.s[1]->lost());
    std::printf("exchange: loss %.0f %%, one way %llu ms + %llu ms jitter%s: %u frames, %llu packets (%llu lost), %llu resends, %llu waits, %u hashes compared\n", loss * 100,
                static_cast<unsigned long long>(delay_us / 1000), static_cast<unsigned long long>(jitter_us / 1000), key ? ", keyed" : "", frames, p.link.sent, p.link.lost,
                static_cast<unsigned long long>(p.s[0]->stats().resends + p.s[1]->stats().resends), stalls, p.s[0]->hashes_compared());
}

// The pace of a lockstep match: both sides run against a 59.94 Hz clock, half a frame out of phase, and a frame runs
// only when the opponent's pad for it is here. Returns the milliseconds a frame took on the host's side.
double lockstep_pace_ms(std::uint64_t one_way_us, std::uint64_t jitter_us, double loss, int delay, std::uint32_t frames) {
    SessionConfig c = base_config();
    Pair p(c, c);
    p.link.delay_us = one_way_us, p.link.jitter_us = jitter_us, p.link.loss = loss;
    p.run(3000000);
    CHECK(p.s[0]->connected() && p.s[1]->connected());
    p.s[0]->decide_delay(delay, p.link.now);
    p.run(2000000);
    CHECK(p.s[1]->delay() == delay);
    const std::uint32_t base = 1 + static_cast<std::uint32_t>(delay), warm = 120;
    p.s[0]->set_input_base(base), p.s[1]->set_input_base(base);
    const std::uint64_t period = 16683;
    std::uint32_t frame[2] = {1, 1};
    std::uint64_t due[2] = {p.link.now, p.link.now + period / 2}, resend[2] = {0, 0}, t_warm = 0, t_end = 0;
    for (int step = 0; step < 60000000 && (frame[0] <= frames || frame[1] <= frames); ++step) {
        for (int side = 0; side < 2; ++side) {
            const std::uint32_t f = frame[side];
            if (f > frames || p.link.now < due[side]) continue;
            const std::uint32_t ahead = f + static_cast<std::uint32_t>(delay);
            if (p.s[side]->local_max() <= ahead) p.s[side]->set_local(ahead, random_pad(), p.link.now);  // this frame's pad
            if (p.s[side]->remote_contig() <= f) {  // waits for the line, as net::lockstep::vblank does
                if (p.link.now >= resend[side]) p.s[side]->send_inputs(p.link.now), resend[side] = p.link.now + 15000;
                continue;
            }
            ++frame[side];
            if (p.link.now - due[side] > 50000) due[side] = p.link.now;  // player/main.cpp Pacer
            due[side] += period;
            if (side == 0 && f == warm) t_warm = p.link.now;
            if (side == 0 && f == frames) t_end = p.link.now;
        }
        p.run(1000);
        if (p.s[0]->lost() || p.s[1]->lost()) break;
    }
    CHECK(frame[0] == frames + 1 && frame[1] == frames + 1 && t_end > t_warm);
    return static_cast<double>(t_end - t_warm) / 1000.0 / (frames - warm);
}

void test_rollback_delay() {
    CHECK(rollback_delay(0, -1, -1) == 1 && rollback_delay(60, -1, -1) == 1 && rollback_delay(61, -1, -1) == 2 && rollback_delay(150, -1, -1) == 2);
    CHECK(rollback_delay(-1, -1, -1) == 2);                                       // no measurement: the careful one
    CHECK(rollback_delay(150, 0, 0) == 0 && rollback_delay(150, 0, -1) == 2);      // less than automatic needs both
    CHECK(rollback_delay(20, 4, 0) == 4 && rollback_delay(20, 0, 4) == 4 && rollback_delay(20, 99, -1) == 4 && rollback_delay(20, -1, 15) == 4 && rollback_delay(20, -1, 15, 30.0) == 4);
    CHECK(rollback_delay(60, -1, -1, 7.0) == 1 && rollback_delay(150, -1, -1, 7.0) == 2);  // a PC that keeps up
    CHECK(rollback_delay(60, -1, -1, 13.0) == 2 && rollback_delay(150, -1, -1, 12.0) == 4 && rollback_delay(60, 0, 0, 30.0) == 0);
    CHECK(rollback_delay(0, -1, -1, 50.0) == 1 && rollback_delay(60, -1, -1, 50.0) == 3);  // no more than the line has frames
    for (int rtt = 0; rtt < 400; ++rtt)
        for (double again = 0; again < 40; again += 0.5) {
            const int d = rollback_delay(rtt, -1, -1, again);
            CHECK(d >= 1 && d <= 4 && rollback_delay(rtt + 1, -1, -1, again) >= d && rollback_delay(rtt, -1, -1, again + 0.5) >= d);
        }
}

// Two sides in rollback, each with its own clock, start and speed. Returns what the last 10 seconds were like.
struct PaceRun {
    double worst_lead = 0;                      // frames one side was ahead of the other
    unsigned stalls = 0, pauses[2] = {0, 0};
    double gave_ms[2] = {0, 0}, period_ms = 0;
};
PaceRun pace_run(double one_way_ms, double jitter_ms, double loss, double late_ms, double busy_b_ms, bool sync, double stutter = 0) {
    constexpr int kDelay = 2, kWindow = 8;
    struct Side {
        double due = 0, busy = 7;
        int frame = 0, peer = 0, peer_lead = 0, lead = 0;
        double peer_busy = 0, period = Pace::kFrameMs, at = 0, took = 0, stall = 0, extra = 0;
        Pace pace;
    } side[2];
    struct Mail {
        double at;
        int to, frame, lead;
        double busy;
    };
    std::vector<Mail> mail;
    side[1].due = late_ms, side[1].busy = busy_b_ms;
    PaceRun out;
    const double end = 40000, steady = 30000;
    int first = 0;
    unsigned pauses0[2] = {0, 0};
    double gave0[2] = {0, 0};
    for (double t = 0; t < end; t += 0.25) {
        for (auto &m : mail)
            if (m.at >= 0 && m.at <= t) {
                Side &s = side[m.to];
                if (m.frame > s.peer) s.peer = m.frame, s.peer_lead = m.lead, s.peer_busy = m.busy;
                m.at = -1;
            }
        std::erase_if(mail, [](const Mail &m) { return m.at < 0; });
        for (int i = 0; i < 2; ++i) {
            Side &s = side[i];
            if (t < s.due) continue;
            if (s.frame - s.peer >= kWindow + kDelay) {  // the end of the prediction window
                if (t >= steady) ++out.stalls;
                s.stall += 0.25;
                continue;
            }
            // As RollbackDriver::read_pad measures it.
            const double wall = t - s.at - s.stall;
            if (s.frame) s.period += (wall - std::min(s.extra, std::max(0., wall - s.took)) - s.period) / 32;
            s.at = t, s.stall = 0;
            s.lead = s.frame - (s.peer - 1 - kDelay);
            if (s.peer > kDelay) s.pace.sample(static_cast<std::uint32_t>(s.frame), s.lead, s.peer_lead);
            const double next = sync ? s.pace.next_ms(static_cast<std::uint32_t>(s.frame), static_cast<int>(2 * one_way_ms), s.peer_busy) : Pace::kFrameMs;
            if (rnd(1000) >= loss * 1000)
                mail.push_back({t + one_way_ms + jitter_ms * (static_cast<double>(rnd(200)) / 100 - 1), 1 - i, s.frame + kDelay + 1, s.lead, s.period});
            ++s.frame;
            s.due = std::max(t - s.due > 50 ? t : s.due, t - 50) + next;
            const double took = rnd(1000) < stutter * 1000 ? 120 : s.busy;
            s.took = took, s.extra = next - Pace::kFrameMs;
            s.due = std::max(s.due, t + took);
        }
        if (t < steady) first = side[0].frame, pauses0[0] = side[0].pace.pauses(), pauses0[1] = side[1].pace.pauses(), gave0[0] = side[0].pace.gave_ms(), gave0[1] = side[1].pace.gave_ms();
        else out.worst_lead = std::max(out.worst_lead, std::abs(static_cast<double>(side[0].frame - side[1].frame)));
    }
    for (int i = 0; i < 2; ++i) out.pauses[i] = side[i].pace.pauses() - pauses0[i], out.gave_ms[i] = side[i].pace.gave_ms() - gave0[i];
    out.period_ms = (end - steady) / (side[0].frame - first);
    return out;
}

void test_pace() {
    Pace p;
    CHECK(p.next_ms(0, 50, 0) == Pace::kFrameMs && p.next_ms(1, 50, 17.0) == Pace::kFrameMs && p.next_ms(1, 50, 25.0) == 25.0);
    for (const double one_way : {0., 30., 50., 75., 125.}) {
        // One side begins 90 ms later: a pause or two at the start, then full speed side by side.
        const PaceRun even = pace_run(one_way, 5, 0.03, 90, 7, true);
        std::printf("pace: one way %3.0f ms, 90 ms later: lead %.0f, stalls %u, %.2f ms a frame, gave way %.0f / %.0f ms in 10 s, %u / %u pauses\n", one_way, even.worst_lead,
                    even.stalls, even.period_ms, even.gave_ms[0], even.gave_ms[1], even.pauses[0], even.pauses[1]);
        CHECK(even.worst_lead <= 2 && even.stalls == 0 && even.period_ms < Pace::kFrameMs * 1.01 && even.pauses[0] + even.pauses[1] == 0);
        // One PC manages 40 frames a second: the other goes along instead of standing at the window all the time.
        const PaceRun slow = pace_run(one_way, 5, 0.03, 0, 25, true);
        std::printf("pace: one way %3.0f ms, peer 40 fps: lead %.0f, stalls %u, %.2f ms a frame, %u / %u pauses\n", one_way, slow.worst_lead, slow.stalls, slow.period_ms, slow.pauses[0],
                    slow.pauses[1]);
        CHECK(slow.worst_lead <= 3 && slow.stalls == 0 && slow.period_ms < 25.6);
    }
    // Both PCs stutter (4 % of the frames take 120 ms): the two must not wait for each other on top of it.
    // The mean of eight runs: where the hiccups fall moves a single run of 10 s by more than the difference looked for.
    PaceRun rough, free;
    for (int run = 0; run < 8; ++run) {
        const PaceRun a = pace_run(50, 5, 0.03, 0, 7, true, 0.04), b = pace_run(50, 5, 0.03, 0, 7, false, 0.04);
        rough.period_ms += a.period_ms / 8, rough.stalls += a.stalls, free.period_ms += b.period_ms / 8, free.stalls += b.stalls;
    }
    std::printf("pace: both stutter: %.2f ms a frame, %u ms of 10 s at the window; without time sync %.2f ms, %u ms\n", rough.period_ms, rough.stalls / 32, free.period_ms, free.stalls / 32);
    CHECK(rough.period_ms < free.period_ms * 1.1 && rough.stalls * 4 < free.stalls);
    CHECK(pace_run(50, 5, 0.03, 0, 25, false).stalls > 1000);  // without it: at the window all the time
}

// The input delay of a lockstep match fits the line: full speed at every round trip a beta player can have, also when
// the launcher or a lobby asks for fewer frames; and what "fewer frames than the line needs" costs, in numbers.
void test_lockstep_delay() {
    CHECK(lockstep_delay(-1, -1, -1) == 3 && lockstep_delay(0, -1, -1) == 2 && lockstep_delay(1, -1, -1) == 2);
    CHECK(lockstep_delay(50, -1, -1) == 4 && lockstep_delay(100, -1, -1) == 5 && lockstep_delay(150, -1, -1) == 7);
    CHECK(lockstep_delay(150, 2, -1) == 7 && lockstep_delay(150, -1, 3) == 7 && lockstep_delay(100, 0, 0) == 5);  // never below the line
    CHECK(lockstep_delay(20, 4, -1) == 4 && lockstep_delay(20, -1, 4) == 4 && lockstep_delay(20, 2, 4) == 4);    // a wish for more counts, from either side
    CHECK(lockstep_delay(1000, -1, -1) == static_cast<int>(kMaxDelay) && lockstep_delay(10, 99, -1) == static_cast<int>(kMaxDelay));
    for (int rtt = 0; rtt <= 400; ++rtt)  // more round trip never means less delay
        CHECK(lockstep_delay(rtt + 1, -1, -1) >= lockstep_delay(rtt, -1, -1));
    const std::uint32_t frames = 1500;
    for (const int rtt : {0, 20, 50, 100, 150, 200, 300}) {
        const std::uint64_t one_way = static_cast<std::uint64_t>(rtt) * 500;
        for (const int setting : {-1, 0, 2}) {
            const int delay = lockstep_delay(rtt, setting, -1);
            const double clean = lockstep_pace_ms(one_way, 0, 0.0, delay, frames);
            const double rough = lockstep_pace_ms(one_way, 4000, 0.02, delay, frames);  // 2 % loss, 4 ms jitter
            CHECK(clean < 16.80);  // 59.94 Hz is 16.683 ms
            CHECK(rough < 17.20);  // a lost packet costs a resend now and then, not the pace
            if (setting < 0)
                std::printf("lockstep pace: round trip %3d ms -> delay %d frames (%3.0f ms): %.2f ms a frame, %.2f ms with 2 %% loss\n", rtt, delay,
                            delay * kDelayFrameMs, clean, rough);
        }
    }
    // What the rule prevents: the launcher's or the lobby's 2 frames taken as they are, as before this rule.
    const double slow = lockstep_pace_ms(75000, 0, 0.0, 2, frames);
    CHECK(slow > 30.0);
    std::printf("lockstep pace: round trip 150 ms with 2 frames taken as they are: %.2f ms a frame (%.0f pictures a second)\n", slow, 1000.0 / slow);
}

void test_handshake_refusals() {
    const auto outcome = [](SessionConfig h, SessionConfig j, const char *want_host, const char *want_join) {
        Pair p(h, j);
        p.run(3000000);
        CHECK(p.s[0]->failure() == want_host);
        CHECK(p.s[1]->failure() == want_join);
        CHECK(!p.s[0]->connected() && !p.s[1]->connected());
    };
    SessionConfig a = base_config(), b = base_config();
    b.build = 0xB111E;
    outcome(a, b, "build_mismatch", "build_mismatch");
    b = base_config(), b.game = 0x6A3F;
    outcome(a, b, "game_mismatch", "game_mismatch");
    b = base_config(), b.settings = 0x5E78;
    outcome(a, b, "settings_mismatch", "settings_mismatch");
    // a build id of 0 on one side is not compared (a developer build)
    {
        b = base_config(), b.build = 0;
        Pair p(a, b);
        p.run(1000000);
        CHECK(p.s[0]->connected() && p.s[1]->connected());
    }
    // different keys: nothing parses, nobody connects, the joiner gives up at its connect timeout
    {
        a.key = "one", b = base_config(), b.key = "two";
        Pair p(a, b);
        p.run(12000000);
        CHECK(!p.s[0]->connected() && !p.s[1]->connected() && p.s[1]->failure() == "no_peer");
    }
    // another protocol version at HELLO
    {
        a = base_config();
        Pair p(a, a);
        std::uint8_t buf[kMaxPacket];
        Header h;
        h.type = kHello, h.slot = 1, h.nonce = 0x2222, h.ver = kNetVersion + 1;
        const std::size_t n = build_hello(buf, h, Hello{}, nullptr);
        p.s[0]->on_packet(buf, n, kJoinAddr, p.link.now);
        CHECK(p.s[0]->failure() == "version_mismatch");
    }
    std::printf("handshake: build, game, settings, key and version differences refused\n");
}

// Rollback only when both sides want it; the other three combinations connect all the same and are delay-based.
void test_netcode_choice() {
    for (int wish = 0; wish < 4; ++wish) {
        SessionConfig a = base_config(), b = base_config();
        a.features = wish & 1 ? kFeatureRollback : 0, b.features = wish & 2 ? kFeatureRollback : 0;
        Pair p(a, b);
        p.run(1000000);
        for (auto *s : p.s) {
            CHECK(s->connected() && !s->lost() && s->failure().empty());
            CHECK(((s->features() & kFeatureRollback) != 0) == (wish == 3));
        }
    }
    std::printf("netcode: rollback for both or for none, all four combinations connect\n");
}

void test_endings() {
    SessionConfig c = base_config();
    // silence = peer_timeout after timeout_s
    {
        Pair p(c, c);
        p.run(1000000);
        CHECK(p.s[0]->connected() && p.s[1]->connected());
        p.link.cut[1] = true;  // the joiner's process is gone
        p.run(4500000);
        CHECK(!p.s[0]->lost());
        p.run(1000000);
        CHECK(p.s[0]->lost() && p.s[0]->lost_reason() == "peer_timeout");
    }
    // BYE reasons
    const std::pair<std::uint8_t, const char *> byes[] = {{kByeQuit, "peer_quit"}, {kByeDesync, "peer_desync"}, {kByeError, "peer_error"}};
    for (const auto &[reason, want] : byes) {
        Pair p(c, c);
        p.run(1000000);
        p.s[1]->bye(reason);
        p.run(100000);
        CHECK(p.s[0]->lost() && p.s[0]->lost_reason() == want);
    }
    // a restarted opponent in the middle of a match
    {
        Pair p(c, c);
        p.run(1000000);
        p.s[0]->set_input_base(1), p.s[1]->set_input_base(1);
        p.s[0]->set_local(1, PadInput{}, p.link.now), p.s[1]->set_local(1, PadInput{}, p.link.now);
        p.run(100000);
        std::uint8_t buf[kMaxPacket];
        Header h;
        h.type = kHello, h.slot = 1, h.nonce = 0x3333;
        Hello x;
        x.build = c.build, x.game = c.game, x.settings = c.settings;
        p.s[0]->on_packet(buf, build_hello(buf, h, x, nullptr), kJoinAddr, p.link.now);
        CHECK(p.s[0]->lost() && p.s[0]->lost_reason() == "peer_restarted");
    }
    // a restarted opponent before the match, long after this side began to wait: a new wait, not an old one that is over
    {
        Pair p(c, c);
        p.run(static_cast<std::uint64_t>(c.connect_timeout_s) * 1000000u + 1000000u);
        p.link.cut[1] = true;  // the first game of the opponent is gone
        std::uint8_t buf[kMaxPacket];
        Header h;
        h.type = kHello, h.slot = 1, h.nonce = 0x3333;
        Hello x;
        x.build = c.build, x.game = c.game, x.settings = c.settings;
        p.s[0]->on_packet(buf, build_hello(buf, h, x, nullptr), kJoinAddr, p.link.now);
        p.run(100000);
        CHECK(p.s[0]->failure().empty() && !p.s[0]->lost());
        h.session = 0xABCD0001u;
        p.s[0]->on_packet(buf, build_hello(buf, h, x, nullptr), kJoinAddr, p.link.now);
        CHECK(p.s[0]->connected());
    }
    // a deliberately different state: found and named on both sides, at the right frame, with both hashes
    {
        Pair p(c, c);
        p.link.loss = 0.05, p.link.delay_us = 20000;
        p.run(1500000);
        p.s[0]->set_input_base(1), p.s[1]->set_input_base(1);
        for (std::uint32_t f = 1; f <= 200; ++f) {
            for (int side = 0; side < 2; ++side) {
                p.s[side]->set_local(f, PadInput{}, p.link.now);
                if (f % 30 == 0) p.s[side]->push_hash(f, f == 120 && side == 1 ? 0xBAD : 0x600D + f);
            }
            p.run(16000);
        }
        p.run(500000);
        for (int side = 0; side < 2; ++side) {
            std::uint32_t frame = 0;
            std::uint64_t mine = 0, theirs = 0;
            CHECK(p.s[side]->hash_mismatches() == 1 && p.s[side]->take_mismatch(&frame, &mine, &theirs));
            CHECK(frame == 120 && mine == (side ? 0xBADu : 0x600Du + 120) && theirs == (side ? 0x600Du + 120 : 0xBADu));
            CHECK(p.s[side]->hash_agreement(120) == -1 && p.s[side]->hash_agreement(90) == 1 && p.s[side]->hash_agreement(150) == 1);
            CHECK(!p.s[side]->take_mismatch(&frame, &mine, &theirs));
        }
    }
    std::printf("endings: silence, three goodbyes, a restarted opponent, a state difference at frame 120\n");
}

void test_barriers() {
    SessionConfig c = base_config();
    Pair p(c, c);
    p.run(1000000);
    p.link.delay_us = 65000, p.link.jitter_us = 30000, p.link.loss = 0.05, p.link.duplicate = 0.2;
    constexpr std::uint32_t delay = 6;
    for (std::uint32_t match = 1; match <= 3; ++match) {
        const auto live = match * 5000, first = live + delay;
        const auto sync = [&](std::uint32_t frame) {
            // The first arrival waits longer than the silence timeout. Pings must keep both peers alive.
            const int early = (frame + match) % 2;
            p.s[early]->begin_barrier(frame, frame * 37ull, match, p.link.now);
            p.run(6500000);
            CHECK(!p.s[early]->barrier_done() && !p.s[0]->lost() && !p.s[1]->lost());
            p.link.cut[early] = true;
            p.s[1 - early]->begin_barrier(frame, frame * 37ull, match, p.link.now);
            p.run(500000);
            p.link.cut[early] = false;
            p.run(2000000);
            for (auto *s : p.s) CHECK(s->barrier_done() && !s->lost());
        };
        for (auto *s : p.s) s->set_input_base(first);
        sync(live);
        for (auto *s : p.s) {
            CHECK(s->remote_contig() == first && s->local_max() == first);
            PadInput got;
            for (auto f = live; f < first; ++f) {
                CHECK(s->remote(f, &got) && got == PadInput{});
                CHECK(s->local(f, &got) && got == PadInput{});
            }
        }
        // An old match's delayed packet must not fill a slot in the current input history.
        if (match > 1) {
            Header h;
            h.type = kInput, h.nonce = 0x2222, h.slot = 1, h.session = p.s[0]->session_id();
            Input x;
            x.epoch = match - 1, x.first = first, x.count = 1, x.in[0] = random_pad();
            std::uint8_t buf[kMaxPacket];
            const auto n = build_input(buf, h, x, nullptr);
            p.s[0]->on_packet(buf, n, kJoinAddr, p.link.now);
            CHECK(p.s[0]->remote_contig() == first);
        }
        const PadInput pads[] = {random_pad(), random_pad()};
        for (int i = 0; i < 2; ++i) p.s[i]->set_local(first, pads[i], p.link.now);
        p.run(1500000);
        for (int i = 0; i < 2; ++i) {
            PadInput got;
            CHECK(p.s[i]->remote(first, &got) && got == pads[1 - i]);
            CHECK(p.s[i]->peer_ack() == first + 1);
        }
        sync(first + 1);
    }
    for (int fault = 0; fault < 3; ++fault) {
        Pair q(c, c);
        q.run(1000000);
        q.s[0]->begin_barrier(4000, 123, 1, q.link.now);
        q.s[1]->begin_barrier(fault == 0 ? 4001 : 4000, fault == 1 ? 124 : 123, fault == 2 ? 2 : 1, q.link.now);
        q.run(1000000);
        for (int side = 0; side < 2; ++side) {
            auto *s = q.s[side];
            CHECK(s->lost() && s->lost_reason() == (fault == 2 ? "settings_mismatch" : "desync"));
            if (fault == 1) {
                std::uint32_t frame;
                std::uint64_t local, peer;
                CHECK(s->take_mismatch(&frame, &local, &peer) && frame == 4000 && local == 123u + side && peer == 124u - side);
            }
        }
    }
    Pair idle(c, c);
    idle.run(1000000);
    idle.s[0]->begin_barrier(1, 0, 0, idle.link.now, 1000);
    idle.run(1100000);
    CHECK(idle.s[0]->lost() && idle.s[0]->lost_reason() == "timeout");
    std::printf("barriers: three matches with skew, loss, duplicates and stale inputs, frame/state/settings mismatch, timeout\n");
}

void test_sparse_hashes() {
    const SessionConfig c = base_config();
    for (bool different : {false, true}) {
        Pair p(c, c);
        p.run(1000000);
        for (auto *s : p.s) s->set_input_base(1);
        p.s[0]->push_hash(30, 37);
        p.s[0]->push_hash(60, 67);
        p.s[1]->push_hash(60, different ? 68 : 67);
        p.s[1]->send_inputs(p.link.now);
        p.run(100000);
        CHECK(p.s[0]->hashes_compared() == 1 && p.s[0]->hash_agreement(60) == (different ? -1 : 1));
        CHECK(p.s[0]->hash_mismatches() == unsigned(different));
        p.s[1]->push_hash(30, 37);
        p.s[1]->send_inputs(p.link.now);
        p.run(100000);
        CHECK(p.s[0]->hashes_compared() == 2 && p.s[0]->hash_agreement(30) == 1);
        CHECK(p.s[0]->hash_mismatches() == unsigned(different));
    }
    Pair q(c, c);
    q.run(1000000);
    for (auto *s : q.s) {
        s->set_input_base(1);
        s->push_hash(400, 123);
        s->begin_barrier(400, 123, 42, q.link.now);
    }
    q.run(100000);
    for (auto *s : q.s) {
        CHECK(s->barrier_done() && s->hash_agreement(400) == 1 && s->hashes_compared() == 1);
        s->send_inputs(q.link.now);
    }
    q.run(100000);
    for (auto *s : q.s) CHECK(s->hashes_compared() == 1);
    std::printf("hashes: missing then delayed frame 30, immediate verdict at 60, final barrier alone confirms frame 400 once\n");
}

void test_idle() {
    const SessionConfig c = base_config();
    Pair p(c, c);
    p.run(1000000);
    for (auto *s : p.s) s->set_input_base(1);
    for (std::uint32_t f = 1; f <= 16; ++f) {
        for (auto *s : p.s) s->set_local(f, PadInput{}, p.link.now);
        p.run(16000);
    }
    p.run(4000000);
    for (auto *s : p.s) CHECK(s->peer_ack() == 17 && s->remote_contig() == 17 && !s->lost());
    const auto before = p.link.sent;
    p.run(1000000);
    // Each peer sends five keepalives per second once RTT sampling slows.
    CHECK(p.link.sent - before >= 8 && p.link.sent - before <= 12);
    std::printf("idle: %llu packets in one second with all inputs acknowledged\n", p.link.sent - before);
}

void test_one_way_loss() {
    const SessionConfig c = base_config();
    // The host can reach the next boundary before the joiner receives any ACK.
    // It must still answer retries, and an old ACK cannot release the new wait.
    Pair p(c, c);
    p.run(1000000);
    p.s[0]->begin_barrier(1200, 11, 5, p.link.now);
    p.link.cut[0] = true;
    p.s[1]->begin_barrier(1200, 11, 5, p.link.now);
    p.run(100000);
    CHECK(p.s[0]->barrier_done() && !p.s[1]->barrier_done());
    p.s[0]->begin_barrier(1300, 12, 5, p.link.now);
    p.link.cut[0] = false;
    p.run(100000);
    CHECK(!p.s[0]->barrier_done() && p.s[1]->barrier_done());
    p.s[1]->begin_barrier(1300, 12, 5, p.link.now);
    p.run(100000);
    for (auto *s : p.s) CHECK(s->barrier_done() && !s->lost());

    // Only the host sees both hashes. The joiner learns the exact mismatch
    // from BYE even though all host INPUT packets were lost.
    for (auto *s : p.s) s->set_input_base(1500);
    p.link.cut[0] = true;
    for (int i = 0; i < 2; ++i) {
        p.s[i]->push_hash(1500, 15 + i);
        p.s[i]->set_local(1500, PadInput{}, p.link.now);
    }
    p.run(100000);
    CHECK(p.s[0]->hash_mismatches() == 1 && p.s[1]->hash_mismatches() == 0);
    p.link.cut[0] = false;
    p.s[0]->bye(kByeDesync);
    // Deliver a late copy of the same hash after BYE. Count that frame once.
    p.s[0]->send_inputs(p.link.now);
    p.run(100000);
    CHECK(p.s[1]->lost() && p.s[1]->lost_reason() == "peer_desync");
    for (int i = 0; i < 2; ++i) {
        std::uint32_t frame = 0;
        std::uint64_t local = 0, peer = 0;
        CHECK(p.s[i]->take_mismatch(&frame, &local, &peer));
        CHECK(frame == 1500 && local == 15u + i && peer == 16u - i);
        CHECK(!p.s[i]->take_mismatch(&frame, &local, &peer));
    }
    std::printf("one-way loss: late ACK across barriers, desync through BYE only at frame 1500\n");
}

// Packets of strangers and garbage thrown at a running session change nothing the game sees.
void test_noise() {
    SessionConfig c = base_config();
    Pair p(c, c);
    p.run(1000000);
    p.s[0]->set_input_base(1), p.s[1]->set_input_base(1);
    const Addr stranger{0x0A000005u, 999};
    std::uint8_t buf[kMaxPacket + 100];
    unsigned long long thrown = 0;
    std::vector<PadInput> sent(402);
    for (std::uint32_t f = 1; f <= 400; ++f) {
        sent[f] = random_pad();
        p.s[1]->set_local(f, sent[f], p.link.now);
        p.s[0]->set_local(f, PadInput{}, p.link.now);
        for (int i = 0; i < 40; ++i) {
            Packet k;
            std::size_t n = random_packet(buf, k, nullptr);
            const int kind = static_cast<int>(rnd(4));
            if (kind == 0) n = rnd(static_cast<std::uint32_t>(n + 1));                           // cut
            if (kind == 1) for (std::size_t b = 0; b < n; ++b) buf[b] = static_cast<std::uint8_t>(rnd());  // garbage
            // kind 2: well-formed, from a stranger with another nonce; kind 3: the same from the peer's address
            p.s[0]->on_packet(buf, n, kind == 3 ? kJoinAddr : stranger, p.link.now);
            ++thrown;
        }
        p.run(16000);
    }
    p.run(300000);
    CHECK(!p.s[0]->lost() && p.s[0]->failure().empty() && p.s[0]->connected());
    CHECK(p.s[0]->remote_contig() == 401);
    bool equal = true;
    for (std::uint32_t f = 1; f <= 400; ++f) {
        PadInput got;
        equal = equal && p.s[0]->remote(f, &got) && got == sent[f];
    }
    CHECK(equal);
    CHECK(p.s[0]->hash_mismatches() == 0);
    // not connected yet: garbage cannot connect or fail a joiner that waits for its host
    SessionConfig j = base_config();
    j.role = Role::join, j.nonce = 7, j.has_peer = true, j.peer = kHostAddr;
    Session lone(j, [](const std::uint8_t *, std::size_t, const Addr &) {}, [](const std::string &) {});
    lone.start(1000);
    for (int i = 0; i < 200000; ++i) {
        Packet k;
        std::size_t n = random_packet(buf, k, nullptr);
        if (rnd(2)) n = rnd(static_cast<std::uint32_t>(n + 1));
        lone.on_packet(buf, n, stranger, 2000 + static_cast<std::uint64_t>(i));
        ++thrown;
    }
    CHECK(!lone.connected() && lone.failure().empty() && !lone.lost());
    std::printf("noise: %llu foreign, cut and random packets into a running and a waiting session: inputs unchanged, no end\n", thrown);
}

void test_outcomes() {
    CHECK(proven({true, true, 1, {3, 1}}) && proven({true, true, 2, {0, 2}}));
    CHECK(proven({true, true, 0, {3, 3}}) && proven({true, true, 0, {0, 0}}));      // the game itself said draw
    CHECK(!proven({}) && !proven({false, true, 0, {0, 0}}) && !proven({false, true, 0, {2, 2}}));   // aborted
    CHECK(!proven({false, true, 1, {3, 1}}) && !proven({true, false, 1, {3, 1}}) && !proven({true, false, 0, {3, 3}}));
    CHECK(!proven({true, true, 0, {3, 1}}) && !proven({true, true, 1, {1, 3}}) && !proven({true, true, 2, {3, 3}}));
    CHECK(!proven({true, true, 3, {3, 3}}) && !proven({true, true, -1, {0, 0}}));
}

}

// What only an altered game sends: frames nobody can have reached. They change nothing.
void test_far_frames() {
    SessionConfig c = base_config();
    Pair p(c, c);
    p.run(1000000);
    for (auto *s : p.s) s->set_input_base(1);
    for (std::uint32_t f = 1; f <= 20; ++f) {
        for (auto *s : p.s) s->set_local(f, PadInput{}, p.link.now);
        p.run(16000);
    }
    p.run(100000);
    const std::uint32_t frame = p.s[0]->peer_frame(), contig = p.s[0]->remote_contig();
    CHECK(contig == 21);
    std::uint8_t buf[kMaxPacket];
    Header h;
    h.type = kInput, h.slot = 1, h.nonce = 0x2222, h.session = 0xABCD0001u;
    Input x;
    x.epoch = 1, x.first = 0xFFFFFF00u, x.count = 8, x.ack = 0xFFFFFF00u, x.lead = 5;
    p.s[0]->on_packet(buf, build_input(buf, h, x, nullptr), kJoinAddr, p.link.now);
    CHECK(p.s[0]->peer_frame() == frame && p.s[0]->remote_contig() == contig);
    x.first = contig, x.count = 0, x.nhash = 1, x.hashes[0] = {0xFFFFFF00u, 1};
    p.s[0]->on_packet(buf, build_input(buf, h, x, nullptr), kJoinAddr, p.link.now);
    // The real opponent goes on: its frames, its lead and its hashes still count.
    for (std::uint32_t f = 21; f <= 40; ++f) {
        for (auto *s : p.s) s->set_lead(3), s->set_local(f, PadInput{}, p.link.now);
        p.run(16000);
    }
    p.run(100000);
    CHECK(p.s[0]->peer_frame() == 41 && p.s[0]->remote_contig() == 41 && p.s[0]->peer_lead() == 3);
    p.s[0]->push_hash(30, 0x600D);
    CHECK(p.s[0]->hash_agreement(30) == 0);  // not compared yet, and not taken as passed
    std::printf("far frames: ignored\n");
}

// Only a socket that cannot be used any more ends a match. The rest is the line's, and the silence check decides.
void test_receive_errors() {
    for (int e : {10004, 10035, 10040, 10050, 10051, 10052, 10054, 10055, 10060, 10061, 10064, 10065}) CHECK(receive_error_passes(e));
    for (int e : {6, 10009, 10014, 10022, 10038, 10093}) CHECK(!receive_error_passes(e));
}

int main() {
    test_parser();
    test_outcomes();
    test_packet_limits();
    test_handshake_refusals();
    test_netcode_choice();
    test_lockstep_delay();
    test_rollback_delay();
    test_pace();
    test_exchange(0.0, 0, 0, nullptr, 3000);
    test_exchange(0.05, 30000, 8000, nullptr, 3000);
    test_exchange(0.05, 75000, 20000, "secret", 3000);
    test_exchange(0.30, 40000, 40000, nullptr, 1500);
    test_endings();
    test_barriers();
    test_noise();
    test_one_way_loss();
    test_sparse_hashes();
    test_idle();
    test_far_frames();
    test_receive_errors();
    std::printf("%s: %llu checks, %d failed\n", g_failed ? "FAILED" : "OK", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
