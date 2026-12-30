// Modified by the Rollback project on 2026-12-30. Based on Tekken 5 Native Recomp v0.2.0 patches 0005,0014,0021,0033,0036,0040,0041,0045 to ps2-web-recomp (Apache-2.0).
#pragma once

#include "cpu.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ps2 {

inline constexpr std::uint64_t kEeClock = 294912000ull;
inline constexpr std::uint32_t kHandlerReturn = 0x00001000u;
inline constexpr std::uint32_t kIdle = 0x00001010u;

extern Cpu g_cpu;

struct Press {
    std::uint64_t frame;
    std::uint32_t frames;
    std::uint16_t buttons;
    std::uint8_t stick = 0;
};

struct Patch {
    std::uint8_t place;
    std::uint8_t bytes;
    std::uint32_t address;
    std::uint64_t value;
};

struct AxisPress {
    std::uint64_t frame;
    std::uint32_t frames;
    int axis;
    std::uint8_t value;
};

struct Options {
    bool trace_syscalls = false;
    bool trace_io = false;
    bool trace_threads = false;
    bool pal = true;
    bool widescreen = false;
    // F8: the console's system language as GetOsdConfigParam reports it (ConfigParam.language, bits 16-20: 0 Japanese,
    // 1 English, 2 French, 3 Spanish, 4 German, 5 Italian, 6 Dutch, 7 Portuguese), with ConfigParam.version 2. -1 keeps
    // the previous value (all language bits 0), so references recorded before F8 are unchanged.
    int osd_language = -1;
    // Seconds since 1970 the console clock shows at boot; it then follows guest frames. -1: the host's clock,
    // which makes every run different.
    std::int64_t rtc = -1;
    bool rate_forced = false;
    std::uint64_t max_frames = 0;
    std::string misses_path;
    std::string disc_path;
    bool trace_iop_modules = false;
    bool trace_iop_hle = false;
    std::string frames_dir;
    std::uint32_t frame_every = 60;
    std::vector<Press> presses;
    std::vector<AxisPress> axis_presses;
    std::vector<Patch> patches;
    std::function<void()> on_vblank;
    // ExecPS2 of a program the game loaded itself: its registered name from its entry, "" when unknown.
    std::function<std::string(std::uint32_t entry)> loaded_program;
    std::function<void(const std::string &name, const std::uint8_t *code, std::size_t size)> on_vu_program;
    std::string vu_record_dir;
    std::function<void(const std::string &token)> on_miss;
    bool interpret = false;
    std::string memcard_path;
    std::function<void()> on_memcard_saved;
    // Set: the host stores the card image itself (its own thread, its own copies). Called on the emulation thread with
    // a whole image; false keeps the card dirty and the call is repeated later.
    std::function<bool(const std::uint8_t *data, std::size_t size)> store_memcard;
    std::string save_state_path;
    std::uint64_t save_state_frame = 0;
};

extern Options g_options;

struct ThreadContext {
    Reg128 r[32];
    Reg128 hi, lo;
    std::uint32_t sa, pc;
    std::uint32_t f[32];
    std::uint32_t facc, fcr31;
};

void save_context(const Cpu &c, ThreadContext &t);
void load_context(Cpu &c, const ThreadContext &t);

std::uint64_t now();
std::uint64_t hblank_cycles();
void set_budget(Cpu &c, std::int64_t cycles);
void schedule(int event, std::uint64_t at, std::function<void()> action);
std::uint64_t scheduled_at(int event);
bool preempt(Cpu &c);

bool has_code(std::uint32_t pc);
void raise_intc(unsigned cause);
void request_reschedule();
void request_iop_sync();
void sync_iop();

bool load_elf(const std::string &path, std::uint32_t &entry);
void boot(std::uint32_t entry, const std::vector<std::string> &args);
int run();
void halt(const std::string &reason);
bool save_state(const std::string &path);
bool load_state(const std::string &path);
bool load_state(const std::uint8_t *data, std::size_t size);
// The machine state in memory, and work for the run loop: `work` runs once every translated function has unwound, right after the event
// that asked for it (VBlank). It is the only place where the whole machine may be saved or replaced while the game runs (online play).
bool save_state(std::vector<std::uint8_t> &out);
void at_boundary(std::function<void()> work);
void drain_vu();  // waits until the VU1 thread has done everything posted so far
bool halted();
const std::string &halt_reason();
std::uint64_t frame_count();
std::int64_t console_time();

bool display_frame(std::vector<std::uint32_t> &rgba, std::uint32_t &width, std::uint32_t &height);

struct WindowTarget {
    enum Kind { X11, Wayland, Canvas, Metal } kind = X11;
    void *display = nullptr;
    std::uint64_t window = 0;
    void *surface = nullptr;
    const char *selector = nullptr;
    std::uint32_t width = 0, height = 0;
};

// Lets the WebGPU renderer present straight to a window or canvas instead of handing frames back.
bool attach_window(const WindowTarget &target);
void resize_window(std::uint32_t width, std::uint32_t height);
bool present_frame();
void init_graphics();
void start_render_thread();
void start_vu_thread();
// Runs VU1 on the calling thread until stop_vu_thread(). render: this thread draws too (no render_pending elsewhere).
void run_vu_thread(bool render = false);
void stop_vu_thread();
// Work a threaded unit could not do in guest order: the machine halts with this reason at the next VBlank.
void thread_fault(const char *reason);
struct QueueStats { std::uint64_t messages, bytes, peak_bytes; };
QueueStats render_queue_stats();
QueueStats vu_queue_stats();
void flush_vu_thread();
bool select_program(const std::string &name);
bool load_exec(Cpu &c, const std::string &path, const std::vector<std::string> &args);
bool exec_loaded(Cpu &c, std::uint32_t entry, std::uint32_t gp, const std::vector<std::string> &args);
const std::string &active_program();
double vu_thread_idle_ms();
double thread_waited_ms(int role);
std::uint64_t vu1_interpreted_calls();
// Wall time spent in each subsystem, inclusive (SPU2 runs inside the IOP; VU0 microprograms on the EE thread, VU1 ones
// on the VU thread when it runs), for a host's statistics; it never feeds back into the emulation.
enum class Subsystem { iop, spu2, vu0_micro, vu1_micro, count };
void add_subsystem_ns(Subsystem s, std::uint64_t ns);
// VU programs run several hundred times a frame: reading the clock around each one is measurable. Off: their two
// subsystems stay at zero.
bool &time_vu_programs();
double subsystem_ms(Subsystem s);
// Marks the end of a frame for the render thread, and waits while more than `most` finished frames are waiting for it.
// Returns how many were waiting before this one.
std::uint32_t post_present(std::uint32_t most = 2);
enum class Rendered { idle, presented, busy };
Rendered render_pending(bool surface, const std::function<void(const std::uint32_t *rgba, std::uint32_t width, std::uint32_t height)> &copy,
                        const std::function<void()> &before_present, double budget_ms);
void wait_render_work(int timeout_ms);
void wake_render_thread();
bool copy_frame(std::vector<std::uint32_t> &rgba, std::uint32_t &width, std::uint32_t &height);
bool parse_press(const std::string &spec, Press &press);
bool parse_axis(const std::string &spec, AxisPress &press);
bool load_patches(const std::string &path);
double gpu_busy_ms();
void browser_yield();
std::uint64_t frames_run();
std::uint64_t primitives_drawn();
// pad 0 is the first controller port, pad 1 the second, which starts unplugged
void set_pad_buttons(std::uint16_t pressed, int pad = 0);
void set_pad_axis(int axis, std::uint8_t value, int pad = 0);
void set_pad_pressure(int button, std::uint8_t value, int pad = 0);
void set_pad_connected(int pad, bool connected);
std::uint16_t pad_rumble(int pad = 0);
// The game has written to the card since it was last stored. Emulation thread only, as flush_memcard(), which stores it
// without waiting for the game to stop writing.
bool memcard_dirty();
void flush_memcard();
void set_audio_sink(std::function<void(const std::int16_t *samples, std::size_t frames)> sink);

}
