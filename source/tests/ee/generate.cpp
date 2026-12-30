#include "cases.hpp"
#include "codegen.hpp"
#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const ee::Cases tests = ee::vectors();
    if (tests.size() * ee::stride > 65536) return 2;
    const ee::u32 end = ee::base + tests.size() * ee::stride;
    std::vector<std::uint8_t> bytes(end - ee::base);
    std::vector<ee::u32> entries;
    // Undecodable padding ends the analyser's walk after each fragment.
    constexpr ee::u32 gap = 0x48000000;
    for (size_t i = 0; i < bytes.size(); i += 4)
        std::memcpy(bytes.data()+i, &gap, 4);
    std::array<unsigned, static_cast<unsigned>(recomp::Op::Count)> counts{};
    bool ok = true;
    for (const auto& x : tests) {
        auto decoded = recomp::decode(x.word, x.pc);
        if (decoded.op != x.op || x.op == recomp::Op::Invalid) {
            std::fprintf(stderr, "%s %s %08x decoded as %s\n", recomp::name(x.op),
                         x.label.c_str(), x.word, recomp::name(decoded.op));
            ok = false;
        }
        ++counts[static_cast<unsigned>(x.op)];
        const auto off = x.pc - ee::base;
        std::memcpy(bytes.data()+off, &x.word, 4);
        entries.push_back(x.pc);
        if (recomp::has_delay_slot(x.op)) {
            std::memcpy(bytes.data()+off+4, &x.delay, 4);
        }
    }
    for (unsigned i = 1; i < counts.size(); ++i) {
        if (!counts[i]) {
            std::fprintf(stderr, "Missing instruction %s\n", recomp::name(static_cast<recomp::Op>(i)));
            ok = false;
        }
    }
    if (!ok) return 1;
    auto image = recomp::Image::raw(ee::base, std::move(bytes), {ee::base, end});
    auto p = recomp::analyse(image, entries);
    for (const auto& x : tests) {
        if (!p.is_code(x.pc) || !p.entries.contains(x.pc) ||
            p.is_code(x.pc+4) != recomp::has_delay_slot(x.op) || p.is_code(x.pc+8)) {
            std::fprintf(stderr, "Unexpected code extent for %s %s\n", recomp::name(x.op), x.label.c_str());
            return 1;
        }
    }
    recomp::generate({{&image, &p}}, {argv[1], 16});
}
