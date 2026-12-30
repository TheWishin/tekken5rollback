// SPDX-License-Identifier: GPL-3.0-or-later
// The rollback loop (net/rollback_driver.cpp) over a real socket on this PC, with a machine of a few numbers instead of the
// console: two processes play a match over a line with delay and loss, and one leaves with a planned goodbye while the other waits for its pads.
//   clang++ -std=c++20 -O1 -Iengine/runtime/include tests/net/driver_test.cpp net/rollback_driver.cpp net/transport.cpp
//           net/session.cpp net/wire.cpp -o driver_test.exe -lws2_32 -lwinmm
#include "../../net/rollback_driver.hpp"
#include "../../net/transport.hpp"
#include "ps2/system.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <process.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <deque>
#include <string>
#include <thread>

namespace {
struct Snap {
    std::uint64_t frame, state;
};
std::uint64_t g_frame = 1000, g_state = 1, g_rewinds = 0, g_lost_saves = 0;
ps2::rollback::Pads g_pads;
std::deque<Snap> g_snaps;
int g_failed = 0;

#define CHECK(x) \
    do { \
        if (!(x)) ++g_failed, std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); \
    } while (0)

std::uint64_t mix(std::uint64_t h, std::uint64_t v) { return (h ^ v) * 0x9E3779B185EBCA87ull ^ (h >> 29); }
}

namespace ps2 {
std::uint64_t frame_count() { return g_frame; }
namespace rollback {
namespace detail { bool g_silent = false; }
bool init(unsigned, std::size_t) { return true; }
void new_fight(std::function<void(state::Stream &)>) { g_snaps.clear(), detail::g_silent = false; }
void show(std::uint64_t) {}
bool save(std::uint64_t frame) {
    if (frame != g_frame || (!g_snaps.empty() && g_snaps.back().frame >= frame)) return ++g_lost_saves, false;
    g_snaps.push_back({g_frame, g_state});
    if (g_snaps.size() > 12) g_snaps.pop_front();
    return true;
}
bool rewind(std::uint64_t frame) {
    for (std::size_t i = 0; i < g_snaps.size(); ++i)
        if (g_snaps[i].frame == frame) {
            g_frame = frame, g_state = g_snaps[i].state;
            g_snaps.resize(i + 1);
            return ++g_rewinds, true;
        }
    return false;
}
void set_silent(bool on) { detail::g_silent = on; }
std::uint64_t hash() { return g_state; }
std::string parts() { return {}; }
bool dump_state(const std::string &, bool) { return true; }
void set_pads(const Pads &pads) { g_pads = pads; }
}
}

namespace {
constexpr std::uint32_t kFrames = 400;

// The line between the two: 40 to 60 ms one way, every twentieth packet lost.
void line(std::uint16_t port, std::atomic<bool> &stop) {
    using Clock = std::chrono::steady_clock;
    struct Item {
        Clock::time_point due;
        sockaddr_in to;
        std::string bytes;
    };
    std::deque<Item> queue;
    const auto loopback = [](std::uint16_t p) {
        sockaddr_in a{};
        a.sin_family = AF_INET, a.sin_port = htons(p), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        return a;
    };
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    const sockaddr_in host = loopback(port), own = loopback(static_cast<std::uint16_t>(port + 10));
    CHECK(bind(s, reinterpret_cast<const sockaddr *>(&own), sizeof own) == 0);
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
    sockaddr_in join{};
    for (std::uint32_t n = 1; !stop; std::this_thread::sleep_for(std::chrono::milliseconds(1))) {
        char buf[2048];
        sockaddr_in from{};
        int size = sizeof from;
        for (int got; (got = recvfrom(s, buf, sizeof buf, 0, reinterpret_cast<sockaddr *>(&from), &size)) > 0; size = sizeof from) {
            const bool of_host = from.sin_port == host.sin_port;
            if (!of_host) join = from;
            if (++n % 20) queue.push_back({Clock::now() + std::chrono::milliseconds(40 + n * 7 % 20), of_host ? join : host, std::string(buf, static_cast<std::size_t>(got))});
        }
        for (std::size_t i = 0; i < queue.size();) {
            if (queue[i].due > Clock::now()) { ++i; continue; }
            sendto(s, queue[i].bytes.data(), static_cast<int>(queue[i].bytes.size()), 0, reinterpret_cast<const sockaddr *>(&queue[i].to), sizeof(sockaddr_in));
            queue.erase(queue.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    closesocket(s);
}

// One side. leave_at: after so many frames this side ends the session as planned, whatever the other one waits for.
int side(bool host, const std::string &port, std::uint32_t leave_at, bool expect_left) {
    net::TransportConfig c;
    c.session.role = host ? net::Role::host : net::Role::join;
    c.session.build = c.session.game = c.session.settings = 1;
    c.session.timeout_s = 5, c.session.connect_timeout_s = 10;
    c.port = host ? static_cast<std::uint16_t>(std::stoi(port)) : 0;
    c.bind = "127.0.0.1";
    if (!host) c.peer = "127.0.0.1:" + std::to_string(std::stoi(port) + 10);
    std::string error;
    net::Transport *t = net::Transport::start(c, &error);
    CHECK(t && t->wait_connected());
    if (!t || g_failed) return 1;
    const int delay = t->agree_delay(300, [](int, int, double) { return 1; });
    CHECK(delay == 1);
    net::RollbackDriver driver;
    net::RollbackDriver::Hooks hooks;
    hooks.hash_every = 10;
    hooks.closing = [] { return false; };
    hooks.result_settings = [] { return std::uint64_t{7}; };
    const auto first = g_frame;
    // The end of the match hangs on the state, as a KO does: a wrong guess can end it too early or too late.
    hooks.match = [first](std::uint32_t frame) {
        net::RollbackDriver::Frame m;
        m.finished = frame - first >= kFrames && g_state % 8 == 0;
        return m;
    };
    hooks.sample = [host](std::uint32_t f) {
        net::PadInput p;
        p.buttons = static_cast<std::uint16_t>(mix(host ? 5 : 6, f / 5) & 0xF0F0u);
        return p;
    };
    auto result = driver.begin(*t, 1, hooks, {});
    std::uint32_t frames = 0;
    while (result == net::RollbackDriver::Result::running && !(leave_at && frames >= leave_at)) {
        std::uint64_t pads = g_pads.buttons[0] | static_cast<std::uint64_t>(g_pads.buttons[1]) << 16;
        g_state = mix(g_state, pads), ++g_frame, ++frames;
        result = driver.step();
    }
    const char *name = host ? "host" : "join";
    if (leave_at) {
        CHECK(result == net::RollbackDriver::Result::running);
        t->bye(net::kByeEnd);
    } else if (expect_left) {
        CHECK(result == net::RollbackDriver::Result::failed);
        std::printf("%s: the opponent left: %s\n", name, t->lost_reason().c_str());
        CHECK(t->lost() && t->lost_reason() == "peer_ended");
    } else {
        std::printf("%s: %u frames, %u corrections, the longest %u back, final state %016llx, %s\n", name, driver.frames(), driver.rollbacks(), driver.deepest(),
                    static_cast<unsigned long long>(driver.final_hash()), result == net::RollbackDriver::Result::finished ? "agreed" : driver.error().c_str());
        CHECK(result == net::RollbackDriver::Result::finished && driver.final_hash() == g_state);
        CHECK(driver.rollbacks() > 20 && driver.deepest() > 1);
        CHECK(!t->hash_mismatches() && t->hashes_compared() >= kFrames / 10 && !g_lost_saves && g_rewinds == driver.rollbacks());
        t->bye(net::kByeEnd);
    }
    std::fflush(stdout);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    t->shutdown();
    return g_failed ? 1 : 0;
}

// Another program holds the game's port for a second, as can happen between the launcher's measuring and the game's start.
int busy_port() {
    WSADATA data;
    WSAStartup(MAKEWORD(2, 2), &data);
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in at{};
    at.sin_family = AF_INET, at.sin_port = htons(47431), at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(!bind(s, reinterpret_cast<const sockaddr *>(&at), sizeof at));
    std::thread holder([s] { std::this_thread::sleep_for(std::chrono::seconds(1)); closesocket(s); });
    net::TransportConfig c;
    c.session.role = net::Role::host;
    c.port = 47431, c.bind = "127.0.0.1";
    std::string error;
    net::Transport *t = net::Transport::start(c, &error);
    CHECK(t);
    holder.join();
    if (t) t->shutdown();
    std::printf("a port taken for one second: %s\n", t ? "waited for" : error.c_str());
    return g_failed ? 1 : 0;
}
}

int main(int argc, char **argv) {
    if (argc > 2) return side(false, argv[1], static_cast<std::uint32_t>(std::stoi(argv[2])), false);
    int bad = 0;
    const char *leave[] = {"0", "60"};
    const char *port[] = {"47411", "47412"};
    const char *self = argv[0];
    if (argc == 1) {  // each part in a process of its own
        for (const char *part : {"0", "1", "2"}) bad |= static_cast<int>(_spawnl(_P_WAIT, self, self, part, nullptr));
        std::printf("%s\n", bad ? "FAILED" : "OK");
        return bad ? 1 : 0;
    }
    const int part = argv[1][0] - '0';
    if (part == 2) return busy_port();
    std::atomic<bool> stop{false};
    std::thread between(line, static_cast<std::uint16_t>(std::stoi(port[part])), std::ref(stop));
    const auto peer = _spawnl(_P_NOWAIT, self, self, port[part], leave[part], nullptr);
    int code = 1;
    if (peer != -1) {
        bad = side(true, port[part], 0, part == 1);
        _cwait(&code, peer, 0);
    }
    stop = true;
    between.join();
    return bad || code ? 1 : 0;
}
