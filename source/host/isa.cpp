// Modified by the Rollback project on 2026-12-30. Based on Tekken 5 Native Recomp v0.2.0 (Apache-2.0).
// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Tekken 5 Native Recomp contributors
#include "isa.hpp"

#include <algorithm>

#ifdef T5_GAME_DLL
#include "host_loader.hpp"  // ours: the translated code is game.dll (engine/gamedll)

#include <cstdio>
#include <cstdlib>
#else
void register_generated_code();
void register_generated_vu();
#endif
#ifdef T5_ISA_VARIANTS
void register_generated_code_sse41();
void register_generated_vu_sse41();
void register_generated_code_avx2();
void register_generated_vu_avx2();
#endif

namespace t5 {

namespace {

const char *text(simd::Isa isa) { return isa == simd::Isa::Scalar ? "sse2" : simd::name(isa); }

bool parse(const std::string &s, simd::Isa &out) {
    if (s == "sse2") out = simd::Isa::Scalar;
    else if (s == "sse41") out = simd::Isa::Sse41;
    else if (s == "avx2") out = simd::Isa::Avx2;
    else return false;
    return true;
}

bool built(simd::Isa isa) {
#ifdef T5_ISA_VARIANTS
    (void)isa;
    return true;
#else
    return isa == simd::Isa::Scalar;
#endif
}

}

bool choose_isa(const std::string &request, IsaChoice &choice, std::string &error) {
    const simd::CpuFeatures cpu = simd::detect();
    const auto usable = [&](simd::Isa isa) { return built(isa) && (isa == simd::Isa::Scalar || cpu.usable(isa)); };
    simd::Isa best = simd::Isa::Scalar;
    for (const simd::Isa isa : {simd::Isa::Sse41, simd::Isa::Avx2})
        if (usable(isa)) best = isa;
    choice = {best, best};
    if (request.empty() || request == "auto") return true;
    std::size_t at = 0;
    while (at <= request.size()) {
        const std::size_t comma = std::min(request.find(',', at), request.size());
        const std::string item = request.substr(at, comma - at);
        const std::size_t eq = item.find('=');
        const std::string family = eq == std::string::npos ? "" : item.substr(0, eq), value = eq == std::string::npos ? item : item.substr(eq + 1);
        simd::Isa isa;
        if (!parse(value, isa) || (!family.empty() && family != "ee" && family != "vu1")) {
            error = "unknown ISA request " + item;
            return false;
        }
        if (!usable(isa)) {
            error = value + (built(isa) ? " is not usable on this CPU" : " is not in this build");
            return false;
        }
        if (family != "vu1") choice.ee = isa;
        if (family != "ee") choice.vu1 = isa;
        at = comma + 1;
    }
    return true;
}

void register_translated(const IsaChoice &choice) {
#ifdef T5_GAME_DLL
    // Ours: nothing translated is linked in. game.dll says which instruction set it was compiled for.
    (void)choice;
    ps2g::Game game;
    std::string error;
    if (!ps2g::load_game("", game, error)) {
        std::fprintf(stderr, "[game] %s\n", error.c_str());
        std::exit(5);
    }
    const simd::Isa needs = game.isa == 2 ? simd::Isa::Avx2 : game.isa == 1 ? simd::Isa::Sse41 : simd::Isa::Scalar;
    std::fprintf(stderr, "[game] %s: %s, build %s, %s%s\n", game.path.c_str(), game.game.c_str(), game.build_id.c_str(), text(needs), game.has_vu1 ? ", VU1 translated" : "");
#elif defined(T5_ISA_VARIANTS)
    if (choice.ee == simd::Isa::Avx2) register_generated_code_avx2();
    else if (choice.ee == simd::Isa::Sse41) register_generated_code_sse41();
    else register_generated_code();
    if (choice.vu1 == simd::Isa::Avx2) register_generated_vu_avx2();
    else if (choice.vu1 == simd::Isa::Sse41) register_generated_vu_sse41();
    else register_generated_vu();
#else
    (void)choice;
    register_generated_code();
    register_generated_vu();
#endif
}

std::string describe(const IsaChoice &choice) { return std::string("EE ") + text(choice.ee) + ", VU1 " + text(choice.vu1); }

}
