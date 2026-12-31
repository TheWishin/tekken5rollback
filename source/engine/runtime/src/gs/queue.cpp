// Modified by the Rollback project on 2026-12-30. Based on Tekken 5 Native Recomp v0.2.0 patches 0032,0033,0039 to ps2-web-recomp (Apache-2.0).
#include "queue.hpp"
#include "gs.hpp"
#include "redo.hpp"
#include "ps2/rollback.hpp"
#include "ps2/system.hpp"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/threading.h>
#elif defined(__linux__)
#include <ctime>
#include <linux/futex.h>
#include <sys/syscall.h>
#include <unistd.h>
#else
#include <chrono>
#include <thread>
#endif

namespace ps2::gs::queue {

constinit thread_local Role g_role = Role::Emulation;

namespace {

constexpr std::uint64_t align16(std::uint64_t n) { return (n + 15) & ~15ull; }

Ring g_render, g_vu;
std::atomic<std::uint64_t> g_waited_us[3] = {};

// The emulation thread's side of redo.hpp.
std::uint64_t g_newest = 0;  // the newest frame that was sent to be shown
bool g_telling = false, g_told = false, g_unseen = false;

struct WaitTimer {
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    ~WaitTimer() {
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
        g_waited_us[static_cast<int>(g_role)].fetch_add(static_cast<std::uint64_t>(us), std::memory_order_relaxed);
    }
};

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
void futex_wait(std::atomic<std::uint32_t> &word, std::uint32_t seen, int timeout_ms) {
    timespec limit{timeout_ms / 1000, static_cast<long>(timeout_ms % 1000) * 1000000L};
    syscall(SYS_futex, reinterpret_cast<std::uint32_t *>(&word), FUTEX_WAIT_PRIVATE, seen, timeout_ms < 0 ? nullptr : &limit, nullptr, 0);
}

void futex_wake(std::atomic<std::uint32_t> &word) { syscall(SYS_futex, reinterpret_cast<std::uint32_t *>(&word), FUTEX_WAKE_PRIVATE, INT_MAX, nullptr, nullptr, 0); }
#endif

}

#ifdef __EMSCRIPTEN__
EM_ASYNC_JS(void, ps2_wait_async, (std::atomic<std::uint32_t> *word, std::uint32_t seen, int timeout_ms), {
    const result = Atomics.waitAsync(HEAP32, word >> 2, seen, timeout_ms);
    if (result.async) await result.value;
});
#endif

double waited_ms(Role role) { return static_cast<double>(g_waited_us[static_cast<int>(role)].load(std::memory_order_relaxed)) / 1000.0; }

void wait(std::atomic<std::uint32_t> &value, std::uint32_t seen) {
    const WaitTimer timer;
#ifdef __EMSCRIPTEN__
    emscripten_futex_wait(&value, seen, INFINITY);
#elif defined(__linux__)
    futex_wait(value, seen, -1);
#else
    value.wait(seen);
#endif
}

void notify(std::atomic<std::uint32_t> &value) {
#ifdef __EMSCRIPTEN__
    emscripten_futex_wake(&value, INT_MAX);
#elif defined(__linux__)
    futex_wake(value);
#else
    value.notify_all();
#endif
}

// PS2_QUEUE_WAKE_BYTES=<n>: how much transfer data may wait for a sleeping consumer (0: wake for every message, as
// before; measuring only).
std::uint64_t wake_bytes() {
    static const std::uint64_t bytes = [] {
        const char *text = std::getenv("PS2_QUEUE_WAKE_BYTES");
        return text && *text ? std::strtoull(text, nullptr, 10) : 64u * 1024u;
    }();
    return bytes;
}

Ring &render() { return g_render; }
Ring &vu() { return g_vu; }

Ring &outbox() {
    if (g_role == Role::Emulation && g_vu.active()) return g_vu;
    return g_render;
}

bool active() { return g_render.active(); }
bool vu_active() { return g_vu.active(); }
bool &vu_renders() {
    static bool on = false;
    return on;
}

void post(Type type, std::uint32_t arg0, std::uint32_t arg1, const void *data, std::uint32_t bytes) { outbox().post(type, arg0, arg1, data, bytes); }

void Ring::start(std::size_t capacity) {
    buffer_ = std::make_unique<std::uint8_t[]>(capacity);
    capacity_ = capacity;
}

void Ring::post(Type type, std::uint32_t arg0, std::uint32_t arg1, const void *data, std::uint32_t bytes) {
    if (this == &g_vu && rollback::silent()) {
        if (type == kDownload || type == kDownloadAsync) {
            halt("rollback: renderer read in a repeated frame");
            return;  // let the waiting caller finish
        }
        if (!g_telling && type != kVuFence && type != kStop && type != kState) return;  // nobody follows: the frame was shown before
    }
    const std::uint64_t need = sizeof(Header) + align16(bytes);
    std::uint64_t head = head_.load(std::memory_order_relaxed);
    for (;;) {
        const std::uint64_t pos = head % capacity_;
        const std::uint64_t pad = pos + need > capacity_ ? capacity_ - pos : 0;
        const std::uint32_t seen = freed_.load(std::memory_order_acquire);
        if (head + pad + need - tail_.load(std::memory_order_acquire) <= capacity_) {
            if (pad) {
                const Header wrap{kWrap, 0, 0, 0};
                std::memcpy(buffer_.get() + pos, &wrap, sizeof wrap);
                head += pad;
            }
            break;
        }
        producer_waiting_.store(1);
        wake_consumer();  // it may sleep on transfer data that never reached the wake threshold (a small ring)
        if (head + pad + need - tail_.load() > capacity_) wait(freed_, seen);
        producer_waiting_.store(0);
    }
    std::uint8_t *at = buffer_.get() + head % capacity_;
    const Header h{type, bytes, arg0, arg1};
    std::memcpy(at, &h, sizeof h);
    if (bytes) std::memcpy(at + sizeof h, data, bytes);
    head_.store(head + need);
    messages_.store(messages_.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    const std::uint64_t used = head + need - tail_.load(std::memory_order_relaxed);
    if (used > peak_.load(std::memory_order_relaxed)) peak_.store(used, std::memory_order_relaxed);
    // A consumer that is faster than its producer empties the ring after every message and goes to sleep, and waking
    // it is a system call: in a Tag fight about 1,400 of them a frame on the EE thread, 6 % of its time. Transfer data
    // (GIF and VIF1 packets) therefore wakes a sleeping consumer only once wake_bytes() of it wait; every other message
    // (VBlank, present, fence, reset, state, stop...) wakes it at once, and those are what anybody ever waits for.
    // The consumers sleep with a time limit, and the guest sees none of this: its timeline is the EE thread's alone.
    const bool transfer = type == kGif || type == kVif1 || type == kVif1Write;
    if (!transfer || used >= wake_bytes() || used >= capacity_ / 4) wake_consumer();
}

bool Ring::peek(Header &header, const std::uint8_t *&payload) {
    std::uint64_t tail = tail_.load(std::memory_order_relaxed);
    const std::uint64_t head = head_.load(std::memory_order_acquire);
    while (tail != head) {
        const std::uint64_t pos = tail % capacity_;
        std::memcpy(&header, buffer_.get() + pos, sizeof header);
        if (header.type != kWrap) {
            payload = buffer_.get() + pos + sizeof header;
            return true;
        }
        tail += capacity_ - pos;
        tail_.store(tail, std::memory_order_release);
    }
    return false;
}

void Ring::pop(const Header &header) {
    tail_.store(tail_.load(std::memory_order_relaxed) + sizeof(Header) + align16(header.bytes), std::memory_order_release);
    freed_.fetch_add(1);
    // Only the producer clears its flag: cleared here, for a pop it had already seen, it could go back to sleep with
    // nobody left to wake it.
    if (producer_waiting_.load()) notify(freed_);
}

void Ring::wake() {
    posted_.fetch_add(1);
    wake_consumer();
}

// wait_for_work() sleeps on the condition variable where there is no futex with a timeout, so that is what has to be
// notified there: notifying the atomic left the consumer asleep until its timeout.
void Ring::wake_consumer() {
    if (!consumer_waiting_.exchange(0)) return;
    // Counted only after the flag was cleared. The notice may be for a message the consumer has already taken, and reach
    // it as it goes to sleep again: the count it read before then no longer matches, so it does not sleep with the flag
    // cleared, which would leave the next message unannounced.
    posted_.fetch_add(1);
#if !defined(__EMSCRIPTEN__) && !defined(__linux__)
    std::lock_guard<std::mutex> lock(wake_mutex_);
    wake_cv_.notify_all();
#else
    notify(posted_);
#endif
}

void Ring::wait_for_work(int timeout_ms) {
    const std::uint32_t seen = posted_.load();
    consumer_waiting_.store(1);
    if (head_.load() != tail_.load()) {
        consumer_waiting_.store(0);
        return;
    }
    const WaitTimer timer;
#ifdef __EMSCRIPTEN__
    if (emscripten_is_main_browser_thread()) ps2_wait_async(&posted_, seen, timeout_ms);
    else emscripten_futex_wait(&posted_, seen, timeout_ms);
#elif defined(__linux__)
    futex_wait(posted_, seen, timeout_ms);
#else
    std::unique_lock<std::mutex> lock(wake_mutex_);
    const auto woken = [&] { return posted_.load() != seen || head_.load() != tail_.load(); };
    if (timeout_ms < 0) wake_cv_.wait(lock, woken);
    else wake_cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms), woken);
    consumer_waiting_.store(0);
#endif
}


void frame(std::uint64_t f) {
    if (!redo::on()) return;
    redo::Mode mode = redo::kLive;
    // The last frame run again used to be drawn as well, so its picture could be shown corrected. That was a second whole
    // picture within one frame's time: 4-5 % of a match's pictures came over 20 ms after the one before. Left out, the next
    // picture shown is the one drawn before the correction and the corrected fight is seen one frame later: 0.4-1.5 %.
    static const bool redraw = [] { const char *v = std::getenv("PS2G_RB_REDRAW"); return v && *v == '1'; }();
    if (rollback::silent()) mode = f < g_newest || !redraw ? redo::kSkip : redo::kRedraw;
    else g_newest = f;
    g_telling = g_told = true;
    g_unseen = mode == redo::kSkip;
    g_vu.post(kFrame, mode, 0, &f, sizeof f);
}

bool frame_unseen() { return g_telling && g_unseen && rollback::silent(); }

void frame_done() {
    if (g_telling && !g_told) end_frames();
    g_told = false;
}

void go_back(std::uint64_t f) {
    if (!g_telling) return;
    // What is queued is still drawn and shown, wrong guess or not: a picture left out is a visible stop, and the fields of an
    // interlaced game lose their order. The renderer has time for it while the frames run again.
    g_vu.post(kBack, 0, 0, &f, sizeof f);
}

void end_frames() {
    if (!g_telling) return;
    g_telling = false;
    const std::uint64_t f = 0;
    g_vu.post(kFrame, redo::kIdle, 0, &f, sizeof f);
}

}

namespace ps2::rollback {
void keep_output() { gs::redo::enable(); }
void show(std::uint64_t frame) { gs::queue::frame(frame); }
void report_output() { gs::redo::report(); }
}
