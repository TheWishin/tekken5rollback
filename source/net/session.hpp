// SPDX-License-Identifier: GPL-3.0-or-later
// One netplay session between two game instances, as a passive state machine: packets in, packets out through a
// callback, time given by the caller. No socket, no clock, no thread, no lock: transport.cpp adds those, and the
// tests drive two sessions through a lossy link in memory. It knows frames, pads and state hashes, nothing of a game,
// and nothing of how frames are run: a delay-based driver (lockstep.cpp) and a rollback driver use the same calls.
// Ported from our Tekken 4 port (runtime/tekken4_net.cpp, MIT: see LICENSE-MIT-tekken4_net.txt).
#pragma once

#include "wire.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>

namespace net {

struct Addr {  // IPv4, host byte order
    std::uint32_t ip = 0;
    std::uint16_t port = 0;
    bool operator==(const Addr &o) const { return ip == o.ip && port == o.port; }
};
std::string addr_text(const Addr &a);

enum class Role { off, host, join };  // the host is player 1 (pad port 1), the joiner player 2

struct SessionConfig {
    Role role = Role::off;
    std::uint64_t build = 0;     // 0 on either side = not compared
    std::uint64_t game = 0;      // always compared
    std::uint64_t settings = 0;  // always compared
    std::uint32_t seed = 0;      // host: the session seed (0 = the session id)
    std::uint32_t features = 0;
    int delay_setting = -1;      // -1 auto, else frames; told to the peer at HELLO
    std::string key;             // optional match secret: a SipHash-2-4 tag on every packet
    int timeout_s = 20;          // peer silent this long = lost
    int connect_timeout_s = 120; // no handshake within this = failed
    bool has_peer = false;       // join: always; host: optional (it then says hello too)
    Addr peer;
    std::uint32_t nonce = 1;     // this process's id, never 0 (transport: random)
    std::uint32_t session = 0;   // host: the session id, never 0 (transport: random)
};

struct Stats {
    std::uint64_t packets_out = 0, packets_in = 0, bytes_out = 0, bytes_in = 0;
    std::uint64_t resends = 0;  // INPUT packets sent again by tick() because the peer had not acknowledged
    std::uint64_t dropped = 0;  // packets that were not for this session or did not parse
};

class Session {
public:
    using Send = std::function<void(const std::uint8_t *data, std::size_t bytes, const Addr &to)>;
    using Log = std::function<void(const std::string &line)>;
    Session(const SessionConfig &config, Send send, Log log);

    void start(std::uint64_t now_us);  // the first HELLO (join, or a host that knows its peer)
    void on_packet(const std::uint8_t *data, std::size_t bytes, const Addr &from, std::uint64_t now_us);
    void tick(std::uint64_t now_us);   // every few ms: HELLOs, PINGs, resends, the silence check

    // Handshake and end
    bool connected() const { return connected_ && fail_.empty(); }
    const std::string &failure() const { return fail_; }  // "" or why connecting failed for good
    bool lost() const { return lost_; }
    const std::string &lost_reason() const { return lost_reason_.empty() ? fail_ : lost_reason_; }
    bool peer_ended() const { return peer_ended_; }  // the peer said a planned goodbye: no more input will come
    void lose(const char *reason, const std::string &text);
    void bye(std::uint8_t reason);                   // BYE three times
    std::uint32_t seed() const { return seed_ ? seed_ : session_; }  // the host's, on both sides once connected
    std::uint32_t session_id() const { return session_; }
    std::uint64_t peer_build() const { return peer_build_; }
    std::uint32_t features() const { return cfg_.features & peer_features_; }  // what both sides have
    int peer_delay_setting() const { return peer_delay_setting_; }
    const Addr &peer() const { return peer_; }
    int slot() const { return cfg_.role == Role::host ? 0 : 1; }

    // Round trip: median of the PING echo samples in ms, -1 without samples.
    int rtt_ms(int *samples = nullptr) const;
    // Input delay: the host decides (decide_delay), its pick rides in every PING and INPUT; -1 until known.
    void decide_delay(int frames, std::uint64_t now_us);
    int delay() const { return decided_; }

    // Every rendezvous has a new id. Retry until a matching reply arrives or the deadline passes.
    void begin_barrier(std::uint32_t frame, std::uint64_t state, std::uint64_t settings,
                       std::uint64_t now_us, std::uint32_t timeout_ms = 120000);
    bool barrier_done() const { return barrier_done_; }

    // Inputs. Frames < base are neutral for both players (the first frames, before delayed input exists).
    void set_input_base(std::uint32_t base);
    // This side's input for a frame (frames in order): kept, and sent at once with everything not acknowledged.
    void set_local(std::uint32_t frame, const PadInput &input, std::uint64_t now_us);
    bool local(std::uint32_t frame, PadInput *out) const;
    std::uint32_t local_max() const { return local_max_; }          // own inputs are known for frames < this
    bool remote(std::uint32_t frame, PadInput *out) const;          // only confirmed input
    // Confirmed input (true), else the last confirmed one at or before `frame`, or neutral (false): for prediction.
    bool remote_or_predict(std::uint32_t frame, PadInput *out) const;
    std::uint32_t remote_contig() const { return remote_contig_; }  // the peer's inputs are known for frames < this
    std::uint32_t peer_ack() const { return peer_ack_; }            // the peer has our inputs for frames < this
    std::uint32_t peer_frame() const { return peer_frame_; }        // the peer's own inputs reach this frame (it is about there)
    void send_inputs(std::uint64_t now_us);                         // again, now (a stalled caller every 15 ms)

    // Time sync: this side's frame-advantage estimate rides in every INPUT; the peer's latest.
    void set_lead(int lead);
    int peer_lead() const { return peer_lead_; }
    // Rollback: how long a frame takes on this PC by itself (rides in every INPUT) and running one again (in every PING), in
    // milliseconds; the peer's latest, 0 = not known.
    void set_period(double ms) { period_ = hundredths(ms); }
    double peer_period_ms() const { return peer_period_ / 100.0; }
    void set_again(double ms) { again_ = std::max<std::uint16_t>(1, hundredths(ms)); }
    double peer_again_ms() const { return peer_again_ / 100.0; }

    // Desync check: the state hash of a frame every input before which is final. Both sides push the same frames;
    // compared when both are known.
    void push_hash(std::uint32_t frame, std::uint64_t hash);
    bool take_mismatch(std::uint32_t *frame, std::uint64_t *local, std::uint64_t *remote);
    std::uint32_t hashes_compared() const { return compared_; }
    std::uint32_t hash_mismatches() const { return mismatches_; }
    // 1 equal on both sides, -1 different, 0 not decided yet, 2 passed without a comparison (the peer's never came)
    int hash_agreement(std::uint32_t frame) const;

    const Stats &stats() const { return stats_; }
    std::uint64_t last_rx_us() const { return last_rx_; }

private:
    static std::uint16_t hundredths(double ms) { return static_cast<std::uint16_t>(std::clamp(ms * 100.0, 0.0, 65535.0)); }
    static constexpr std::uint32_t kRing = 1024;  // frames of input and hash history
    struct Ring {
        PadInput in[kRing];
        std::uint32_t in_tag[kRing]{};  // frame + 1 when in[] holds that frame
        std::uint64_t hash[kRing]{};
        std::uint32_t hash_tag[kRing]{};
    };
    Header header(std::uint8_t type) const;
    std::uint8_t delay_wire() const;
    void send(const std::uint8_t *data, std::size_t bytes, const Addr *to = nullptr);
    void send_hello(std::uint64_t now, const Addr *to = nullptr);
    void send_ping(std::uint64_t now);
    void send_barrier(Barrier b, bool ack);
    void receive_barrier(const Barrier &b);
    void mismatch(std::uint32_t frame, std::uint64_t local, std::uint64_t remote);
    void send_reject(const Addr &to, std::uint8_t why);
    void receive_hash(std::uint32_t frame, std::uint64_t hash);
    void compare_hash(std::uint32_t frame);
    void fail(const char *reason, const std::string &text);
    void connect(std::uint64_t now);
    void note(const std::string &line) const;

    SessionConfig cfg_;
    Send send_;
    Log log_;
    bool keyed_ = false;
    std::uint8_t key_[16]{};
    Addr peer_;
    bool peer_known_ = false;
    std::uint32_t session_ = 0, peer_nonce_ = 0, seed_ = 0, peer_features_ = 0;
    std::uint64_t peer_build_ = 0;
    int decided_ = -1, peer_delay_setting_ = -1;
    bool connected_ = false, lost_ = false, peer_ended_ = false, sent_inputs_ = false, peer_sent_inputs_ = false, ack_pending_ = false;
    std::string fail_, lost_reason_;
    std::uint64_t start_ = 0, last_rx_ = 0, last_send_ = 0, last_hello_ = 0, last_ping_ = 0, connect_at_ = 0, last_wait_note_ = 0;
    Barrier barrier_, previous_barrier_;
    bool barrier_done_ = false;
    std::uint64_t barrier_until_ = 0, barrier_retry_ = 0;
    std::uint32_t base_ = 0, epoch_ = 0;
    Ring local_, remote_;
    std::uint32_t local_max_ = 0, remote_contig_ = 0, peer_ack_ = 0, peer_frame_ = 0;
    std::int8_t lead_ = 0, peer_lead_ = 0;
    std::uint16_t period_ = 0, peer_period_ = 0, again_ = 0, peer_again_ = 0;
    std::uint32_t peer_lead_ack_ = 0, peer_lead_end_ = 0;
    std::uint32_t local_hash_max_ = 0, remote_hash_max_ = 0, compared_ = 0, mismatches_ = 0;
    std::deque<std::array<std::uint64_t, 3>> mismatch_queue_;
    Desync first_mismatch_;
    std::int8_t verdict_[kRing]{};
    std::uint32_t verdict_tag_[kRing]{};
    float rtt_[32]{};
    std::uint32_t nrtt_ = 0, peer_ping_us_ = 0, strangers_ = 0;
    std::uint64_t peer_ping_rx_ = 0;
    Stats stats_;
};

}
