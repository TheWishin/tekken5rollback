// SPDX-License-Identifier: GPL-3.0-or-later
// A Session (session.hpp) on a UDP socket: a receive thread, a tick thread, one lock, and the waits a frame driver
// needs. Game-agnostic. The driver owns the waits and shutdown, getters can run on other threads.
// Ported from our Tekken 4 port (runtime/tekken4_net.cpp, MIT: see LICENSE-MIT-tekken4_net.txt).
#pragma once

#include "session.hpp"

#include <cstdint>
#include <functional>
#include <string>

namespace net {

// recvfrom failed with this Winsock error: whether the socket still works. A router or the Wi-Fi that is away for a moment
// is a lost packet; the silence check decides when that is the end. Only a socket that is not one any more ends it here.
constexpr bool receive_error_passes(int error) {
    switch (error) {
    case 6:      // WSA_INVALID_HANDLE
    case 10009:  // WSAEBADF
    case 10014:  // WSAEFAULT
    case 10022:  // WSAEINVAL
    case 10038:  // WSAENOTSOCK
    case 10093:  // WSANOTINITIALISED
        return false;
    default: return true;
    }
}

struct TransportConfig {
    SessionConfig session;     // nonce and session id are filled in here
    std::uint16_t port = 7400; // host: listen port; join: local port (0 = any)
    std::string peer;          // join: the host's ip:port (host: optional)
    std::string bind;          // local address ("" = 127.0.0.1 for a loopback peer, else any)
    std::string log_path;      // "" = stderr only
    // True once the player closes the game: every wait for the opponent then ends, whatever has arrived.
    std::function<bool()> closing;
};

class Transport {
public:
    // nullptr and *error when the socket cannot be made. The handshake starts at once in the background.
    static Transport *start(const TransportConfig &config, std::string *error);
    void shutdown();  // stop both threads, release socket and destroy this transport

    int slot() const;       // 0 = host (P1), 1 = join (P2)
    bool wait_connected();  // blocks until the handshake is done, failed or timed out
    std::string failure();  // "" or why connecting failed for good
    bool lost();
    std::string lost_reason();
    bool peer_ended();
    std::uint32_t seed();
    std::uint32_t session_id();
    std::uint32_t features();
    std::uint64_t peer_build();
    std::string peer_text();
    int rtt_ms(int *samples = nullptr);

    // Input delay, once before the first input. Host: collects round-trip samples (up to wait_ms), then
    // pick(round trip in ms or -1, the peer's setting or -1) decides. Joiner: waits for the host's pick.
    // Returns the delay, or -1 when the session was lost meanwhile.
    // again_ms (rollback): what this PC needs to run a frame again; the host then also waits for the peer's number, which
    // comes once the peer has loaded, and pick gets it.
    int agree_delay(std::uint32_t wait_ms, const std::function<int(int rtt_ms, int peer_setting, double peer_again_ms)> &pick, double again_ms = 0);

    // Same sequence on both peers. No game input required while waiting.
    bool barrier(std::uint32_t frame, std::uint64_t state, std::uint64_t settings, std::uint32_t timeout_ms = 240000);

    void set_input_base(std::uint32_t base);
    void set_local(std::uint32_t frame, const PadInput &input);
    bool local(std::uint32_t frame, PadInput *out);
    std::uint32_t local_max();
    bool remote(std::uint32_t frame, PadInput *out);
    bool remote_or_predict(std::uint32_t frame, PadInput *out, std::uint32_t *contig);
    std::uint32_t remote_contig();
    std::uint32_t peer_ack();
    std::uint32_t peer_frame();
    // Wait for the peer's input, loss, desync, local close or deadline. UINT32_MAX uses the session's timeout
    // even if pings still arrive without input. Resends every 15 ms meanwhile. Returns remote_contig().
    std::uint32_t wait_remote(std::uint32_t frame, std::uint32_t ms);
    std::uint32_t wait_remote_us(std::uint32_t frame, std::uint32_t us);  // short wait, never resends
    void send_now();

    void set_lead(int lead);
    int peer_lead();
    void set_period(double ms);
    double peer_period_ms();

    void push_hash(std::uint32_t frame, std::uint64_t hash);
    bool take_mismatch(std::uint32_t *frame, std::uint64_t *local, std::uint64_t *remote);
    std::uint32_t hashes_compared();
    std::uint32_t hash_mismatches();
    int hash_agreement(std::uint32_t frame);
    // The session's last frame: waits until its hash has a verdict and the peer has all our inputs (or ms passed, or
    // the session is lost). Returns hash_agreement(frame).
    int wait_settled(std::uint32_t frame, std::uint32_t ms);

    Stats stats();
    int timeout_ms() const;  // how long a silent peer is waited for
    double waited_ms();     // total time wait_remote stood still
    double last_rx_age_ms();
    void lose(const char *reason, const char *text);
    void bye(std::uint8_t reason);
    void note(const char *format, ...);

private:
    Transport() = default;
    struct Impl;
    Impl *d = nullptr;
};

}
