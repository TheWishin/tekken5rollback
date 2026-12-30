// SPDX-License-Identifier: GPL-3.0-or-later
// See session.hpp. Ported from our Tekken 4 port (runtime/tekken4_net.cpp, MIT: see LICENSE-MIT-tekken4_net.txt).
#include "session.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace net {

namespace {
constexpr std::uint64_t kMs = 1000;  // microseconds

std::string hex64(std::uint64_t v) {
    char t[20];
    std::snprintf(t, sizeof t, "%016llx", static_cast<unsigned long long>(v));
    return t;
}
}

std::string addr_text(const Addr &a) {
    char t[40];
    std::snprintf(t, sizeof t, "%u.%u.%u.%u:%u", a.ip >> 24, (a.ip >> 16) & 255u, (a.ip >> 8) & 255u, a.ip & 255u, a.port);
    return t;
}

Session::Session(const SessionConfig &config, Send send, Log log) : cfg_(config), send_(std::move(send)), log_(std::move(log)) {
    if (!cfg_.nonce) cfg_.nonce = 1;
    if (cfg_.role == Role::host) {
        session_ = cfg_.session ? cfg_.session : 1;
        seed_ = cfg_.seed ? cfg_.seed : session_;
    }
    if (cfg_.delay_setting > static_cast<int>(kMaxDelay)) cfg_.delay_setting = kMaxDelay;
    if (!cfg_.key.empty()) {
        derive_key(cfg_.key.data(), cfg_.key.size(), key_);
        keyed_ = true;
    }
    peer_ = cfg_.peer;
    peer_known_ = cfg_.has_peer;
}

void Session::note(const std::string &line) const {
    if (log_) log_(line);
}

Header Session::header(std::uint8_t type) const {
    Header h;
    h.type = type;
    h.delay = static_cast<std::uint8_t>(std::max(0, decided_));
    h.slot = static_cast<std::uint8_t>(slot());
    h.session = session_;
    h.nonce = cfg_.nonce;
    return h;
}

std::uint8_t Session::delay_wire() const { return cfg_.role == Role::host && decided_ >= 0 ? static_cast<std::uint8_t>(decided_) : kNoDelay; }

void Session::send(const std::uint8_t *data, std::size_t bytes, const Addr *to) {
    if (!to) {
        if (!peer_known_) return;
        to = &peer_;
    }
    ++stats_.packets_out;
    stats_.bytes_out += bytes;
    if (send_) send_(data, bytes, *to);
}

void Session::send_hello(std::uint64_t now, const Addr *to) {
    Hello x;
    x.build = cfg_.build, x.game = cfg_.game, x.settings = cfg_.settings, x.seed = seed_, x.features = cfg_.features;
    x.delay_setting = cfg_.delay_setting < 0 ? kNoDelay : static_cast<std::uint8_t>(cfg_.delay_setting);
    std::uint8_t buf[kMaxPacket];
    send(buf, build_hello(buf, header(kHello), x, keyed_ ? key_ : nullptr), to);
    last_hello_ = now;
}

void Session::send_ping(std::uint64_t now) {
    Ping x;
    x.frame = local_max_;
    x.t_us = static_cast<std::uint32_t>(now);
    x.echo_us = peer_ping_us_;
    x.hold_us = peer_ping_us_ ? static_cast<std::uint32_t>(now - peer_ping_rx_) : 0u;
    x.delay = delay_wire();
    x.again = again_;
    std::uint8_t buf[kMaxPacket];
    send(buf, build_ping(buf, header(kPing), x, keyed_ ? key_ : nullptr));
    last_ping_ = last_send_ = now;
}

void Session::send_reject(const Addr &to, std::uint8_t why) {
    std::uint8_t buf[kMaxPacket];
    const auto n = build_reason(buf, header(kReject), why, keyed_ ? key_ : nullptr);
    // We may exit immediately on a mismatch. Give the peer the same reason even with loss.
    for (int i = 0; i < 3; ++i) send(buf, n, &to);
}

void Session::send_barrier(Barrier b, bool ack) {
    b.ack = ack ? 1 : 0;
    std::uint8_t buf[kMaxPacket];
    send(buf, build_barrier(buf, header(kBarrier), b, keyed_ ? key_ : nullptr));
}

void Session::begin_barrier(std::uint32_t frame, std::uint64_t state, std::uint64_t settings,
                            std::uint64_t now, std::uint32_t timeout_ms) {
    if (!connected() || lost_) return;
    previous_barrier_ = barrier_;
    barrier_ = {previous_barrier_.id + 1, frame, state, settings, 0};
    barrier_done_ = false;
    barrier_until_ = now + timeout_ms * kMs;
    barrier_retry_ = now + 20 * kMs;
    send_barrier(barrier_, false);
}

void Session::mismatch(std::uint32_t frame, std::uint64_t local, std::uint64_t remote) {
    if (!mismatches_) first_mismatch_ = {frame, local, remote};
    if (mismatches_ < 10) note("DESYNC at frame " + std::to_string(frame) + ": local state hash " + hex64(local) + ", peer " + hex64(remote));
    ++mismatches_;
    if (mismatch_queue_.size() < 64) mismatch_queue_.push_back({frame, local, remote});
}

void Session::receive_barrier(const Barrier &b) {
    // A delayed request may need a reply even after we have moved on. Earlier or
    // future requests cannot release this barrier. Early peers retry from tick().
    if (b.id != barrier_.id) {
        if (!b.ack && b.id == previous_barrier_.id) send_barrier(previous_barrier_, true);
        return;
    }
    if (!b.ack) send_barrier(barrier_, true);
    if (barrier_done_ || lost_) return;
    if (b.settings != barrier_.settings || b.frame != barrier_.frame || b.state != barrier_.state) {
        for (int i = 0; i < 3; ++i) send_barrier(barrier_, true);
        if (b.settings != barrier_.settings) lose("settings_mismatch", "the two match settings differ");
        else {
            if (!mismatches_) mismatch(barrier_.frame, barrier_.state, b.state);
            lose("desync", "local frame " + std::to_string(barrier_.frame) + ", peer frame " + std::to_string(b.frame));
        }
    } else if (b.ack) {
        // A match can end before the INPUT carrying its last hash makes it across.
        const auto i = b.frame % kRing;
        if (local_.hash_tag[i] == b.frame + 1 && local_.hash[i] == b.state) receive_hash(b.frame, b.state);
        // The peer saw our request. Repeat its reply before the caller can exit.
        barrier_done_ = true;
        for (int i = 0; i < 3; ++i) send_barrier(barrier_, true);
    }
}

// Every outstanding batch includes up to seven older inputs for redundancy.
void Session::send_inputs(std::uint64_t now) {
    if (!connected_ || lost_) return;
    Input x;
    x.epoch = epoch_;
    std::uint32_t first = peer_ack_;
    // An ACK with no outstanding input must not trigger another ACK forever at idle.
    if (first < local_max_ && local_max_ >= 8 && first > local_max_ - 8) first = local_max_ - 8;
    if (first < base_) first = std::min(base_, local_max_);
    std::uint32_t count = local_max_ > first ? local_max_ - first : 0;
    if (count > kMaxBatch) count = kMaxBatch;
    x.ack = remote_contig_;
    x.first = first;
    x.count = static_cast<std::uint8_t>(count);
    x.lead = lead_;
    x.delay = delay_wire();
    x.period = period_;
    for (std::uint32_t i = 0; i < count; ++i) x.in[i] = local_.in[(first + i) % kRing];
    // the latest pushed hashes (they are sparse: every N frames)
    std::uint32_t nh = 0;
    for (std::uint32_t back = 0, f = local_hash_max_; f > 0 && back < kRing && nh < kMaxHashes; --f, ++back)
        if (local_.hash_tag[(f - 1) % kRing] == f) x.hashes[nh++] = {f - 1, local_.hash[(f - 1) % kRing]};
    x.nhash = static_cast<std::uint8_t>(nh);
    std::uint8_t buf[kMaxPacket];
    send(buf, build_input(buf, header(kInput), x, keyed_ ? key_ : nullptr));
    last_send_ = now;
    ack_pending_ = false;
    sent_inputs_ = sent_inputs_ || count > 0;
}

void Session::receive_hash(std::uint32_t frame, std::uint64_t hash) {
    const auto i = frame % kRing;
    if (frame == UINT32_MAX || remote_.hash_tag[i] >= frame + 1) return;
    remote_.hash[i] = hash;
    remote_.hash_tag[i] = frame + 1;
    remote_hash_max_ = std::max(remote_hash_max_, frame + 1);
    compare_hash(frame);
}

// A missed UDP hash must not hold up later comparisons. Either side may arrive first.
void Session::compare_hash(std::uint32_t frame) {
    const auto i = frame % kRing;
    if (local_.hash_tag[i] != frame + 1 || remote_.hash_tag[i] != frame + 1 || verdict_tag_[i] == frame + 1) return;
    ++compared_;
    verdict_tag_[i] = frame + 1;
    verdict_[i] = local_.hash[i] == remote_.hash[i] ? 1 : -1;
    if (verdict_[i] < 0) mismatch(frame, local_.hash[i], remote_.hash[i]);
}

void Session::fail(const char *reason, const std::string &text) {
    if (!fail_.empty()) return;
    fail_ = reason;
    lost_ = true;
    note(std::string("cannot connect (") + reason + "): " + text);
}

void Session::lose(const char *reason, const std::string &text) {
    if (lost_) return;
    lost_reason_ = reason;
    lost_ = true;
    note(std::string("session over (") + reason + "): " + text);
}

void Session::connect(std::uint64_t now) {
    if (connected_) return;
    connected_ = true;
    connect_at_ = last_rx_ = now;
    char t[200];
    std::snprintf(t, sizeof t, "connected (%s), peer %s, session %08x, seed %08x%s", cfg_.role == Role::host ? "host, P1" : "join, P2", addr_text(peer_).c_str(), session_, seed(),
                  keyed_ ? ", packets authenticated" : "");
    note(t);
}

void Session::start(std::uint64_t now) {
    start_ = last_rx_ = now;
    if (cfg_.role == Role::join || peer_known_) send_hello(now);
}

void Session::on_packet(const std::uint8_t *data, std::size_t bytes, const Addr &from, std::uint64_t now) {
    Packet k;
    const Parse parsed = parse(data, bytes, keyed_ ? key_ : nullptr, k);
    const bool from_peer = peer_known_ && from == peer_;
    // Who may start, restart or cancel a session: with a key the tag proves it; without one, only the address given
    // to us (or, for a host that was given none, whoever comes first).
    const bool trusted = keyed_ || !cfg_.has_peer || from.ip == cfg_.peer.ip;
    if (parsed == Parse::other_version) {
        ++stats_.dropped;
        if (!connected_ && k.h.type == kHello && trusted)
            fail("version_mismatch", addr_text(from) + " speaks netplay protocol v" + std::to_string(k.h.ver) + ", this game v" + std::to_string(kNetVersion));
        return;
    }
    if (parsed != Parse::ok) {
        ++stats_.dropped;
        if (parsed == Parse::bad_tag && strangers_++ < 5) note("packet from " + addr_text(from) + " with a wrong authentication tag dropped");
        return;
    }
    const Header &h = k.h;
    if (h.slot == slot()) {  // never our own role: two hosts, two joiners, or an echo of our packets
        ++stats_.dropped;
        return;
    }
    if (h.type == kHello) {
        if ((!connected_ && !trusted) || (connected_ && !keyed_ && !from_peer) || (cfg_.role == Role::join && !h.session)) {
            ++stats_.dropped;
            return;
        }
        const Hello &x = k.hello;
        const char *why = nullptr;
        std::uint8_t code = 0;
        std::string text;
        if (x.game != cfg_.game) why = "game_mismatch", code = kRejectGame, text = addr_text(from) + " runs another game (" + hex64(x.game) + ", ours " + hex64(cfg_.game) + ")";
        else if (x.build && cfg_.build && x.build != cfg_.build)
            why = "build_mismatch", code = kRejectBuild, text = addr_text(from) + " runs a different build (build id " + hex64(x.build) + ", ours " + hex64(cfg_.build) + ")";
        else if (x.settings != cfg_.settings)
            why = "settings_mismatch", code = kRejectSettings, text = addr_text(from) + " has different session settings (" + hex64(x.settings) + ", ours " + hex64(cfg_.settings) + ")";
        if (why) {
            if (!connected_) {
                send_reject(from, code);
                fail(why, text);
            }
            return;
        }
        if (connected_ && h.nonce != peer_nonce_) {
            if (!peer_sent_inputs_ && !sent_inputs_) {
                note("the opponent's game was restarted before the match began (" + addr_text(from) + "); connecting to the new one");
                connected_ = false;
                peer_nonce_ = 0;
                start_ = now;  // the new game gets the whole time to answer
            } else {
                send_reject(from, kRejectSession);
                lose("peer_restarted", "the opponent's game restarted in the middle of the match");
                return;
            }
        }
        if (connected_) {
            last_rx_ = now;
            // A punching host can reach us while both our HELLOs were lost.
            // Repeat the session echo until it answers, without echoing forever.
            if (cfg_.role == Role::join) send_hello(now);
            else send_ping(now);
            return;
        }
        peer_build_ = x.build;
        peer_features_ = x.features;
        peer_delay_setting_ = x.delay_setting == kNoDelay ? -1 : x.delay_setting;
        if (cfg_.role == Role::host) {
            if (!peer_known_ || !from_peer || peer_nonce_ != h.nonce) note("peer " + addr_text(from) + " says hello");
            peer_ = from;
            peer_known_ = true;
            peer_nonce_ = h.nonce;
            send_hello(now);
            if (h.session == session_) connect(now);
        } else {
            session_ = h.session;
            seed_ = x.seed;
            peer_ = from;
            peer_known_ = true;
            peer_nonce_ = h.nonce;
            connect(now);
            send_hello(now);  // echoes the session: completes the host's handshake
        }
        return;
    }
    if (h.type == kReject) {
        if (!keyed_ && !(cfg_.has_peer ? from.ip == cfg_.peer.ip : from_peer)) return;
        if (connected_ && h.nonce != peer_nonce_) return;
        if (!connected_) {
            switch (k.reason) {
            case kRejectBuild: fail("build_mismatch", addr_text(from) + " refused us: it runs a different build"); break;
            case kRejectGame: fail("game_mismatch", addr_text(from) + " refused us: it runs another game"); break;
            case kRejectSettings: fail("settings_mismatch", addr_text(from) + " refused us: its session settings differ"); break;
            default: fail("rejected", addr_text(from) + " is playing another session"); break;
            }
        } else if (k.reason == kRejectSession) lose("peer_restarted", "the opponent's game no longer knows this session");
        return;
    }
    if (!session_ || h.session != session_) {
        ++stats_.dropped;
        return;
    }
    if (!connected_) {
        // The joiner's session echo was lost, but its packets carry our session id. Only after a checked HELLO.
        if (cfg_.role != Role::host || h.type == kBye || !peer_nonce_ || h.nonce != peer_nonce_ || (!keyed_ && !from_peer)) return;
        connect(now);
    }
    if (h.nonce != peer_nonce_) {
        ++stats_.dropped;
        return;
    }
    if (!from_peer) {
        if (strangers_++ < 5) note("the peer's address changed from " + addr_text(peer_) + " to " + addr_text(from) + ": following it");
        peer_ = from;
    }
    ++stats_.packets_in;
    stats_.bytes_in += bytes;
    last_rx_ = now;
    if (h.type == kBye) {
        switch (k.reason) {
        case kByeEnd:
            if (!peer_ended_) note("the opponent's game reached the session's end");
            peer_ended_ = true;
            break;
        case kByeDesync:
            if (!mismatches_ && k.desync.local != k.desync.remote)
                mismatch(k.desync.frame, k.desync.remote, k.desync.local);
            lose("peer_desync", "the opponent's game found the two games out of sync and left");
            break;
        case kByeError: lose("peer_error", "the opponent's game stopped with an error"); break;
        default: lose("peer_quit", "the opponent left (its game was closed)"); break;
        }
        return;
    }
    // A late INPUT must not report the same divergence again after a desync BYE.
    if (lost_) return;
    if (h.type == kBarrier) return receive_barrier(k.barrier);
    if (h.type == kPing) {
        const Ping &x = k.ping;
        if (x.echo_us) {
            const std::uint32_t rtt_us = static_cast<std::uint32_t>(now) - x.echo_us - x.hold_us;
            if (rtt_us < 2000000u) rtt_[nrtt_++ % 32] = static_cast<float>(rtt_us) / 1000.0f;
        }
        peer_ping_us_ = x.t_us;
        peer_ping_rx_ = now;
        if (x.again) peer_again_ = x.again;
        // PING has no input epoch. An old match's late ping must not set the
        // frame advantage for a rematch whose rollback timeline starts at zero.
        if (!epoch_) peer_frame_ = std::max(peer_frame_, x.frame);
        if (x.delay != kNoDelay && cfg_.role == Role::join && decided_ < 0) decided_ = x.delay;
        return;
    }
    const Input &x = k.input;
    // The peer sends what we have not acknowledged: a batch far beyond that is not from this game.
    if (x.epoch != epoch_ || x.first > remote_contig_ + kRing / 2) return;
    if (x.count) peer_sent_inputs_ = ack_pending_ = true;
    if (x.ack > peer_ack_) peer_ack_ = std::min(x.ack, local_max_);
    // Both fields never go back at the sender. Jitter can deliver an older packet after a newer one: its inputs and
    // hashes still count, its lead does not.
    const std::uint32_t end = x.first + x.count;
    if (!(x.ack < peer_lead_ack_ || end < peer_lead_end_)) peer_lead_ = x.lead, peer_period_ = x.period;
    peer_lead_ack_ = std::max(peer_lead_ack_, std::min(x.ack, local_max_));
    peer_lead_end_ = std::max(peer_lead_end_, end);
    peer_frame_ = std::max(peer_frame_, end);
    if (x.delay != kNoDelay && cfg_.role == Role::join && decided_ < 0) decided_ = x.delay;
    for (std::uint32_t i = 0; i < x.count; ++i) {
        const std::uint32_t f = x.first + i;
        if (f < remote_contig_ || f >= remote_contig_ + kRing / 2) continue;
        remote_.in[f % kRing] = x.in[i];
        remote_.in_tag[f % kRing] = f + 1;
    }
    while (remote_.in_tag[remote_contig_ % kRing] == remote_contig_ + 1) ++remote_contig_;
    // Hashes are packed newest first. Report the earliest divergence in this batch first.
    // A state needs our inputs too, so its frame cannot be far beyond them.
    for (std::uint32_t i = x.nhash; i > 0; --i)
        if (x.hashes[i - 1].frame <= local_max_ + kRing / 2) receive_hash(x.hashes[i - 1].frame, x.hashes[i - 1].hash);
}

void Session::tick(std::uint64_t now) {
    if (!fail_.empty() || lost_) return;
    if (!connected_) {
        if ((cfg_.role == Role::join || peer_known_) && now - last_hello_ >= 100 * kMs) send_hello(now);
        if (now - last_wait_note_ >= 5000 * kMs) {
            last_wait_note_ = now;
            if (now - start_ >= 4000 * kMs) note("waiting for the opponent's game to answer (" + std::to_string((now - start_) / 1000000u) + " s)...");
        }
        if (cfg_.connect_timeout_s > 0 && now - start_ >= static_cast<std::uint64_t>(cfg_.connect_timeout_s) * 1000000u)
            fail("no_peer", "no answer from the opponent's game within " + std::to_string(cfg_.connect_timeout_s) + " s");
        return;
    }
    // Keep sampling RTT during a fight and keep the socket open during boot and rematch selection.
    const std::uint64_t every = now - connect_at_ < 3000 * kMs ? 50 * kMs : 200 * kMs;
    if (now - last_ping_ >= every) send_ping(now);
    if (barrier_.id && !barrier_done_) {
        if (now >= barrier_until_) return lose("timeout", "the opponent did not reach the same match boundary");
        if (now >= barrier_retry_) {
            send_barrier(barrier_, false);
            barrier_retry_ = now + 20 * kMs;
        }
    }
    // inputs again while the peer has not acknowledged everything (lost packets); an acknowledgement it waits for
    if (peer_ack_ < local_max_ && now - last_send_ >= 15 * kMs) {
        send_inputs(now);
        ++stats_.resends;
    } else if (ack_pending_ && now - last_send_ >= 30 * kMs) send_inputs(now);
    if (!peer_ended_ && cfg_.timeout_s > 0 && now - last_rx_ >= static_cast<std::uint64_t>(cfg_.timeout_s) * 1000000u)
        lose("peer_timeout", "nothing from the opponent's game for " + std::to_string(cfg_.timeout_s) + " s");
}

void Session::bye(std::uint8_t reason) {
    if (!connected_) return;
    if (reason == kByeEnd && barrier_done_) send_barrier(barrier_, true);
    std::uint8_t buf[kMaxPacket];
    const std::size_t n = build_reason(buf, header(kBye), reason, keyed_ ? key_ : nullptr, first_mismatch_);
    for (int i = 0; i < 3; ++i) send(buf, n);
}

int Session::rtt_ms(int *samples) const {
    const std::uint32_t n = std::min<std::uint32_t>(nrtt_, 32);
    if (samples) *samples = static_cast<int>(n);
    if (!n) return -1;
    float v[32];
    std::memcpy(v, rtt_, sizeof(float) * n);
    std::sort(v, v + n);
    return static_cast<int>(v[n / 2] + 0.5f);
}

void Session::decide_delay(int frames, std::uint64_t now) {
    if (cfg_.role != Role::host || decided_ >= 0) return;
    decided_ = std::clamp(frames, 0, static_cast<int>(kMaxDelay));
    if (connected_ && !lost_) send_ping(now);
}

void Session::set_input_base(std::uint32_t base) {
    // Absolute game frames can be arbitrarily far past boot. A new epoch also
    // discards delayed pads beyond the previous match's last simulated frame.
    ++epoch_;
    local_ = Ring{};
    remote_ = Ring{};
    std::fill_n(verdict_tag_, kRing, 0u);
    local_hash_max_ = remote_hash_max_ = 0;
    base_ = local_max_ = remote_contig_ = peer_ack_ = peer_frame_ = base;
    lead_ = peer_lead_ = 0;
    period_ = peer_period_ = 0;
    peer_lead_ack_ = peer_lead_end_ = 0;
    ack_pending_ = false;
}

void Session::set_local(std::uint32_t frame, const PadInput &input, std::uint64_t now) {
    if (frame + 1 > local_max_) {
        for (std::uint32_t g = local_max_; g <= frame; ++g) {  // a gap (never expected) holds this input
            local_.in[g % kRing] = input;
            local_.in_tag[g % kRing] = g + 1;
        }
        local_max_ = frame + 1;
    }
    send_inputs(now);
}

bool Session::local(std::uint32_t frame, PadInput *out) const {
    if (frame < base_) { *out = PadInput{}; return true; }
    if (local_.in_tag[frame % kRing] != frame + 1) return false;
    *out = local_.in[frame % kRing];
    return true;
}

bool Session::remote(std::uint32_t frame, PadInput *out) const {
    if (frame < base_) { *out = PadInput{}; return true; }
    if (frame >= remote_contig_ || remote_.in_tag[frame % kRing] != frame + 1) return false;
    *out = remote_.in[frame % kRing];
    return true;
}

bool Session::remote_or_predict(std::uint32_t frame, PadInput *out) const {
    *out = PadInput{};
    if (remote(frame, out)) return true;
    // Never borrow a future input: the last confirmed one at or before the frame is held.
    if (remote_contig_ > 0 && remote_contig_ <= frame) {
        const std::uint32_t last = remote_contig_ - 1u;
        if (remote_.in_tag[last % kRing] == last + 1) *out = remote_.in[last % kRing];
    }
    return false;
}

void Session::set_lead(int lead) { lead_ = static_cast<std::int8_t>(std::clamp(lead, -100, 100)); }

void Session::push_hash(std::uint32_t frame, std::uint64_t hash) {
    const std::uint32_t i = frame % kRing;
    local_.hash[i] = hash;
    local_.hash_tag[i] = frame + 1;
    if (frame + 1 > local_hash_max_) local_hash_max_ = frame + 1;
    compare_hash(frame);
}

bool Session::take_mismatch(std::uint32_t *frame, std::uint64_t *local, std::uint64_t *remote) {
    if (mismatch_queue_.empty()) return false;
    *frame = static_cast<std::uint32_t>(mismatch_queue_.front()[0]);
    *local = mismatch_queue_.front()[1];
    *remote = mismatch_queue_.front()[2];
    mismatch_queue_.pop_front();
    return true;
}

int Session::hash_agreement(std::uint32_t frame) const {
    const std::uint32_t i = frame % kRing;
    if (verdict_tag_[i] == frame + 1) return verdict_[i];
    const auto latest = std::max(local_hash_max_, remote_hash_max_);
    return frame < latest && latest - frame > kRing ? 2 : 0;
}

}
