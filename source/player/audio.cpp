// SPDX-License-Identifier: GPL-3.0-or-later
// Like host/play/sound.cpp, correct clock drift at the resampler, never in the guest.
#include "audio.hpp"
#include "settings.hpp"

#include <ps2/system.hpp>
#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace ps2g {
namespace {

// Optional test tap before gain. The Windows host and RIFF PCM are both little-endian.
struct Wave {
    FILE *file = nullptr;
    std::uint32_t bytes = 0;

    bool header() {
        unsigned char h[44] = {'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',
                               16,0,0,0,1,0,2,0,0x80,0xbb,0,0,0,0xee,2,0,4,0,16,0,'d','a','t','a'};
        const std::uint32_t size = 36 + bytes;
        std::memcpy(h + 4, &size, 4);
        std::memcpy(h + 40, &bytes, 4);
        return std::fseek(file, 0, SEEK_SET) == 0 && std::fwrite(h, 1, sizeof h, file) == sizeof h;
    }
    void open() {
        const wchar_t *path = _wgetenv(L"PS2G_WAV");
        if (!path || !*path) return;
        file = _wfopen(path, L"wb");
        if (!file || !header()) {
            std::puts("[audio] cannot open WAV capture");
            if (file) std::fclose(file);
            file = nullptr;
        }
    }
    void close() {
        if (!file) return;
        const bool ok = header();
        if (std::fclose(file) || !ok) std::puts("[audio] cannot finalize WAV capture");
        file = nullptr;
    }
    void append(const std::vector<std::int16_t> &samples) {
        if (!file) return;
        const auto n = samples.size() * 2;
        if (n > UINT32_MAX - 36 - bytes || std::fwrite(samples.data(), 1, n, file) != n) {
            std::puts("[audio] WAV capture full or write failed");
            close();
        } else {
            bytes += static_cast<std::uint32_t>(n);
        }
    }
};

}

struct Audio::Impl {
    // The emulation thread owns the current SPU frame and the test tap. The
    // device thread owns all SDL stream operations, including slow reopens.
    std::vector<std::int16_t> frame, pending;
    Wave wav;
    std::thread worker;
    std::mutex mutex;
    std::condition_variable wake;
    bool done = false, reset = false, added = false, flush = false, silent = false;
    SDL_AudioDeviceID device = 0;
    int target = 40;
    float gain = 1;

    void run() {
        using namespace std::chrono_literals;
        using Clock = std::chrono::steady_clock;
        auto retry = Clock::now();
        SDL_AudioStream *stream = nullptr;
        std::vector<std::int16_t> block;
        int dry = 0, full = 0;
        bool unavailable = false, playing = false;
        double average = target;
        const auto close = [&] {
            {
                std::lock_guard lock(mutex);
                device = 0;
            }
            if (stream) SDL_DestroyAudioStream(stream);
            stream = nullptr;
            playing = false;
        };
        for (;;) {
            bool lost, clear;
            {
                std::unique_lock lock(mutex);
                const auto ready = [&] { return done || reset || added || flush || !pending.empty(); };
                if (stream) wake.wait(lock, ready);
                else wake.wait_until(lock, retry, ready);
                if (done) break;
                lost = reset;
                clear = flush;
                if (added) retry = Clock::now();
                added = reset = flush = false;
                block.clear();
                block.swap(pending);
            }
            if (lost) {
                std::puts("[audio] playback device lost, retrying");
                close();
                retry = Clock::now() + 250ms;
                continue;
            }
            if (!stream) {
                if (Clock::now() < retry) continue;
                const SDL_AudioSpec source{SDL_AUDIO_S16, 2, 48000};
                stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &source, nullptr, nullptr);
                if (!stream || !SDL_SetAudioStreamGain(stream, gain)) {
                    if (!unavailable) std::printf("[audio] playback unavailable, continuing silently (%s)\n", SDL_GetError());
                    unavailable = true;
                    close();
                    retry = Clock::now() + 2s;
                    continue;
                }
                unavailable = false;
                const auto id = SDL_GetAudioStreamDevice(stream);
                {
                    std::lock_guard lock(mutex);
                    device = id;
                }
                std::printf("[audio] default output ready (%s, target %d ms, gain %.2f)\n",
                            SDL_GetCurrentAudioDriver(), target, gain);
            }
            // SDL counts input bytes, including data waiting for resampling.
            // Sample at the same point each VBlank to filter out block jitter.
            int queued = SDL_GetAudioStreamQueued(stream);
            if (clear || queued > (target + 50) * 192 || (playing && queued == 0)) {
                if (!clear) queued ? ++full : ++dry;
                SDL_PauseAudioStreamDevice(stream);
                SDL_ClearAudioStream(stream);
                playing = false;
                queued = 0;
            }
            if (block.empty()) continue;
            const int bytes = static_cast<int>(block.size() * 2);
            const double waiting = (queued + bytes) / 192.0;
            average = playing ? average + (waiting - average) / 30 : target;
            const auto ratio = static_cast<float>(std::clamp(1 + (average - target) * 0.0002, 0.995, 1.005));
            const bool resume = !playing && waiting >= target;
            if (queued < 0 || !SDL_SetAudioStreamFrequencyRatio(stream, ratio) ||
                !SDL_PutAudioStreamData(stream, block.data(), bytes) || (resume && !SDL_ResumeAudioStreamDevice(stream))) {
                std::lock_guard lock(mutex);
                reset = true;
            } else if (resume) playing = true;
        }
        close();
        std::printf("[audio] stopped, %d underruns, %d overruns\n", dry, full);
    }
};

Audio::Audio() = default;
Audio::~Audio() { stop(); }

void Audio::start(const Settings &settings) {
    stop();
    impl_ = std::make_unique<Impl>();
    auto &a = *impl_;
    a.wav.open();
    a.target = settings.audio_ms;
    a.gain = settings.mute ? 0.f : settings.volume / 100.f;
    const char *driver = SDL_GetHint(SDL_HINT_AUDIO_DRIVER);
    if (a.gain || (driver && !std::strcmp(driver, "dummy"))) {
        SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "480");
        SDL_SetHint(SDL_HINT_AUDIO_DEVICE_STREAM_ROLE, "Game");
        if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            a.worker = std::thread(&Impl::run, &a);
        } else std::printf("[audio] disabled (%s)\n", SDL_GetError());
    } else std::puts("[audio] muted");
    if (a.worker.joinable() || a.wav.file) {
        ps2::set_audio_sink([&a](const std::int16_t *data, std::size_t frames) {
            if (a.frame.size() + frames * 2 <= 48000) a.frame.insert(a.frame.end(), data, data + frames * 2);
        });
    }
}

void Audio::event(const SDL_Event &e) {
    if (!impl_ || (e.type != SDL_EVENT_AUDIO_DEVICE_REMOVED && e.type != SDL_EVENT_AUDIO_DEVICE_ADDED &&
                   e.type != SDL_EVENT_AUDIO_DEVICE_FORMAT_CHANGED) || e.adevice.recording) return;
    // SDL automatically migrates a default stream to a new physical device.
    // Only the loss of the logical device calls for a complete reopen.
    auto &a = *impl_;
    std::lock_guard lock(a.mutex);
    if (e.type == SDL_EVENT_AUDIO_DEVICE_ADDED) a.added = true;
    else if (a.device && a.device == e.adevice.which) {
        if (e.type == SDL_EVENT_AUDIO_DEVICE_REMOVED) a.reset = true;
        else std::puts("[audio] output format changed");
    }
    a.wake.notify_one();
}

void Audio::simulate_loss() {
    if (!impl_) return;
    std::lock_guard lock(impl_->mutex);
    impl_->reset = true;
    impl_->wake.notify_one();
}

void Audio::pump(bool silent) {
    if (!impl_) return;
    auto &a = *impl_;
    if (!silent && !a.frame.empty()) a.wav.append(a.frame);
    if (a.worker.joinable() && (silent != a.silent || (!silent && !a.frame.empty()))) {
        std::lock_guard lock(a.mutex);
        if (silent || a.pending.size() + a.frame.size() > 9600) {
            a.pending.clear();
            a.flush = true;
        }
        if (!silent) a.pending.insert(a.pending.end(), a.frame.begin(), a.frame.end());
        a.wake.notify_one();
    }
    a.silent = silent;
    a.frame.clear();
}

void Audio::stop() {
    if (!impl_) return;
    ps2::set_audio_sink(nullptr);
    auto &a = *impl_;
    if (a.worker.joinable()) {
        {
            std::lock_guard lock(a.mutex);
            a.done = true;
        }
        a.wake.notify_one();
        a.worker.join();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    a.wav.close();
    impl_.reset();
}

}
