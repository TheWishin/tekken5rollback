// SPDX-License-Identifier: GPL-3.0-or-later
// See transport.hpp. Threads: "rx" (recvfrom, packet handling), "tick" (HELLOs, PINGs, resends, the silence check).
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <mmsystem.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "transport.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <random>
#include <thread>

namespace net {

namespace {
#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket kNoSocket = INVALID_SOCKET;
int last_error() { return WSAGetLastError(); }
#else
using Socket = int;
constexpr Socket kNoSocket = -1;
int last_error() { return errno; }
void closesocket(Socket s) { close(s); }
#endif

using Clock = std::chrono::steady_clock;

sockaddr_in to_sockaddr(const Addr &a) {
    sockaddr_in s{};
    s.sin_family = AF_INET;
    s.sin_port = htons(a.port);
    s.sin_addr.s_addr = htonl(a.ip);
    return s;
}

Addr from_sockaddr(const sockaddr_in &s) { return {ntohl(s.sin_addr.s_addr), ntohs(s.sin_port)}; }

bool parse_addr(const std::string &spec, Addr *out) {
    const std::size_t c = spec.rfind(':');
    if (c == std::string::npos) return false;
    const std::string host = spec.substr(0, c);
    std::uint16_t port = 0;
    const char *end = spec.data() + spec.size();
    const auto r = std::from_chars(spec.data() + c + 1, end, port);
    if (host.empty() || r.ec != std::errc{} || r.ptr != end || !port) return false;
    in_addr ip{};
    if (inet_pton(AF_INET, host.c_str(), &ip) != 1) {
        addrinfo hints{}, *res = nullptr;
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) return false;
        ip = reinterpret_cast<sockaddr_in *>(res->ai_addr)->sin_addr;
        freeaddrinfo(res);
    }
    *out = {ntohl(ip.s_addr), port};
    return true;
}
}

struct Transport::Impl {
    std::mutex mu;
    std::condition_variable rx;  // something arrived or changed
    TransportConfig cfg;
    Session *s = nullptr;
    std::thread receiver, ticker;
    std::atomic<bool> stopping{false};
#ifdef _WIN32
    bool winsock = false;
    bool fine_clock = false;
#endif
    Socket sock = kNoSocket;
    Clock::time_point t0 = Clock::now();
    std::FILE *log = nullptr;
    std::mutex log_mu;
    std::uint64_t waited_us = 0;

    std::uint64_t now_us() const { return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - t0).count()) + 1; }
    bool closing() const { return cfg.closing && cfg.closing(); }

    void line(const std::string &text) {
        std::lock_guard lock(log_mu);
        const double t = static_cast<double>(now_us()) / 1e6;
        if (log) std::fprintf(log, "[%8.3f] %s\n", t, text.c_str()), std::fflush(log);
        std::fprintf(stderr, "[net] %s\n", text.c_str());
    }

    void rx_thread() {
        std::uint8_t buf[2048];
        while (!stopping) {
            // Let shutdown join the reader before closing or reusing its socket.
            fd_set read;
            FD_ZERO(&read);
            FD_SET(sock, &read);
            timeval timeout{0, 50000};
            const int ready = select(static_cast<int>(sock + 1), &read, nullptr, nullptr, &timeout);
            if (!ready || stopping) continue;
            if (ready < 0) {
#ifndef _WIN32
                if (last_error() == EINTR) continue;
#endif
                std::lock_guard lock(mu);
                s->lose("error", "UDP receive failed");
                rx.notify_all();
                return;
            }
            sockaddr_in from{};
#ifdef _WIN32
            int fl = sizeof from;
#else
            socklen_t fl = sizeof from;
#endif
            const int n = static_cast<int>(recvfrom(sock, reinterpret_cast<char *>(buf), sizeof buf, 0, reinterpret_cast<sockaddr *>(&from), &fl));
            if (n > 0) {
                std::lock_guard lock(mu);
                s->on_packet(buf, static_cast<std::size_t>(n), from_sockaddr(from), now_us());
                rx.notify_all();
                continue;
            }
#ifdef _WIN32
            const int e = last_error();
            if (n == 0 || receive_error_passes(e)) {
                // An error that stays must not keep a core busy.
                if (n && e != WSAECONNRESET && e != WSAEMSGSIZE && e != WSAEINTR && e != WSAEWOULDBLOCK) std::this_thread::sleep_for(std::chrono::milliseconds(5));
                continue;
            }
#else
            const int e = last_error();
            if (n == 0 || e == EINTR || e == ECONNREFUSED || e == EAGAIN || e == EWOULDBLOCK) continue;
#endif
            std::lock_guard lock(mu);
            s->lose("error", "recvfrom failed (" + std::to_string(e) + ")");
            rx.notify_all();
            return;
        }
    }

    void tick_thread() {
        while (!stopping) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            if (stopping) break;
            std::lock_guard lock(mu);
            const bool was_lost = s->lost(), was_connected = s->connected();
            s->tick(now_us());
            if (was_lost != s->lost() || was_connected != s->connected()) rx.notify_all();
        }
    }

    // Waits under the lock until done(), or until the player closes the game.
    template <class Done>
    void wait_until(std::unique_lock<std::mutex> &lock, Done done) {
        while (!done() && !closing()) rx.wait_for(lock, std::chrono::milliseconds(20));
    }
};

Transport *Transport::start(const TransportConfig &config, std::string *error) {
    auto *t = new Transport();
    Impl *d = t->d = new Impl();
    const auto fail = [error, t](const std::string &text) -> Transport * {
        if (error) *error = text;
        t->shutdown();
        return nullptr;
    };
    if (config.session.role == Role::off) return fail("no role");
    d->cfg = config;
    if (!config.log_path.empty()) d->log = std::fopen(config.log_path.c_str(), "w");
#ifdef _WIN32
    // Two games on one PC (tests, a local session): Windows runs a process without the foreground window with EcoQoS
    // (coarse timers, efficiency cores). A netplay game must keep its speed whether it has the focus or not.
    PROCESS_POWER_THROTTLING_STATE throttling{};
    throttling.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    throttling.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof throttling);
    // The waits here are 1 to 5 ms; without this Windows makes 15.6 ms of them (late resends, late round trips).
    d->fine_clock = timeBeginPeriod(1) == TIMERR_NOERROR;
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return fail("WSAStartup failed");
    d->winsock = true;
#endif
    SessionConfig &sc = d->cfg.session;
    std::random_device rd;
    std::uint64_t x = (static_cast<std::uint64_t>(rd()) << 32) ^ rd() ^ static_cast<std::uint64_t>(Clock::now().time_since_epoch().count());
    x ^= x >> 33, x *= 0xff51afd7ed558ccdull, x ^= x >> 33;
    sc.nonce = static_cast<std::uint32_t>(x) | 1u;
    sc.session = sc.role == Role::host ? (static_cast<std::uint32_t>(x >> 32) | 1u) : 0u;
    sc.has_peer = !config.peer.empty() && parse_addr(config.peer, &sc.peer);
    if (!config.peer.empty() && !sc.has_peer) return fail("cannot parse the peer address '" + config.peer + "'");
    if (sc.role == Role::join && !sc.has_peer) return fail("join needs the host's address");
    d->sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (d->sock == kNoSocket) return fail("socket() failed (" + std::to_string(last_error()) + ")");
    // sendto runs under the session lock. Treat a full socket buffer as packet loss
    // so it cannot stall the tick thread, an input wait or shutdown.
#ifdef _WIN32
    u_long nonblocking = 1;
    if (ioctlsocket(d->sock, FIONBIO, &nonblocking)) return fail("cannot set nonblocking UDP");
#else
    if (d->sock >= FD_SETSIZE || fcntl(d->sock, F_SETFL, O_NONBLOCK) < 0) return fail("cannot set up nonblocking UDP");
#endif
    int rcvbuf = 1 << 20;
    setsockopt(d->sock, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char *>(&rcvbuf), sizeof rcvbuf);
#ifdef _WIN32
    // no WSAECONNRESET storms from ICMP port unreachable (the peer is not up yet)
    BOOL no_reset = FALSE;
    DWORD ret = 0;
    WSAIoctl(d->sock, _WSAIOW(IOC_VENDOR, 12), &no_reset, sizeof no_reset, nullptr, 0, &ret, nullptr, nullptr);
#endif
    std::string bind_to = config.bind;
    if (bind_to.empty()) bind_to = sc.has_peer && (sc.peer.ip >> 24) == 127 ? "127.0.0.1" : "0.0.0.0";
    sockaddr_in me{};
    me.sin_family = AF_INET;
    me.sin_port = htons(config.port);
    bool bound = false;
    if (inet_pton(AF_INET, bind_to.c_str(), &me.sin_addr) == 1) {
        // The launcher measured this port and gave it up for the game: another program may hold it for a moment.
        const auto give_up = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!(bound = ::bind(d->sock, reinterpret_cast<sockaddr *>(&me), sizeof me) == 0)) {
#ifdef _WIN32
            const bool taken = last_error() == WSAEADDRINUSE;
#else
            const bool taken = last_error() == EADDRINUSE;
#endif
            if (!taken || std::chrono::steady_clock::now() >= give_up) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
    if (!bound) {
        const std::string text = "bind " + bind_to + ":" + std::to_string(config.port) + " failed (" + std::to_string(last_error()) + ")";
        return fail(text);
    }
    d->s = new Session(sc,
                       [d](const std::uint8_t *data, std::size_t bytes, const Addr &to) {
                           const sockaddr_in a = to_sockaddr(to);
                           sendto(d->sock, reinterpret_cast<const char *>(data), static_cast<int>(bytes), 0, reinterpret_cast<const sockaddr *>(&a), sizeof a);
                       },
                       [d](const std::string &text) { d->line(text); });
    char text[300];
    std::snprintf(text, sizeof text, "netplay %s on %s:%u%s%s, game %016llx, build %016llx, settings %016llx, protocol v%u, input delay setting %s%s",
                  sc.role == Role::host ? "host" : "join", bind_to.c_str(), config.port, sc.has_peer ? ", peer " : "", sc.has_peer ? addr_text(sc.peer).c_str() : "",
                  static_cast<unsigned long long>(sc.game), static_cast<unsigned long long>(sc.build), static_cast<unsigned long long>(sc.settings), kNetVersion,
                  sc.delay_setting < 0 ? "auto" : std::to_string(sc.delay_setting).c_str(), sc.key.empty() ? "" : ", keyed");
    d->line(text);
    {
        std::lock_guard lock(d->mu);
        d->s->start(d->now_us());
    }
    d->receiver = std::thread([d] { d->rx_thread(); });
    d->ticker = std::thread([d] { d->tick_thread(); });
    return t;
}

void Transport::shutdown() {
    d->stopping = true;
    if (d->ticker.joinable()) d->ticker.join();
    if (d->receiver.joinable()) d->receiver.join();
    if (d->sock != kNoSocket) closesocket(d->sock);
#ifdef _WIN32
    if (d->winsock) WSACleanup();
    if (d->fine_clock) timeEndPeriod(1);
#endif
    if (d->log) std::fclose(d->log);
    delete d->s;
    delete d;
    delete this;
}

int Transport::slot() const { return d->s->slot(); }

bool Transport::wait_connected() {
    std::unique_lock lock(d->mu);
    d->wait_until(lock, [this] { return d->s->connected() || d->s->lost(); });
    return d->s->connected() && !d->s->lost() && !d->closing();
}

std::string Transport::failure() {
    std::lock_guard lock(d->mu);
    return d->s->failure();
}
bool Transport::lost() {
    std::lock_guard lock(d->mu);
    return d->s->lost();
}
std::string Transport::lost_reason() {
    std::lock_guard lock(d->mu);
    return d->s->lost_reason();
}
bool Transport::peer_ended() {
    std::lock_guard lock(d->mu);
    return d->s->peer_ended();
}
std::uint32_t Transport::seed() {
    std::lock_guard lock(d->mu);
    return d->s->seed();
}
std::uint32_t Transport::session_id() {
    std::lock_guard lock(d->mu);
    return d->s->session_id();
}
std::uint32_t Transport::features() {
    std::lock_guard lock(d->mu);
    return d->s->features();
}
std::uint64_t Transport::peer_build() {
    std::lock_guard lock(d->mu);
    return d->s->peer_build();
}
std::string Transport::peer_text() {
    std::lock_guard lock(d->mu);
    return addr_text(d->s->peer());
}
int Transport::rtt_ms(int *samples) {
    std::lock_guard lock(d->mu);
    return d->s->rtt_ms(samples);
}

int Transport::agree_delay(std::uint32_t wait_ms, const std::function<int(int, int, double)> &pick, double again_ms) {
    std::unique_lock lock(d->mu);
    if (again_ms > 0) d->s->set_again(again_ms);
    if (d->cfg.session.role == Role::host) {
        if (d->s->delay() < 0) {
            // round-trip samples first (PINGs every 50 ms after the connect)
            const auto until = Clock::now() + std::chrono::milliseconds(wait_ms);
            for (int n = 0; !d->s->lost() && !d->s->peer_ended() && !d->closing() && Clock::now() < until; d->rx.wait_for(lock, std::chrono::milliseconds(10))) {
                d->s->rtt_ms(&n);
                if (n >= 16) break;
            }
            // Measured at the peer's first live frame, so it can still be loading.
            const auto measured = Clock::now() + std::chrono::seconds(120);
            while (again_ms > 0 && d->s->peer_again_ms() <= 0 && !d->s->lost() && !d->s->peer_ended() && !d->closing()) {
                if (Clock::now() >= measured) d->s->lose("timeout", "the opponent did not reach the fight");
                d->rx.wait_for(lock, std::chrono::milliseconds(10));
            }
            if (!d->s->lost() && !d->s->peer_ended() && !d->closing())
                d->s->decide_delay(pick(d->s->rtt_ms(), d->s->peer_delay_setting(), d->s->peer_again_ms()), d->now_us());
        }
    } else {
        // The host may still be booting. Its pings alone must not keep a stuck boot alive forever.
        const auto until = Clock::now() + std::chrono::seconds(120) + std::chrono::milliseconds(wait_ms);
        d->wait_until(lock, [this, until] {
            return d->s->delay() >= 0 || d->s->lost() || d->s->peer_ended() || Clock::now() >= until;
        });
        if (d->s->delay() < 0 && !d->s->peer_ended() && !d->closing()) d->s->lose("timeout", "no input delay from host");
    }
    if (d->s->peer_ended()) d->s->lose("peer_ended", "peer ended before agreeing on input delay");
    return d->s->lost() || d->closing() || d->s->delay() < 0 ? -1 : d->s->delay();
}

bool Transport::barrier(std::uint32_t frame, std::uint64_t state, std::uint64_t settings, std::uint32_t timeout_ms) {
    std::unique_lock lock(d->mu);
    d->s->begin_barrier(frame, state, settings, d->now_us(), timeout_ms);
    const auto done = [this] { return d->s->barrier_done() || d->s->lost() || d->s->hash_mismatches(); };
    d->wait_until(lock, [&] { return done() || d->s->peer_ended(); });
    if (!done() && d->s->peer_ended()) {
        // A normal BYE can overtake all final acknowledgements on a jittery link.
        const auto until = Clock::now() + std::chrono::milliseconds(300);
        d->wait_until(lock, [&] { return done() || Clock::now() >= until; });
        if (!done()) d->s->lose("peer_ended", "peer ended before agreement");
    }
    return d->s->barrier_done() && !d->s->lost() && !d->s->hash_mismatches() && !d->closing();
}

void Transport::set_input_base(std::uint32_t base) {
    std::lock_guard lock(d->mu);
    d->s->set_input_base(base);
}
void Transport::set_local(std::uint32_t frame, const PadInput &input) {
    std::lock_guard lock(d->mu);
    d->s->set_local(frame, input, d->now_us());
}
bool Transport::local(std::uint32_t frame, PadInput *out) {
    std::lock_guard lock(d->mu);
    return d->s->local(frame, out);
}
std::uint32_t Transport::local_max() {
    std::lock_guard lock(d->mu);
    return d->s->local_max();
}
bool Transport::remote(std::uint32_t frame, PadInput *out) {
    std::lock_guard lock(d->mu);
    return d->s->remote(frame, out);
}
bool Transport::remote_or_predict(std::uint32_t frame, PadInput *out, std::uint32_t *contig) {
    std::lock_guard lock(d->mu);
    if (contig) *contig = d->s->remote_contig();
    return d->s->remote_or_predict(frame, out);
}
std::uint32_t Transport::remote_contig() {
    std::lock_guard lock(d->mu);
    return d->s->remote_contig();
}
std::uint32_t Transport::peer_ack() {
    std::lock_guard lock(d->mu);
    return d->s->peer_ack();
}
std::uint32_t Transport::peer_frame() {
    std::lock_guard lock(d->mu);
    return d->s->peer_frame();
}

std::uint32_t Transport::wait_remote(std::uint32_t frame, std::uint32_t ms) {
    std::unique_lock lock(d->mu);
    if (d->s->remote_contig() > frame) return d->s->remote_contig();
    const std::uint64_t t0 = d->now_us();
    std::uint64_t last_send = t0;
    while (d->s->remote_contig() <= frame && !d->s->lost() && !d->s->hash_mismatches() && !d->closing()) {
        // A peer that said its planned goodbye sends nothing more: what is not here will never come.
        if (d->s->peer_ended()) {
            d->s->lose("peer_ended", "the opponent's game ended the session before this frame");
            break;
        }
        const std::uint64_t now = d->now_us();
        if (ms != UINT32_MAX && now - t0 >= static_cast<std::uint64_t>(ms) * 1000u) break;
        // A hung EE thread may still send pings. Give the silence timeout priority for a dead peer.
        const int timeout = d->cfg.session.timeout_s;
        if (ms == UINT32_MAX && timeout > 0 && now - t0 >= (static_cast<std::uint64_t>(timeout) + 1) * 1000000u) {
            d->s->lose("timeout", "no input for frame " + std::to_string(frame));
            break;
        }
        if (now - last_send >= 15000u) d->s->send_inputs(now), last_send = now;
        d->rx.wait_for(lock, std::chrono::milliseconds(2));
    }
    d->waited_us += d->now_us() - t0;
    return d->s->remote_contig();
}

std::uint32_t Transport::wait_remote_us(std::uint32_t frame, std::uint32_t us) {
    std::unique_lock lock(d->mu);
    const std::uint64_t end = d->now_us() + us;
    for (;;) {
        if (d->s->remote_contig() > frame || d->s->lost() || d->s->peer_ended() || d->s->hash_mismatches() || d->closing())
            return d->s->remote_contig();
        const std::uint64_t now = d->now_us();
        if (now >= end) return d->s->remote_contig();
        d->rx.wait_for(lock, std::chrono::microseconds(std::min<std::uint64_t>(end - now, 1000u)));
    }
}

void Transport::send_now() {
    std::lock_guard lock(d->mu);
    d->s->send_inputs(d->now_us());
}
void Transport::set_lead(int lead) {
    std::lock_guard lock(d->mu);
    d->s->set_lead(lead);
}
int Transport::peer_lead() {
    std::lock_guard lock(d->mu);
    return d->s->peer_lead();
}
void Transport::set_period(double ms) {
    std::lock_guard lock(d->mu);
    d->s->set_period(ms);
}
double Transport::peer_period_ms() {
    std::lock_guard lock(d->mu);
    return d->s->peer_period_ms();
}
void Transport::push_hash(std::uint32_t frame, std::uint64_t hash) {
    std::lock_guard lock(d->mu);
    d->s->push_hash(frame, hash);
}
bool Transport::take_mismatch(std::uint32_t *frame, std::uint64_t *local, std::uint64_t *remote) {
    std::lock_guard lock(d->mu);
    return d->s->take_mismatch(frame, local, remote);
}
std::uint32_t Transport::hashes_compared() {
    std::lock_guard lock(d->mu);
    return d->s->hashes_compared();
}
std::uint32_t Transport::hash_mismatches() {
    std::lock_guard lock(d->mu);
    return d->s->hash_mismatches();
}
int Transport::hash_agreement(std::uint32_t frame) {
    std::lock_guard lock(d->mu);
    return d->s->hash_agreement(frame);
}

int Transport::wait_settled(std::uint32_t frame, std::uint32_t ms) {
    std::unique_lock lock(d->mu);
    const std::uint64_t t0 = d->now_us();
    std::uint64_t last_send = 0;
    for (;;) {
        const int verdict = d->s->hash_agreement(frame);
        const bool acked = d->s->peer_ack() >= d->s->local_max();
        const std::uint64_t now = d->now_us();
        // A peer that already left has compared this frame's hash with ours or will never do it.
        if ((verdict == 1 || verdict == -1) && (acked || d->s->peer_ended())) return verdict;
        if (d->s->lost() || d->closing() || now - t0 >= static_cast<std::uint64_t>(ms) * 1000u) return verdict;
        if (now - last_send >= 15000u) d->s->send_inputs(now), last_send = now;
        d->rx.wait_for(lock, std::chrono::milliseconds(2));
    }
}

Stats Transport::stats() {
    std::lock_guard lock(d->mu);
    return d->s->stats();
}
int Transport::timeout_ms() const { return d->cfg.session.timeout_s * 1000; }
double Transport::waited_ms() {
    std::lock_guard lock(d->mu);
    return static_cast<double>(d->waited_us) / 1000.0;
}
double Transport::last_rx_age_ms() {
    std::lock_guard lock(d->mu);
    return static_cast<double>(d->now_us() - d->s->last_rx_us()) / 1000.0;
}
void Transport::lose(const char *reason, const char *text) {
    std::lock_guard lock(d->mu);
    d->s->lose(reason, text);
    d->rx.notify_all();
}
void Transport::bye(std::uint8_t reason) {
    std::lock_guard lock(d->mu);
    d->s->bye(reason);
}

void Transport::note(const char *format, ...) {
    char text[1024];
    va_list ap;
    va_start(ap, format);
    std::vsnprintf(text, sizeof text, format, ap);
    va_end(ap);
    d->line(text);
}

}
