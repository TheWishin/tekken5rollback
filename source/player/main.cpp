// SPDX-License-Identifier: GPL-3.0-or-later
// SDL events stay on the main thread even during net waits.
#include "audio.hpp"
#include "audit.hpp"
#include "boot.hpp"
#include "graphics.hpp"
#include "player_match.hpp"
#include "messages.hpp"
#include "modes.hpp"
#include "pads/pads.hpp"
#include "settings.hpp"
#include "unlock.hpp"
#include "video.hpp"
#include "irongs_observer.hpp"
#include "threads.hpp"
#include "ps2/memory.hpp"
#include "ps2/system.hpp"
#include "ps2/gs_observer.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace ps2g {
namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
constexpr double rate = 60000.0 / 1001.0;
struct Test {
    std::string press, audit, image, shot, shots;
    std::vector<uint64_t> shot_frames;
    uint64_t frames = 0, capture = 0, exercise = 0, close = 0, mark = 0;
};
// Tests of a game the launcher starts (it passes no test arguments): PS2G_TEST_SHOTS=<folder> and
// PS2G_TEST_SHOT_FRAMES=<frame>,<frame>,... save f<frame>.png there, so two PCs can be compared at the same frame.
void test_shots(Test &test) {
    const char *folder = std::getenv("PS2G_TEST_SHOTS"), *list = std::getenv("PS2G_TEST_SHOT_FRAMES");
    if (!folder || !*folder || !list) return;
    for (const char *p = list; *p;) {
        char *end = nullptr;
        const auto n = std::strtoull(p, &end, 10);
        if (end == p) break;
        if (n) test.shot_frames.push_back(n);
        p = *end == ',' ? end + 1 : end;
    }
    if (!test.shot_frames.empty()) test.shots = folder;
}
bool parse(int argc, char **argv, fs::path &root, std::string &game, Test &test) {
    if (argc % 2 != 1) return false;
    for (int i = 1; i < argc; i += 2) {
        const std::string arg = argv[i], value = argv[i + 1];
        if (value.empty()) return false;
        if (arg == "--root") root = fs::path(std::u8string(value.begin(), value.end()));
        else if (arg == "--game") game = value;
        else if (arg == "--press-file") test.press = value;
        else if (arg == "--audit") test.audit = value;
        else if (arg == "--image") test.image = value;
        else if (arg == "--shot") test.shot = value;
        else {
            uint64_t n;
            const auto end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, n);
            if (parsed.ec != std::errc{} || parsed.ptr != end || !n) return false;
            if (arg == "--frames") test.frames = n;
            else if (arg == "--shot-frame") test.capture = n;
            else if (arg == "--exercise-frame") test.exercise = n;
            else if (arg == "--close-frame") test.close = n;
            else if (arg == "--mark") test.mark = n;
            else return false;
        }
    }
    if (!test.shot.empty() && !test.capture) test.capture = test.frames;
    return !root.empty() && (game == "tag1" || game == "t5ps2") && (test.shot.empty() || test.capture);
}

// One clock for all refresh rates. Only the EE sleeps. The GS presents on completion.
struct Pacer {
    Clock::time_point due{};
    void tick(bool fast) {
        if (fast) { due = {}; return; }
        auto now = Clock::now();
        if (due == Clock::time_point{} || now - due > 50ms) due = now;
        due += 16683333ns;
        if (due > now) t5::sleep_until(due);
    }
};

struct Performance {
    Clock::time_point begin{}, last{};
    std::vector<double> intervals;
    std::atomic<int> fps{};
    void report(uint64_t frame) {
        if (intervals.empty()) return;
        const double hz = intervals.size() / std::chrono::duration<double>(last - begin).count();
        std::sort(intervals.begin(), intervals.end());
        std::printf("[fight-perf] frame=%llu n=%zu fps=%.3f speed=%.2f%% median=%.3fms p99=%.3fms\n",
            static_cast<unsigned long long>(frame), intervals.size(), hz, 100.0 * hz / rate,
            intervals[intervals.size()/2], intervals[(intervals.size()-1)*99/100]);
        begin = last;
        intervals.clear();
    }
    void sample(uint64_t frame, bool fast) {
        if (fast) {             // the fight is over (or not on yet): say what it was like before forgetting it
            if (intervals.size() >= 60) report(frame);
            last = {};
            intervals.clear();
            return;
        }
        const auto now = Clock::now();
        if (last == Clock::time_point{}) { begin = last = now; return; }
        intervals.push_back(std::chrono::duration<double, std::milli>(now - last).count());
        last = now;
        if (intervals.size() % 30 == 0)
            fps = int(0.5 + intervals.size() / std::chrono::duration<double>(now - begin).count());
        if (now - begin >= 30s) report(frame);
    }
};

// PS2G_FRAME_LOG=<file>: one line per paced frame from --mark on, for devtools/speed_bench.py: the time since the
// frame before and what the three threads, the IOP and the SPU2 used of their processors in between, then the time
// between this frame's picture and the last one's, as the drawing thread handed them over. Measuring only: nothing of
// it reaches the machine.
struct FrameLog {
    struct Row {
        uint64_t frame;
        double at, cpu[3], iop, spu2;
    };
    std::string path;
    std::vector<Row> rows;
    std::vector<double> pictures;  // by frame number, written by the drawing thread; read after it has ended
    static double now() { return std::chrono::duration<double, std::milli>(Clock::now().time_since_epoch()).count(); }
    void start() {
        if (const char *file = std::getenv("PS2G_FRAME_LOG"); file && *file) path = file, rows.reserve(1u << 16), pictures.resize(1u << 17);
    }
    void picture(uint64_t frame) {
        if (frame < pictures.size()) pictures[frame] = now();
    }
    double picture_ms(uint64_t frame) const {
        return frame && frame < pictures.size() && pictures[frame] > 0 && pictures[frame - 1] > 0 ? pictures[frame] - pictures[frame - 1] : 0;
    }
    void sample(uint64_t frame) {
        if (path.empty() || rows.size() == rows.capacity()) return;
        Row r{frame, now(), {}, 0, 0};
        for (int i = 0; i < 3; ++i) r.cpu[i] = t5::Runner::cpu_ms(i);
        r.iop = ps2::subsystem_ms(ps2::Subsystem::iop), r.spu2 = ps2::subsystem_ms(ps2::Subsystem::spu2);
        rows.push_back(r);
    }
    void write() const {
        if (path.empty()) return;
        std::FILE *f = std::fopen(path.c_str(), "w");
        if (!f) return;
        std::fputs("frame,interval_ms,ee_ms,vu1_ms,gs_ms,iop_ms,spu2_ms,picture_ms", f);
        for (size_t i = 1; i < rows.size(); ++i) {
            const Row &a = rows[i - 1], &b = rows[i];
            if (b.frame != a.frame + 1) continue;  // an unpaced stretch lies between them
            std::fprintf(f, "\n%llu,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f", static_cast<unsigned long long>(b.frame), b.at - a.at, b.cpu[0] - a.cpu[0],
                         b.cpu[1] - a.cpu[1], b.cpu[2] - a.cpu[2], b.iop - a.iop, b.spu2 - a.spu2, picture_ms(b.frame));
        }
        std::fclose(f);
    }
};

void apply_pad(int port, const pads::State &s) {
    ps2::set_pad_connected(port, s.connected);
    ps2::set_pad_buttons(s.buttons, port);
    const uint8_t axes[] = {s.rx, s.ry, s.lx, s.ly};
    for (int i = 0; i < 4; ++i) ps2::set_pad_axis(i, axes[i], port);
}

// Main owns the window, the worker owns the renderer while Runner is active.
// The engine routes all guest changes through its EE thread at a fixed VBlank.
struct Player {
    Settings settings;
    fs::path root;
    std::string game;
    Test test;
    Audio audio;
    Video video;
    std::atomic<bool> closing{}, done{}, fast{};
    std::atomic<uint64_t> frame{};
    Performance perf;
    std::optional<Problem> problem;
    int code = 0;
    enum { opening, ready, unusable };
    std::atomic<int> screen{opening};
    std::thread opener;

    void tell(Problem what, SDL_Window *over) {
        const char *text = message(what, settings.language);
        std::fprintf(stderr, "[player] %s\n", text);
        if (settings.dialogs) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "PS2", text, over);
    }

    int fail(Problem p, int status) {
        problem = p;
        return status;
    }

    int run() {
        Match match;
        Boot boot;
        Audit audit;
        auto &o = ps2::g_options;
        o.max_frames = test.frames;
        ps2::time_vu_programs() = false;
        o.frame_every = 0;
        bool match_failed = false;
        t5::RunOptions options;
        const bool software = video.software();
        // EE | VU1 | GS: the layout the netplay drivers were tested with, and the one Tag needs for its speed
        // (EE and VU1 on one thread: 23.7 ms a frame in a Tag fight, apart: 18.4). PS2G_THREADS chooses another.
        options.threads = software ? t5::Threads::one : t5::Threads::ee_vu_gs;
        if (const char *wish = std::getenv("PS2G_THREADS"); wish && *wish && !software) {
            if (std::string(wish) == "ee-gs") options.threads = t5::Threads::ee_gs;
            else if (std::string(wish) != "ee-vu-gs") std::fprintf(stderr, "[settings] PS2G_THREADS=%s is not understood: ee-vu-gs is used\n", wish);
        }
        auto before_boot = [&] {
            match_failed = !match.start(settings, game, [&]{ return closing.load(); }, options.threads == t5::Threads::ee_vu_gs);
            fast = match.fast();
            return !match_failed;
        };
        std::string error;
        if (!boot.start(root, game, settings, error, before_boot)) {
            std::fprintf(stderr, "[boot] %s\n", error.c_str());
            match.stop();
            if (closing) return settings.session ? 7 : 0;
            if (match_failed) return fail(Problem::match, match.exit_code() > 0 ? match.exit_code() : 6);
            return fail(boot.problem.value_or(Problem::boot), 1);
        }
        // The game waits until this was read. A match never gets here: it starts without a card.
        if (boot.notice) tell(*boot.notice, video.window());
        // Everything else is loaded and the opponent has his answer. Only a first start still compiles now.
        while (screen == opening && !closing && match.preparing(true)) std::this_thread::sleep_for(20ms);
        if (screen != ready || !match.preparing(false)) {
            const bool bad = screen == unusable;
            boot.finish();
            match.stop();
            if (bad) return fail(Problem::graphics, graphics::kNoGraphics);
            if (closing) return settings.session ? 7 : 0;
            return match.exit_code();
        }
        if (!audit.start(test.press, test.audit, test.image, false)) {
            boot.finish();
            match.stop();
            return fail(Problem::settings, 1);
        }
        options.mark = test.mark;
        t5::Runner runner(options);
        FrameLog frames;
        frames.start();
        std::optional<t5::IronGsObserver> observer;
        if (!software) observer.emplace(video.renderer());
        if (observer) observer->set_new_field(game == "tag1");
        if (observer) observer->set_after_vblank([&](uint64_t n, coregs::PresentPhase phase) {
            if (fast) return;
            if (n == test.capture && !test.shot.empty()) video.capture(n, test.shot, phase);
            if (!test.shots.empty() && std::find(test.shot_frames.begin(), test.shot_frames.end(), n) != test.shot_frames.end())
                video.capture(n, test.shots + "/f" + std::to_string(n) + ".png", phase);
            video.present(n, phase);
            frames.picture(n);
        });
        if (observer) ps2::gs::set_observer(&*observer, true);
        // Only offline: a session and a direct fight hash the whole guest memory on both PCs.
        const bool unlock_all = settings.unlock_all && !settings.session && settings.fight.empty() && settings.ctl_dir.empty();
        if (settings.unlock_all && !unlock_all) std::printf("[unlock] PS2G_UNLOCK_ALL is not used in a match\n");
        bool unlock_said = false;
        Pacer pacer;
        unsigned closing_frames = 0;
        int result = 0;
        o.on_vblank = [&] {
            const auto n = ps2::frame_count();
            frame = n;
            audit.frame();
            runner.count_vblank();
            if (!software) ps2::post_present(1);
            else if (!fast) video.software_frame(n, n == test.capture ? test.shot : std::string{});
            if (closing) {
                // Let an in-progress offline card transaction finish before flushing.
                if (!match.direct() && ps2::memcard_dirty() && ++closing_frames <= 250) {
                    audio.pump(true);
                    return;
                }
                result = settings.session ? 7 : 0;
                ps2::halt("window closed");
                return;
            }
            audio.pump(fast);
            pacer.tick(fast || match.paced());
            if (unlock_all && unlock::frame(game, ps2::g_ram) && !unlock_said) {
                unlock_said = true;
                std::printf("[unlock] all fighters can be chosen (PS2G_UNLOCK_ALL=1, the save is not changed)\n");
            }
            if (test.press.empty()) {
                pads::State ports[2];
                if (!settings.session) {
                    for (int p = 0; p < 2; ++p) ports[p] = pads::read(p, n);
                }
                if (!match.frame(static_cast<uint32_t>(n), ports)) {
                    result = match.exit_code();
                    ps2::halt("match ended");
                    return;
                }
                fast = match.fast();
                if (!settings.session) {
                    for (int p = 0; p < 2; ++p) apply_pad(p, ports[p]);
                }
            }
            if (n >= test.mark) perf.sample(n, fast);
            if (n >= test.mark && !fast) frames.sample(n);
        };
        runner.run();
        o.on_vblank = {};
        ps2::gs::set_observer(nullptr, false);
        perf.report(frame);
        frames.write();
        if (test.mark && frame > test.mark) runner.report();
        audit.stop();
        match.stop();
        if (settings.session && result != 7) result = match.exit_code();
        const auto &why = ps2::halt_reason();
        std::printf("[player] stopped after %llu frames (%s)\n", static_cast<unsigned long long>(frame.load()), why.c_str());
        if (!boot.finish()) return fail(Problem::save, 6);
        if (!settings.session && t5::starblade_chosen() && why != "window closed") return fail(Problem::starblade, 0);
        if (!settings.session && why != "window closed" && why != "frame limit reached" && why != "match ended")
            return fail(Problem::stuck, 6);
        return result;
    }

    void events(const char *title) {
        int shown = 0, step = 0;
        while (!done) {
            SDL_Event event;
            if (SDL_WaitEventTimeout(&event, 8)) {
                do {
                    audio.event(event);
                    if (!video.event(event)) closing = true;
                } while (SDL_PollEvent(&event));
            }
            video.tick();
            const int current = perf.fps.load();
            if (settings.fps && shown != current) {
                shown = current;
                SDL_SetWindowTitle(video.window(), (title + std::string("  |  ") + std::to_string(shown) + " FPS").c_str());
            }
            if (test.close && frame >= test.close) {
                SDL_Event close{};
                close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
                close.window.windowID = SDL_GetWindowID(video.window());
                SDL_PushEvent(&close);
                test.close = 0;
            }
            if (test.exercise && frame >= test.exercise + step * 30) {
                std::printf("[test] window step=%d frame=%llu\n", step, static_cast<unsigned long long>(frame.load()));
                switch (step++) {
                case 0: SDL_SetWindowSize(video.window(), 800, 600); break;
                case 1: case 2: {
                    SDL_Event alt{};
                    alt.type = SDL_EVENT_KEY_DOWN;
                    alt.key.windowID = SDL_GetWindowID(video.window());
                    alt.key.key = SDLK_RETURN;
                    alt.key.mod = SDL_KMOD_ALT;
                    SDL_PushEvent(&alt);
                    break;
                }
                case 3: video.minimize(); break;
                case 4: video.restore(); break;
                case 5: audio.simulate_loss(); break;
                case 6: video.toggle_wide(); break;
                case 7: video.toggle_wide(); test.exercise = 0; break;
                }
            }
        }
    }

    int prepare(int argc, char **argv) {
        std::string notes;
        settings = read_settings(notes);
        if (!parse(argc, argv, root, game, test)) return 1;
        root = fs::absolute(root);
        graphics::use_folder(root);
        int status = graphics::kNoGraphics;
        try { status = graphics::prepare(video, settings, game); }
        catch (const std::exception &e) { std::fprintf(stderr, "[prepare] %s\n", e.what()); }
        std::printf("[prepare] exit %d\n", status);
        TerminateProcess(GetCurrentProcess(), UINT(status));  // the watcher still runs and nothing is left to save
        return status;
    }

    int start(int argc, char **argv) {
        std::string notes;
        settings = read_settings(notes);
        if (!notes.empty()) std::printf("%s", notes.c_str());
        if (settings.language == "auto") settings.language.clear();
        if (!parse(argc, argv, root, game, test)) return fail(Problem::settings, 1);
        test_shots(test);
        const bool direct = settings.session || !settings.fight.empty() || !settings.ctl_dir.empty();
        if (direct && !test.press.empty()) return fail(Problem::settings, 1);
#ifdef PS2PLAY_GAME
        if (game != PS2PLAY_GAME) return fail(Problem::settings, 1);
#endif
        root = fs::absolute(root);
        if (settings.controls.empty()) settings.controls = (root / "save" / "controls.ini").string();
        const char *title = game == "tag1" ? "TEKKEN TAG TOURNAMENT" : "TEKKEN 5";
        graphics::use_folder(root);
        if (!video.start(settings, title)) return fail(Problem::graphics, graphics::kNoGraphics);
        // On its own: the window answers and the match begins while a first start compiles for half a minute.
        opener = std::thread([this] {
            bool ok = false;
            try { ok = graphics::open(video, settings); }
            catch (const std::exception &e) { std::fprintf(stderr, "[video] %s\n", e.what()); }
            screen = ok ? ready : unusable;
        });
        if (test.press.empty()) pads::start({settings.controls, video.hwnd(), true});
        audio.start(settings);
        std::thread worker([&] {
            try { code = run(); }
            catch (const std::exception &e) {
                std::fprintf(stderr, "[player] %s\n", e.what());
                code = fail(Problem::stuck, 6);
            }
            done = true;
        });
        events(title);
        worker.join();
        if (screen != opening) opener.join();
        audio.stop();
        if (test.press.empty()) pads::stop();
        return code;
    }
};
} // namespace
} // namespace ps2g

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc == 2 && std::string(argv[1]) == "--compile-shaders") return t5::compile_shaders();
    ps2g::Player player;
    int status;
    if (argc > 1 && std::string(argv[argc - 1]) == "--prepare") return player.prepare(argc - 1, argv);
    try { status = player.start(argc, argv); }
    catch (const std::exception &e) {
        std::fprintf(stderr, "[player] %s\n", e.what());
        status = player.fail(ps2g::Problem::settings, 1);
    }
    const bool cut = player.opener.joinable();  // ended inside a compile, which nothing can stop
    if (!cut) player.video.stop();
    if (player.problem) {
        const char *text = ps2g::message(*player.problem, player.settings.language);
        std::fprintf(stderr, "[player] %s\n", text);
        if (player.settings.dialogs) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "PS2", text, nullptr);
    }
    if (cut) TerminateProcess(GetCurrentProcess(), UINT(status));
    SDL_Quit();
    return status;
}
