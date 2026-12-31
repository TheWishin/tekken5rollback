// SPDX-License-Identifier: GPL-3.0-or-later
#include "rollback_driver.hpp"

#include "ps2/system.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <utility>

namespace net {
namespace rb = ps2::rollback;
using namespace std::chrono_literals;

RollbackDriver::Result RollbackDriver::fail(const char *why) {
    error_ = why;
    rb::new_fight();
    return Result::failed;
}

bool RollbackDriver::stopped() {
    return (hooks_.closing && hooks_.closing()) || peer_->lost() || peer_->hash_mismatches();
}

bool RollbackDriver::settle(std::uint32_t frame) {
    peer_->send_now();
    const auto settings = frame && hooks_.result_settings ? hooks_.result_settings() : hooks_.settings;
    return peer_->barrier(frame, slot(frame).hash, settings ^ ((first_ << 8) | delay_), frame ? 30000 : 240000) &&
           peer_->hash_agreement(frame) == 1 && !peer_->hash_mismatches();
}

void RollbackDriver::publish(std::uint32_t frame) {
    parts_[published_++ % parts_.size()] = {frame + 1, slot(frame).parts};
    peer_->push_hash(frame, slot(frame).hash);
    if (hooks_.confirmed) hooks_.confirmed(frame, slot(frame).hash);
}

void RollbackDriver::write_trace() const {
    if (trace_path_.empty()) return;
    std::FILE *out = std::fopen(trace_path_.c_str(), "w");
    if (!out) return;
    std::fputs("frame,at_ms,busy_ms,idle_ms,stalled_ms,next_ms,ahead,period_ms,peer_period_ms,replayed,unconfirmed\n", out);
    unsigned before = 0;
    for (const Traced &t : trace_) {
        std::fprintf(out, "%u,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%u,%u\n", t.frame, t.at, t.busy, t.idle, t.stalled, t.next, t.ahead, t.period, t.peer_period, t.replayed - before, t.unconfirmed);
        before = t.replayed;
    }
    std::fclose(out);
}

std::string RollbackDriver::parts(std::uint32_t frame) const {
    for (const auto &[tag, text] : parts_)
        if (tag == frame + 1) return text;
    return "";
}

void RollbackDriver::sleep_until(Clock::time_point at) const {
    if (hooks_.sleep_until) hooks_.sleep_until(at);
    else std::this_thread::sleep_until(at);
}

// What the frames do is thrown away: going back to the first one is part of the measurement and of every correction. The state
// after it has to be the one before it, or this PC would leave the other at its first correction.
RollbackDriver::Result RollbackDriver::rehearse(const Hooks &hooks, Frame first) {
    if (!rehearsed_) {
        *this = RollbackDriver{};
        hooks_ = hooks;
        if (!first.live || !hooks_.match || !rb::init()) return fail("this PC cannot go back in time");
        first_ = ps2::frame_count();
        rb::new_fight(hooks_.state);
        if (!rb::save(first_)) return fail("snapshot failed");
        rehearsal_hash_ = rb::hash();
        rb::set_silent(true);
        rb::set_pads({});
        start_ = Clock::now();
        rehearsed_ = 1;
        return Result::running;
    }
    if (hooks_.closing && hooks_.closing()) return fail("closed");
    const auto match = hooks_.match(static_cast<std::uint32_t>(ps2::frame_count()));
    if (!rb::save(ps2::frame_count())) return fail("snapshot failed");
    rb::hash();
    if (rehearsed_++ < kRehearsal && !match.finished) {
        rb::set_pads(match.scripted);
        return Result::running;
    }
    const auto frames = static_cast<double>(ps2::frame_count() - first_);
    if (!rb::rewind(first_)) return fail("the first live frame cannot be restored");
    again_ms_ = std::max(0.01, std::chrono::duration<double, std::milli>(Clock::now() - start_).count() / frames);
    // Read the whole machine again, not the kept copy.
    rb::new_fight(hooks_.state);
    if (!rb::save(first_) || rb::hash() != rehearsal_hash_) return fail("the first live frame was not restored exactly");
    return Result::finished;
}

RollbackDriver::Result RollbackDriver::begin(Transport &peer, unsigned delay, Hooks hooks, Frame first) {
    const double again = again_ms_;
    *this = RollbackDriver{};
    again_ms_ = again;
    peer_ = &peer;
    delay_ = delay;
    if (const char *to = std::getenv("PS2G_NET_STATE_DUMP")) dump_ = to;
    if (const char *to = std::getenv("PS2G_NET_TRACE")) trace_path_ = to;
    first_ = ps2::frame_count();
    hooks_ = std::move(hooks);
    if (!hooks_.hash_every || delay > kMaxDelay || !first.live || !hooks_.sample || !hooks_.match || !rb::init())
        return fail("invalid fight setup");
    rb::new_fight(hooks_.state);
    peer_->set_input_base(delay_);
    return boundary(0, first);
}

RollbackDriver::Result RollbackDriver::step() {
    const auto f = static_cast<std::uint32_t>(ps2::frame_count() - first_);
    return boundary(f, hooks_.match(static_cast<std::uint32_t>(ps2::frame_count())));
}

// Compares the pads that have arrived with the ones the frames ran with. The first wrong one: the machine goes back there and its
// frame starts again (corrected: the caller returns, the next boundaries are silent until the present).
RollbackDriver::Checked RollbackDriver::check(std::uint32_t f, bool finished) {
    while (confirmed_ < std::min(f, peer_->remote_contig())) {
        const auto k = confirmed_;
        PadInput actual;
        if (!peer_->remote(k, &actual)) return fail("remote history expired"), Checked::failed;
        actual.buttons &= hooks_.keys;
        if (slot(k).match.live && !(slot(k).remote == actual)) {
            if (!slot(k).kept || !rb::rewind(first_ + k)) return fail("rollback history expired"), Checked::failed;
            ++rollbacks_;
            deepest_ = std::max(deepest_, f - k);
            rb::set_silent(true);
            return Checked::corrected;
        }
        if (slot(k).match.live)
            for (int i = 0; i < 2; ++i) pad_frames_[i] += slot(k).active[i];
        // Only publish states whose complete input prefix has been checked.
        ++confirmed_;
        if (confirmed_ % hooks_.hash_every == 0 || (finished && confirmed_ == f)) publish(confirmed_);
    }
    return Checked::good;
}

// Waits until this frame is due, then reads this player's pad. A pad of the peer that arrives meanwhile and proves a frame wrong
// is acted on at once: the frames run again in time that would be spent waiting.
RollbackDriver::Checked RollbackDriver::read_pad(std::uint32_t f) {
    using ms = std::chrono::duration<double, std::milli>;
    const auto from = Clock::now();
    const auto waited = [&] { idle_ms_ += ms(Clock::now() - from).count(); };
    constexpr auto kFine = 1500us;  // the last stretch belongs to the precise sleep
    for (auto now = from; now + kFine < due_; now = Clock::now()) {
        const auto left = std::chrono::duration_cast<std::chrono::microseconds>(due_ - now - kFine).count();
        peer_->wait_remote_us(std::max(confirmed_, peer_->remote_contig()), static_cast<std::uint32_t>(left) + 1);
        if (stopped()) break;
        if (const auto c = check(f, false); c != Checked::good) return waited(), c;
    }
    sleep_until(due_);
    waited();
    const auto now = Clock::now();
    double busy = 0;
    if (f) {
        const double wall = ms(now - read_at_).count() - stall_ms_;
        const auto smooth = [](double &mean, double x) { mean = mean > 0 ? mean + (std::clamp(x, 0., 200.) - mean) / 32 : x; };
        smooth(busy_ms_, busy = wall - idle_ms_);
        // Frame time without what this side gave away for the peer. After a hiccup the next frames are shorter, so a PC that
        // keeps up comes out at one frame, whatever its single frames look like.
        smooth(period_ms_, wall - std::min(extra_ms_, idle_ms_));
    }
    read_at_ = now;
    const double idle = std::exchange(idle_ms_, 0.), stalled = std::exchange(stall_ms_, 0.);
    // The peer's newest pad belongs to the frame it is at, plus the delay.
    const auto theirs = peer_->peer_frame();
    const int lead = static_cast<int>(f) - (static_cast<int>(theirs) - 1 - static_cast<int>(delay_));
    if (theirs > delay_) pace_.sample(f, lead, peer_->peer_lead());
    peer_->set_lead(lead);
    peer_->set_period(period_ms_);
    auto input = hooks_.sample(f);
    input.buttons &= hooks_.keys;
    peer_->set_local(f + delay_, input);
    // Lost time is not made up for by a rush: the peer is asked to wait instead.
    if (now - due_ > 50ms) due_ = now;
    const double next = pace_.next_ms(f, peer_->rtt_ms(), peer_->peer_period_ms());
    extra_ms_ = next - Pace::kFrameMs;
    due_ += std::chrono::duration_cast<Clock::duration>(ms(next));
    if (!trace_path_.empty())
        trace_.push_back({static_cast<float>(ms(now - start_).count()), static_cast<float>(busy), static_cast<float>(idle), static_cast<float>(stalled), static_cast<float>(next),
                          static_cast<float>(pace_.ahead()), static_cast<float>(period_ms_), static_cast<float>(peer_->peer_period_ms()), f, replayed_, f - confirmed_});
    return Checked::good;
}

RollbackDriver::Result RollbackDriver::boundary(std::uint32_t f, Frame match) {
    if (stopped()) return fail("session lost or desynchronized");
    Slot &s = slot(f);
    // A guessed knock-out that did not happen, or one the guess had missed.
    if (rb::silent() && f <= present_ && s.match.live != match.live) ++ends_corrected_;
    s.match = match;
    // Only a frame that starts with a guessed pad can be gone back to, and only a published frame needs its hash.
    const bool published = f % hooks_.hash_every == 0 || match.finished || !dump_.empty();
    s.kept = published || peer_->remote_contig() <= f;
    if (s.kept && !rb::save(first_ + f)) return fail("snapshot failed");
    ++(s.kept ? saved_ : unsaved_);
    if (published) {
        s.hash = rb::hash();  // state after inputs [0,f), before applying f
        s.parts = rb::parts();
    }
    // For tests: the state of every frame, the last one of a frame that ran again (tests/net/state_diff.py).
    if (!dump_.empty()) {
        const auto name = [this](std::uint32_t n) { return dump_ + "." + std::to_string(n); };
        const bool memory = f % hooks_.hash_every == 0;
        rb::dump_state(name(f), memory);
        if (memory && f >= 6 * hooks_.hash_every) std::remove((name(f - 6 * hooks_.hash_every) + ".ram").c_str());  // 36 MB each
    }
    if (!f) {
        publish(0);
        if (!settle(0)) return fail("first fight frame differs or timed out");
        start_ = due_ = Clock::now();
    }
    if (rb::silent()) {
        ++replayed_;
        // A correction can end a match earlier than the speculative timeline.
        if (f < present_ && !match.finished) return apply(f);
    } else {
        present_ = f;
    }

    // Known mistakes first, then this frame's own pad (read once: a correction can come back here), then what arrived with it.
    const auto check_again = [&](Checked c, Result &r) {
        if (c == Checked::good) return false;
        r = c == Checked::failed ? Result::failed : apply(confirmed_);
        return true;
    };
    Result r{};
    if (check_again(check(f, match.finished), r)) return r;
    if (!match.finished && peer_->local_max() == f + delay_) {
        if (check_again(read_pad(f), r)) return r;
        if (check_again(check(f, false), r)) return r;
    }

    // Never outrun the oldest unconfirmed input by more than the snapshot window. At the end of the match every pad has to be
    // here. A correction can move the end earlier: then the peer never sends pads for the speculative tail, so what is here is
    // checked before anything is waited for.
    const auto need = match.finished ? f : (f >= kWindow ? f - kWindow + 1 : 0);
    if (confirmed_ < need) {
        const auto from = Clock::now();
        bool again = false;  // the machine is at an earlier frame, also when enough pads are confirmed by now
        while (!again && confirmed_ < need) {
            if (stopped()) return fail("missing remote input");
            // The transport ends this: when the peer's game is alive and does not move, and when it said its planned goodbye.
            peer_->wait_remote(confirmed_, UINT32_MAX);
            again = check_again(check(f, match.finished), r);
        }
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - from).count();
        stall_ms_ += ms;
        if (!match.finished) ++stalls_, stalled_ms_ += ms;
        if (again) return r;
    }
    rb::set_silent(false);
    if (match.finished) {
        end_ = Clock::now();
        write_trace();
        final_hash_ = s.hash;
        if (!settle(f)) return fail("final state differs or timed out");
        rb::new_fight();
        return Result::finished;
    }
    return apply(f);
}

RollbackDriver::Result RollbackDriver::apply(std::uint32_t f) {
    auto &s = slot(f);
    rb::Pads pads = s.match.scripted;
    std::uint32_t known = 0;
    if (s.match.live) {
        PadInput pair[2];
        const auto me = peer_->slot();
        if (!peer_->local(f, &pair[me])) return fail("local history expired");
        peer_->remote_or_predict(f, &pair[1 - me], &known);
        for (PadInput &p : pair) p.buttons &= hooks_.keys;
        s.remote = pair[1 - me];
        if (hooks_.rule) hooks_.rule(pair);
        for (int i = 0; i < 2; ++i) {
            s.active[i] = !(pair[i] == PadInput{});
            pads.buttons[i] = pair[i].buttons;
            std::copy_n(pair[i].axes, 4, pads.axes[i]);
        }
    }
    rb::set_pads(pads);
    rb::show(first_ + f);  // guessed or not: drawn at once
    return Result::running;
}

double RollbackDriver::fps() const {
    const double seconds = std::chrono::duration<double>(end_ - start_).count();
    return seconds > 0 ? confirmed_ / seconds : 0;
}
}
