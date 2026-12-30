// SPDX-License-Identifier: GPL-3.0-or-later
#include "host_loader.hpp"
#include "../runtime/src/skips.hpp"

#include "ps2/generated.hpp"
#include "ps2/vu_ops.hpp"
#if __has_include("ps2/vu0_ops.hpp")
#include "ps2/vu0_ops.hpp"
#define PS2G_VU0_API
#endif

#include "ps2g_abi.h"
#include "simd/cpu_features.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace ps2g {

namespace {

// The index of every entry is its place: host_api.inc is written in that order, and this checks it.
const Ps2gFunction kFunctions[] = {
#define X(index, ret, name, params, args) reinterpret_cast<Ps2gFunction>(static_cast<ret (*) params>(&name)),
#include "host_api.inc"
#undef X
};
constexpr int kOrder[] = {
#define X(index, ret, name, params, args) index,
#include "host_api.inc"
#undef X
};
constexpr bool in_order() {
    for (int i = 0; i < static_cast<int>(sizeof kOrder / sizeof kOrder[0]); ++i)
        if (kOrder[i] != i) return false;
    return true;
}
static_assert(in_order(), "host_api.inc: the indexes must count up from 0 without gaps");

}

bool load_game(const std::string &path, Game &out, std::string &error) {
#ifdef _WIN32
    std::filesystem::path file;
    bool installed = false;
    if (!path.empty()) {
        file = std::filesystem::path(std::u8string(path.begin(), path.end()));
    } else if (const wchar_t *env = _wgetenv(L"PS2G_GAME_DLL"); env && *env) {
        file = env;
    } else {
        wchar_t self[32768];
        const DWORD n = GetModuleFileNameW(nullptr, self, 32768);
        if (!n || n >= 32768) {
            error = "Cannot find the game folder. Open the launcher again.";
            return false;
        }
        const auto dir = std::filesystem::path(std::wstring(self, n)).parent_path();
        installed = !_wcsicmp(dir.filename().c_str(), L"runtime") && !_wcsicmp(dir.parent_path().filename().c_str(), L"bin");
        file = installed ? dir.parent_path().parent_path() / L"game" / L"game.dll" : dir / L"game.dll";
    }
    std::error_code ec;
    file = std::filesystem::absolute(file, ec);
    const auto shown = file.u8string();  // UTF-8, as the log is
    out.path.assign(shown.begin(), shown.end());
    if (!std::filesystem::is_regular_file(file, ec)) {
        error = out.path + " is missing: the game was not built yet (press Build in the launcher)";
        return false;
    }
    // The full path and no search: nothing but this file can be loaded.
    const HMODULE dll = LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll) {
        error = out.path + " cannot be loaded (Windows error " + std::to_string(GetLastError()) + "): build the game again";
        return false;
    }
    const auto info_fn = reinterpret_cast<Ps2gGameInfoFn>(reinterpret_cast<void *>(GetProcAddress(dll, "ps2g_game_info")));
    const auto register_fn = reinterpret_cast<Ps2gGameRegisterFn>(reinterpret_cast<void *>(GetProcAddress(dll, "ps2g_game_register")));
    const Ps2gGameInfo *info = info_fn && register_fn ? info_fn() : nullptr;
    if (!info || info->abi != PS2G_ABI || info->size != sizeof(Ps2gGameInfo)) {
        error = out.path + " was built for another version of the game program: build the game again";
        FreeLibrary(dll);
        return false;
    }
    out.game = info->game ? info->game : "";
    out.build_id = info->build_id ? info->build_id : "";
    out.isa = info->isa;
    out.has_vu1 = info->has_vu1 != 0;
    if (installed) {
        std::ifstream marker(file.parent_path() / L"build_id.txt");
        std::string id;
        if (!(marker >> id) || id.size() != 16 || id != out.build_id) {
            error = "The game build is incomplete. Press Build in the launcher to finish.";
            FreeLibrary(dll);
            return false;
        }
    }
    // Registration itself enters translated units' object files and can already require the selected ISA.
    using t5::simd::Isa;
    if (out.isa > 2 || (out.isa && !t5::simd::detect().usable(out.isa == 2 ? Isa::Avx2 : Isa::Sse41))) {
        error = out.path + " was built for a different processor. Press Build in the launcher on this PC.";
        FreeLibrary(dll);
        return false;
    }
    Ps2gHost host{};
    host.abi = PS2G_ABI;
    host.size = sizeof(Ps2gHost);
    host.cpu_size = sizeof(ps2::Cpu);
    host.vu_size = sizeof(ps2::Vu0Regs);
    host.unit_size = sizeof(ps2::UnitInfo);
    host.function_count = static_cast<std::uint32_t>(sizeof kFunctions / sizeof kFunctions[0]);
    host.ram = ps2::g_ram;
    host.spr = ps2::g_spr;
    host.watch_on = &ps2::g_watch_on;
    host.watch_base = &ps2::g_watch_base;
    host.watch_end = &ps2::g_watch_end;
    host.functions = kFunctions;
    const int code = register_fn(&host);
    if (code != PS2G_OK) {
        static const char *const kWhy[] = {"", "another version of the boundary", "another layout of the processor state", "main memory at another place",
                                           "functions this game program does not have"};
        error = out.path + " does not fit this game program (" + (code >= 1 && code <= 4 ? kWhy[code] : "unknown reason") + "): build the game again";
        FreeLibrary(dll);
        return false;
    }
    ps2::skips::select(out.game);
    return true;
#else
    (void)path;
    (void)out;
    error = "game.dll is a Windows build";
    return false;
#endif
}

}
