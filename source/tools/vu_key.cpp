// SPDX-License-Identifier: GPL-3.0-or-later
// vu_key <16384-byte VU1 code image> <entry (hex)>...   prints "<key>_<entry>", the name vurecomp and the runtime give the program
// that starts at that entry of the image. Maintainer tool: names entries no recorded run has reached (tools/vu_recipe.py --entries).
#include "ps2/vu_ops.hpp"

#include <cstdio>
#include <cstdlib>
#include <vector>

int main(int argc, char **argv) {
    if (argc < 3) return std::fprintf(stderr, "usage: vu_key <image.bin> <entry hex>...\n"), 2;
    std::vector<std::uint8_t> code(16384);
    std::FILE *f = std::fopen(argv[1], "rb");
    if (!f || std::fread(code.data(), 1, code.size(), f) != code.size()) return std::fprintf(stderr, "%s: not a 16384-byte image\n", argv[1]), 1;
    std::fclose(f);
    for (int i = 2; i < argc; ++i) {
        const std::uint32_t entry = static_cast<std::uint32_t>(std::strtoul(argv[i], nullptr, 16)) & 16383u;
        const auto pcs = ps2::vu::reachable(code.data(), 16383u, entry);
        std::printf("%016llX_%04X%s\n", static_cast<unsigned long long>(ps2::vu::program_key(code.data(), pcs, entry)), entry,
                    ps2::vu::branch_in_delay_slot(code.data(), 16383u, entry) ? " branch-in-delay-slot" : "");
    }
    return 0;
}
