// Modified by the Rollback project on 2026-12-30. Based on Tekken 5 Native Recomp v0.2.0 (Apache-2.0).
// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Tekken 5 Native Recomp contributors
// t5run: the translated game without a window, for diagnosis and for reference runs.
#include "audit.hpp"
#ifdef T5_IRONGS
#include "coregs/coregs.h"
#include "irongs_observer.hpp"
#endif
#ifdef T5_PROFILE
#include "profile_win.hpp"
#endif
#include "iop/sio2.hpp"
#include "isa.hpp"
#include "lab.hpp"
#include "modes.hpp"
#include "ps2/gs_observer.hpp"
#include "ps2/memory.hpp"
#include "rewind_test.hpp"
#include "rollback_test.hpp"
#include "threads.hpp"
#include "video_mode.hpp"
#include "dw_bot.hpp"
#include "watch.hpp"
#include "../net/lockstep.hpp"
#include "vu0_programs.hpp"

#include "ps2/system.hpp"
#include "gs/gs.hpp"
#ifdef T5_MATCH
#include "match_test.hpp"
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <fstream>
#include <map>
#include <string>

namespace {

#ifdef TAG_MATCH
// For long headless coverage runs. A game that needs GS pixels must use a real renderer.
struct DiscardDraws final : ps2::gs::Observer {
    void gif(int, const uint8_t *, std::size_t) override {}
    void privileged(uint32_t, uint64_t) override {}
    void set_crt(uint32_t, uint32_t, uint32_t) override {}
    void vblank(bool) override {}
    bool read_image(uint8_t *, uint32_t) override {
        ps2::halt("discard renderer cannot supply GS readback");
        return false;
    }
};
#endif

int usage() {
    std::fputs("usage: t5run <boot.elf> --disc <iso> --frames <n> [--gs software|irongs|none|discard] [--frames-dir <dir>] [--frame-every <n>]\n"
               "             [--press <frame>:<button>[:<frames>]]... [--press-file <file>] [--press-file2|--press2-file <file>] [--press2 <press>] [--memcard <file>] [--osd-language <n>] [--trace-iop] [--save-state <frame>:<file>] [--load-state <file>] [--rtc <seconds since 1970>] [--video ntsc|525p]\n"
               "             [--audit <dir> --image <composed.elf> [--corrupt-code <frame>] [--perturb <frame>] [--dump-ram <frame>]]\n"
               "             [--shots <first>:<step>:<count> [--vram-dir <dir>]]\n"
               "             [--threads 1|ee-gs|ee-vu|ee-vu-gs] [--mark <frame>] [--pace <hz>] [--final-state 1] [--time-vu 1] [--isa auto|sse2|sse41|avx2|ee=<isa>,vu1=<isa>]\n", stderr);
    return 2;
}

}

int main(int argc, char **argv) {
#ifdef T5_IRONGS
    if (argc == 2 && std::string(argv[1]) == "--compile-shaders") return t5::compile_shaders();
#endif
    if (argc < 2) return usage();
    auto &o = ps2::g_options;
    o.rtc = 1104537600;  // 2005-01-01 00:00 UTC: a run never depends on the day it is made
    o.frame_every = 0;
    ps2::time_vu_programs() = false;  // --time-vu 1 to see VU0 and VU1 in the times printed
    t5::AuditOptions audit_options;
    std::string gs = "software";
    t5::RunOptions run_options;
    bool final_state = false;
    std::string load;
    t5::VideoMode video;
    std::string isa_request = "auto";
    std::vector<ps2::Press> presses2;
    // Picture comparison (ours, GPL-3.0-or-later): --shots <first>:<step>:<count> names the frames --frames-dir writes, in place
    // of --frame-every; --vram-dir <dir> adds GS memory and the display registers of those frames (devtools/gsdiff.py).
    unsigned long long shot_first = 0, shot_step = 0, shot_count = 0;
    std::string vram_dir;
    [[maybe_unused]] std::string profile;
    [[maybe_unused]] std::uint64_t profile_from = 0;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--trace-iop") {
            o.trace_iop_modules = true;
            continue;
        }
        if (i + 1 >= argc) return usage();
        const char *v = argv[++i];
        const auto number = [v] { return std::strtoull(v, nullptr, 10); };
        if (a == "--disc") o.disc_path = v;
        else if (a == "--frames") o.max_frames = number();
        else if (a == "--gs") gs = v;
        else if (a == "--frames-dir") o.frames_dir = v;
        else if (a == "--frame-every") o.frame_every = static_cast<std::uint32_t>(number());
        else if (a == "--memcard") o.memcard_path = v;
        else if (a == "--osd-language") o.osd_language = static_cast<int>(number());  // as the playable host sets it: 1 en, 2 fr, 3 es, 4 de, 5 it
        else if (a == "--rtc") o.rtc = std::strtoll(v, nullptr, 10);
        else if (a == "--audit") audit_options.out = v;
        else if (a == "--image") audit_options.image = v;
        else if (a == "--corrupt-code") audit_options.corrupt_frame = number();
        else if (a == "--perturb") audit_options.perturb_frame = number();
        else if (a == "--isa") isa_request = v;
        else if (a == "--time-vu") ps2::time_vu_programs() = number() != 0;
        else if (a == "--final-state") final_state = number() != 0;
        else if (a == "--threads") {
            if (!t5::parse_threads(v, run_options.threads)) return usage();
        } else if (a == "--mark") run_options.mark = number();
        else if (a == "--pace") run_options.pace_hz = std::strtod(v, nullptr);
        else if (a == "--save-state") o.save_state_frame = std::strtoull(v, nullptr, 10), o.save_state_path = std::string(v).substr(std::string(v).find(':') + 1);  // <frame>:<file>
        else if (a == "--load-state") load = v;
        else if (a == "--video") {
            if (!video.choose(v)) return usage();
        }
        else if (a == "--dump-ram") audit_options.dump_ram_frame = number();
        else if (a == "--shots") {
            if (std::sscanf(v, "%llu:%llu:%llu", &shot_first, &shot_step, &shot_count) != 3 || !shot_step) return usage();
        } else if (a == "--vram-dir") vram_dir = v;
#ifdef T5_PROFILE
        else if (a == "--profile") profile = v;
        else if (a == "--profile-from") profile_from = number();
#endif
        else if (a == "--press") {
            ps2::Press press;
            if (!ps2::parse_press(v, press)) return usage();
            o.presses.push_back(press);
        } else if (a == "--press2") {  // pad 2 (host/lab.cpp)
            if (!t5::lab::add_press2(v)) return usage();
        } else if (a == "--press-file" || a == "--press-file2") {  // the same, one per line, for input longer than a command line
            // --press-file2: the second pad during scripted boot and for the offline reference
            std::ifstream in(v);
            for (std::string line; std::getline(in, line);) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty() || line[0] == '#') continue;
                if (line.rfind("p2 ", 0) == 0) {
                    if (!t5::lab::add_press2(line.substr(3))) return usage();
                    continue;
                }
                ps2::Press press;
                if (!ps2::parse_press(line, press)) return usage();
                (a == "--press-file" ? o.presses : presses2).push_back(press);
            }
        } else if (a == "--press2-file") {  // the second pad, same lines (ours: a VS fight needs both)
            std::ifstream in(v);
            for (std::string line; std::getline(in, line);) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty() || line[0] == '#') continue;
                ps2::Press press;
                if (!ps2::parse_press(line, press)) return usage();
                presses2.push_back(press);
            }
        } else return usage();
    }
    // The base can interpret untranslated EE code when this is set. Here missing code always stops the run.
    if (std::getenv("PS2_INTERP") || std::getenv("PS2_INTERP_RANGE")) {
        std::fputs("[t5] PS2_INTERP is set: refused, this executable never interprets EE code\n", stderr);
        return 2;
    }

    const auto shot = [=](std::uint64_t f) { return shot_step && f >= shot_first && (f - shot_first) % shot_step == 0 && (f - shot_first) / shot_step < shot_count; };
#ifdef T5_IRONGS
    std::unique_ptr<coregs::Renderer> renderer;
    std::unique_ptr<t5::IronGsObserver> observer;
#endif
    if (gs == "irongs") {
#ifdef T5_IRONGS
        t5::set_renderer_switches();
        renderer = std::make_unique<coregs::Renderer>();
        coregs::Options options;
        std::string error;
        try {
            options = coregs::parse_options([](const char *name) { return std::getenv(name); });
        } catch (const coregs::OptionError &e) {
            std::fprintf(stderr, "[t5] %s\n", e.what());
            return 1;
        }
        if (!renderer->init(options, error)) {
            std::fprintf(stderr, "[t5] IronGS: %s\n", error.c_str());
            return 1;
        }
        observer = std::make_unique<t5::IronGsObserver>(*renderer);
        observer->set_dumps(o.frames_dir, o.frame_every);
        if (shot_step) observer->set_shots(shot, vram_dir);
        o.frames_dir.clear();
        ps2::gs::set_observer(observer.get(), true);
        std::fprintf(stderr, "[t5] IronGS on %s, scale %u\n", renderer->device_report().device_name.c_str(), options.scale);
#else
        std::fputs("[t5] this build has no IronGS\n", stderr);
        return 2;
#endif
    } else if (gs == "none") {
        // Nothing is drawn: the game's GS traffic is dropped. For netplay tests, where only the machine counts.
        struct NoGs final : ps2::gs::Observer {
            void gif(int, const std::uint8_t *, std::size_t) override {}
            void privileged(std::uint32_t, std::uint64_t) override {}
            void set_crt(std::uint32_t, std::uint32_t, std::uint32_t) override {}
            void vblank(bool) override {}
        };
        static NoGs no_gs;
        ps2::gs::set_observer(&no_gs, true);
        o.frames_dir.clear();
#ifdef TAG_MATCH
    } else if (gs == "discard") {
        static DiscardDraws discard;
        o.frames_dir.clear();
        ps2::gs::set_observer(&discard, true);
#endif
    }
#ifdef T5_MATCH
    else if (gs == "discard") ps2::gs::set_observer(&t5::match_test::discard, true);
#endif
    else if (gs != "software") return usage();
    // The software GS writes the same files itself, at the same point of the frame. Its memory is only current here
    // when it draws on this thread.
    const std::string soft_shots = gs == "software" && shot_step ? o.frames_dir : std::string();
    const std::string soft_vram = gs == "software" && shot_step ? vram_dir : std::string();
    if (gs == "software" && shot_step) {
        o.frames_dir.clear();
        if (run_options.threads != t5::Threads::one) {
            std::fputs("[t5] --shots with the software GS needs --threads 1\n", stderr);
            return 2;
        }
    }

    t5::IsaChoice isa;
    std::string isa_error;
    if (!t5::choose_isa(isa_request, isa, isa_error)) {
        std::fprintf(stderr, "[t5] --isa: %s\n", isa_error.c_str());
        return 2;
    }
    t5::register_translated(isa);
    std::fprintf(stderr, "[t5] translated code: %s\n", t5::describe(isa).c_str());
    std::uint32_t entry = 0;
    if (!ps2::load_elf(argv[1], entry)) {
        std::fprintf(stderr, "[t5] cannot load %s\n", argv[1]);
        return 1;
    }
    std::vector<std::string> guest_args = video.arguments();
    guest_args.insert(guest_args.begin(), argv[1]);
    t5::install_modes();
    {
        // Netplay (net/lockstep.hpp): starts the handshake and fixes the clock and the card before the machine starts.
        net::lockstep::Setup setup;
        setup.boot_path = argv[1];
        setup.script[0] = o.presses, setup.script[1] = presses2;
        setup.end_frame = o.max_frames;
        setup.can_go_back = run_options.threads == t5::Threads::ee_vu || run_options.threads == t5::Threads::ee_vu_gs;
        setup.settings = "osd=" + std::to_string(o.osd_language) + ";video=";
        for (std::size_t i = 1; i < guest_args.size(); ++i) setup.settings += guest_args[i] + ",";
        if (!net::lockstep::start(setup)) return net::lockstep::exit_code();
        // argv[0] is copied into EE RAM. Never put a PC-specific install path there.
        if (net::lockstep::active())
            guest_args[0] = setup.boot_path.find("SLUS_200.01") != std::string::npos ? "cdrom0:\\SLUS_200.01;1" : "cdrom0:\\SLUS_210.59;1";
    }
    t5::lab::install_from_env(!net::lockstep::active());
    ps2::boot(entry, guest_args);
    if (!load.empty() && !ps2::load_state(load)) return 1;
    t5::Audit audit;
    t5::Runner runner(run_options);
    const bool auditing = !audit_options.out.empty();
    if (auditing) {
        audit_options.vu_thread = run_options.threads == t5::Threads::ee_vu || run_options.threads == t5::Threads::ee_vu_gs;
        if (!audit.open(audit_options)) {
            std::fputs("[t5] --audit needs an existing folder and --image\n", stderr);
            return 1;
        }
    }
    // Laboratory only (t5run): T5_POKE_AT=<frame>:<address>:<32-bit value>[,...], in hexadecimal but for the frame.
    std::multimap<std::uint64_t, std::pair<std::uint32_t, std::uint32_t>> pokes;
    if (const char *s = std::getenv("T5_POKE_AT"))
        for (unsigned long long frame; *s;) {
            unsigned address = 0, value = 0;
            int used = 0;
            if (std::sscanf(s, "%llu:%x:%x%n", &frame, &address, &value, &used) != 3) return usage();
            pokes.emplace(frame, std::pair{address, value});
            s += used;
            if (*s == ',') ++s;
        }
    // Laboratory only: T5_DUMP_RAM=<first frame>:<step>:<prefix>, the EE's memory to <prefix><frame>.bin; T5_HOLD=<address>:<value>[,...] (hexadecimal,
    // 16 bits), written every VBlank.
    unsigned long long dump_first = 0, dump_step = 0;
    char dump_prefix[400] = "";
    if (const char *s = std::getenv("T5_DUMP_RAM")) std::sscanf(s, "%llu:%llu:%399s", &dump_first, &dump_step, dump_prefix);
    std::vector<std::pair<std::uint32_t, std::uint16_t>> holds;
    if (const char *s = std::getenv("T5_HOLD"))
        for (unsigned address = 0, value = 0; *s; *s == ',' ? ++s : s) {
            int used = 0;
            if (std::sscanf(s, "%x:%x%n", &address, &value, &used) != 2) return usage();
            holds.emplace_back(address & 0x01FFFFFFu, static_cast<std::uint16_t>(value));
            s += used;
        }
    if (!presses2.empty()) ps2::iop::sio2::set_connected(1, true);
#ifdef T5_MATCH
    t5::match_test::Test matchTest;
    if (!net::lockstep::active() && !matchTest.init()) return usage();  // a netplay session drives the fight itself
#endif
    // Laboratory only (ours): T5_TRACE_MEM=<first frame>:<step>:<file>?<address>+<bytes>[,<address>+<bytes>...] (hexadecimal but for frame and step):
    // every <step> frames a record "frame as 32 bits, then the bytes of each range" is appended to <file>.
    unsigned long long trace_first = 0, trace_step = 0;
    std::FILE *trace_file = nullptr;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> trace_ranges;
    if (const char *s = std::getenv("T5_TRACE_MEM")) {
        char name[400] = "", ranges[400] = "";
        if (std::sscanf(s, "%llu:%llu:%399[^?]?%399s", &trace_first, &trace_step, name, ranges) != 4) return usage();
        for (const char *r = ranges; *r; *r == ',' ? ++r : r) {
            unsigned address = 0, bytes = 0;
            int used = 0;
            if (std::sscanf(r, "%x+%x%n", &address, &bytes, &used) != 2 || address + bytes > ps2::kRamSize) return usage();
            trace_ranges.emplace_back(address, bytes);
            r += used;
        }
        trace_file = std::fopen(name, "wb");
        if (!trace_file || !trace_step) return usage();
    }
    o.on_vblank = [&] {
        if (!presses2.empty() && !net::lockstep::active()) {  // the engine has set pad 1 just before this call; pad 2 follows the same rule
            std::uint16_t mask = 0;
            for (const ps2::Press &p : presses2)
                if (ps2::frame_count() >= p.frame && ps2::frame_count() < p.frame + p.frames) mask |= p.buttons;
            ps2::iop::sio2::set_buttons(1, mask);
        }
        for (const auto &[address, value] : holds) {  // an odd address: only down to the value, never up (a hit still ends the round)
            std::uint16_t now;
            std::memcpy(&now, ps2::g_ram + (address & ~1u), 2);
            if (!(address & 1u) || static_cast<std::int16_t>(now) > static_cast<std::int16_t>(value)) std::memcpy(ps2::g_ram + (address & ~1u), &value, 2);
        }
        if (const std::uint64_t f = ps2::frame_count(); dump_step && f >= dump_first && (f - dump_first) % dump_step == 0) {
            const std::string name = dump_prefix + std::to_string(f) + ".bin";
            if (std::FILE *out = std::fopen(name.c_str(), "wb")) std::fwrite(ps2::g_ram, 1, ps2::kRamSize, out), std::fclose(out);
        }
        if (const std::uint64_t f = ps2::frame_count(); trace_file && f >= trace_first && (f - trace_first) % trace_step == 0) {
            const std::uint32_t frame = static_cast<std::uint32_t>(f);
            if (f == trace_first) std::fprintf(stderr, "[t5] trace from frame %u: gp %08X, pc %08X\n", frame, ps2::g_cpu.r[28].w[0], ps2::g_cpu.pc);
            std::fwrite(&frame, 4, 1, trace_file);
            for (const auto &[address, bytes] : trace_ranges) std::fwrite(ps2::g_ram + address, 1, bytes, trace_file);
        }
        for (auto [p, end] = pokes.equal_range(ps2::frame_count()); p != end; ++p) std::memcpy(ps2::g_ram + (p->second.first & 0x01FFFFFCu), &p->second.second, 4);
        if (const std::uint64_t f = ps2::frame_count(); shot(f) && gs == "software") {
            char name[32];
            std::vector<std::uint32_t> rgba;
            std::uint32_t w = 0, h = 0;
            std::snprintf(name, sizeof name, "/frame_%05llu.ppm", static_cast<unsigned long long>(f));
            if (std::FILE *out = !soft_shots.empty() && ps2::gs::display(rgba, w, h) ? std::fopen((soft_shots + name).c_str(), "wb") : nullptr) {
                std::fprintf(out, "P6\n%u %u\n255\n", w, h);
                for (const std::uint32_t p : rgba) std::fwrite(&p, 1, 3, out);
                std::fclose(out);
            }
            std::snprintf(name, sizeof name, "/vram_%05llu.bin", static_cast<unsigned long long>(f));
            if (std::FILE *out = soft_vram.empty() ? nullptr : std::fopen((soft_vram + name).c_str(), "wb")) std::fwrite(ps2::gs::memory(), 1, ps2::gs::kMemorySize, out), std::fclose(out);
            if (std::FILE *out = soft_vram.empty() ? nullptr : std::fopen((soft_vram + "/regs.txt").c_str(), "a")) {
                const ps2::gs::DisplayRegs r = ps2::gs::display_regs();
                std::fprintf(out, "%llu %016llx %016llx %016llx %016llx %016llx %016llx\n", static_cast<unsigned long long>(f), static_cast<unsigned long long>(r.pmode),
                             static_cast<unsigned long long>(r.smode2), static_cast<unsigned long long>(r.dispfb[0]), static_cast<unsigned long long>(r.dispfb[1]),
                             static_cast<unsigned long long>(r.display[0]), static_cast<unsigned long long>(r.display[1]));
                std::fclose(out);
            }
        }
        video.step(ps2::frame_count());
        if (!t5::rollback_test::silent()) runner.vblank();  // as in the player: the picture first, then the wait, then the pads
        if (!net::lockstep::active()) net::lockstep::log_pad(ps2::frame_count());
        net::lockstep::vblank();  // both pads for this frame; waits for the opponent's
        if (!net::lockstep::active()) t5::rollback_test::vblank();
        if (t5::rollback_test::silent()) return;
#ifdef T5_MATCH
        if (!net::lockstep::active()) matchTest.frame(o.presses, presses2);
#endif
        if (auditing) audit.vblank();
        t5::lab::vblank();
        t5::rewind_test::vblank();
#ifdef T5_PROFILE
        if (!profile.empty() && ps2::frame_count() == std::max<std::uint64_t>(profile_from, 1)) t5::profile::start();
#endif
        t5::dw_bot::vblank();
    };
    t5::watch::install_from_env();  // IronCheats research
    t5::rewind_test::install_from_env();
    if (!net::lockstep::active()) t5::rollback_test::install_from_env();
    const auto start = std::chrono::steady_clock::now();
    runner.run();
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
#ifdef T5_PROFILE
    if (!profile.empty()) t5::profile::write(profile);
#endif
    if (final_state) std::fprintf(stderr, "[t5] final state %s\n", t5::state_line().c_str());
    if (const char *dump = std::getenv("T5_DUMP_RAM")) {  // the main memory where the run ended
        std::ofstream(dump, std::ios::binary).write(reinterpret_cast<const char *>(ps2::g_ram), 0x02000000);
    }
    if (auditing) audit.report();
    runner.report();
    std::fprintf(stderr, "[t5] %llu frames in %.2f s; inside: IOP %.0f ms (SPU2 %.0f ms), VU0 %.0f ms, VU1 %.0f ms\n", static_cast<unsigned long long>(ps2::frame_count()),
                 seconds, ps2::subsystem_ms(ps2::Subsystem::iop), ps2::subsystem_ms(ps2::Subsystem::spu2), ps2::subsystem_ms(ps2::Subsystem::vu0_micro),
                 ps2::subsystem_ms(ps2::Subsystem::vu1_micro));
    {
        const ps2::vu0::Counts v = ps2::vu0::counts();
        std::fprintf(stderr, "[t5] VU0 programs: %llu translated calls, %llu interpreted, %llu checked with %llu mismatches\n", static_cast<unsigned long long>(v.translated),
                     static_cast<unsigned long long>(v.interpreted), static_cast<unsigned long long>(v.checked), static_cast<unsigned long long>(v.mismatches));
    }
#ifdef T5_IRONGS
    if (observer) {
        const t5::IronGsTotals &t = observer->totals();
        std::fprintf(stderr, "[t5] IronGS: %llu GIF calls, %llu bytes, %llu VBlanks, %llu downloads, %llu pictures, %.0f ms on this thread\n",
                     static_cast<unsigned long long>(t.gif_calls), static_cast<unsigned long long>(t.gif_bytes), static_cast<unsigned long long>(t.vblanks),
                     static_cast<unsigned long long>(t.downloads), static_cast<unsigned long long>(t.dumps), t.host_us / 1000.0);
        ps2::gs::set_observer(nullptr, false);
        observer.reset();
        renderer.reset();
    }
#endif
#ifdef T5_MATCH
    if (gs == "discard") {
        ps2::gs::set_observer(nullptr, false);
        if (t5::match_test::discard.readback.load()) {
            std::fputs("[match] unsupported GS readback in discard mode\n", stderr);
            return 5;
        }
    }
#endif
    if (trace_file) std::fclose(trace_file);
    if (const int code = net::lockstep::finish(); net::lockstep::active()) return code;
    if (t5::rewind_test::report()) return 4;
    if (t5::rollback_test::report()) return 4;
    return ps2::halt_reason() == "frame limit reached" ? 0 : 3;
}
