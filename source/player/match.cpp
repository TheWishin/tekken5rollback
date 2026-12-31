// SPDX-License-Identifier: GPL-3.0-or-later
#include "player_match.hpp"
#include "pads/online_pad.hpp"
#include "ps2/system.hpp"
#ifdef PS2G_HAS_NET
#include "net/control.hpp"
#include "net/direct.hpp"
#include "net/lockstep.hpp"
#endif

#include <chrono>
#include <cstdio>
#include <thread>
#include <utility>

namespace ps2g {

struct Match::Impl {
    std::function<bool()> closing;
    bool online = false, fast = true, stopped = false;
    int code = 0;
#ifdef PS2G_HAS_NET
    net::Control control;
    net::Direct driver;
    pads::OnlinePad pad;
    std::string game, phase, id;
    uint32_t first = 0;
    bool started = false;

    void status(const char *name, uint32_t n, const std::string &error = {}) {
        if (phase != name) {
            phase = name;
            std::printf("[match] %s frame=%u wins=%d,%d\n", name, n, driver.wins(0), driver.wins(1));
        }
        control.status(name, n, driver.wins(0), driver.wins(1), -1, error, id);
    }

    bool begin(const std::string &fight, uint32_t n) {
        std::string error;
        if (!driver.start(game, fight, started, error)) {
            std::fprintf(stderr, "[match] %s\n", error.c_str());
            status("idle", n, error);
            code = 6;
            return false;
        }
        fast = started = true;
        first = n;
        status(driver.phase(), n);
        return true;
    }

    bool local(uint32_t n, pads::State ports[2]) {
        if (closing() || control.closing()) return false;
        while (!started || phase == "idle") {
            if (!control.enabled() || closing() || control.closing()) return false;
            status("idle", n);
            net::Command cmd;
            if (control.poll(cmd) && cmd.cmd == "fight") {
                id = cmd.match;
                if (!begin(cmd.fight, n)) return false;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        net::PadInput scripted[2];
        bool live = false;
        driver.frame(n, scripted, live);
        status(driver.phase(), n);
        if (live) fast = false;
        for (int p = 0; p < 2; ++p) {
            if (live) ports[p].buttons &= driver.keys();
            else {
                ports[p] = {};
                ports[p].buttons = scripted[p].buttons;
            }
            ports[p].connected = true;
        }
        if (phase == "idle" && fast) {
            status("error", n, "The requested fight is unavailable.");
            code = 6;
            return false;
        }
        if (phase == "match_over" && !control.enabled()) return false;
        if (fast && n - first > 7200) {
            status("error", n, "The game did not reach the fight.");
            code = 6;
            return false;
        }
        return true;
    }
#endif
};

Match::Match() = default;
Match::~Match() { stop(); }

bool Match::start(const Settings &settings, const std::string &game, std::function<bool()> closing, bool can_go_back) {
    if (!settings.session && settings.ctl_dir.empty() && settings.fight.empty()) return true;
    impl_ = std::make_unique<Impl>();
    auto &m = *impl_;
    m.closing = std::move(closing);
#ifdef PS2G_HAS_NET
    m.game = game;
    ps2::set_pad_connected(0, true);
    ps2::set_pad_connected(1, true);
    if (settings.session) {
        net::lockstep::Setup setup{};
        setup.game = game;
        setup.boot_path = game == "tag1" ? "SLUS_200.01" : "SLUS_210.59";
        setup.settings = "usa";
        setup.closing = m.closing;
        setup.can_go_back = can_go_back;
        setup.end_frame = ps2::g_options.max_frames;
        setup.read_pad = [&m] {
            const auto n = ps2::frame_count();
            const auto first = pads::read(0, n), second = pads::read(1, n);
            const auto s = m.pad.pick(first, second);
            return net::PadInput{s.buttons, {s.rx, s.ry, s.lx, s.ly}};
        };
        if (!net::lockstep::start(setup)) {
            m.code = net::lockstep::exit_code();
            return false;
        }
        m.online = net::lockstep::active();
        return m.online;
    }
    if (!settings.ctl_dir.empty() && !m.control.open(settings.ctl_dir)) return false;
    return settings.fight.empty() || m.begin(settings.fight, 0);
#else
    (void)game;
    std::fputs("[match] This build has no direct fight or network module.\n", stderr);
    m.code = 6;
    return false;
#endif
}

bool Match::preparing(bool still) {
#ifdef PS2G_HAS_NET
    if (impl_ && impl_->online) {
        if (net::lockstep::preparing(still)) return true;
        ps2::halt("match ended");
        return false;
    }
    if (impl_ && impl_->control.enabled()) {
        impl_->control.graphics(still ? "preparing" : "");
        impl_->control.status(impl_->phase, 0, 0, 0, -1, {}, impl_->id);
    }
#endif
    return true;
}

bool Match::direct() const { return impl_ != nullptr; }
bool Match::fast() const { return impl_ && impl_->fast; }
bool Match::paced() const {
#ifdef PS2G_HAS_NET
    return impl_ && impl_->online && net::lockstep::paces();
#else
    return false;
#endif
}
int Match::exit_code() const { return impl_ ? impl_->code : 0; }

bool Match::frame(uint32_t n, pads::State ports[2]) {
    if (!impl_) return true;
#ifdef PS2G_HAS_NET
    if (impl_->online) {
        net::lockstep::vblank();
        impl_->fast = !net::lockstep::live();
        return true;
    }
    return impl_->local(n, ports);
#else
    (void)n;
    (void)ports;
    return false;
#endif
}

void Match::stop() {
    if (!impl_ || impl_->stopped) return;
    impl_->stopped = true;
#ifdef PS2G_HAS_NET
    if (impl_->online) {
        const int status = net::lockstep::finish();
        impl_->code = status == 14 ? 7 : status;
    }
#endif
}

}

