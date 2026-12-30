// Modified by the Rollback project on 2026-12-30. Based on Tekken 5 Native Recomp v0.2.0 (Apache-2.0).
// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Tekken 5 Native Recomp contributors
// The user's own disc: SHA-256, read-only ISO9660 access, module archive and its LZSS, and the program image.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <vector>

namespace t5::disc {

using Bytes = std::vector<std::uint8_t>;

class Sha256 {
public:
    void update(std::span<const std::uint8_t> data);
    std::string hex();  // finishes the hash

private:
    void block(const std::uint8_t *p);
    std::array<std::uint32_t, 8> h_{0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A, 0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19};
    std::array<std::uint8_t, 64> tail_{};
    std::uint64_t length_{};
};
std::string sha256(std::span<const std::uint8_t> data);

struct File {
    std::string name;
    std::uint32_t lba;
    std::uint32_t size;
};

// Root directory only: this disc has no other. Every size and extent is checked against the image.
class Iso {
public:
    explicit Iso(const std::filesystem::path &path);
    const std::vector<File> &files() const { return files_; }
    const File &file(const std::string &name) const;
    std::uint64_t size() const { return size_; }
    Bytes read(std::uint64_t offset, std::size_t count);
    Bytes read(const File &f) { return read(std::uint64_t{f.lba} * 2048u, f.size); }
    std::string sha256_whole();

private:
    std::ifstream in_;
    std::uint64_t size_{};
    std::vector<File> files_;
};

// LZSS of the module archive. Throws on any truncated stream, reference before the start or output over max_output.
// consumed: compressed bytes used, which must equal the declared size.
Bytes lzss_decode(std::span<const std::uint8_t> in, std::size_t max_output, std::size_t &consumed);

struct ArchiveEntry {
    std::uint32_t offset, size;
};
std::vector<ArchiveEntry> read_archive_index(std::span<const std::uint8_t> header, std::uint64_t archive_size);

// This work copy: Tekken 5, USA, SLUS_210.59, disc version 1.00.
inline constexpr const char *kIsoSha256 = "a4bf7db314137b8238578a544fe960221da3040f3f4fd4f493de4bb7ef24d7fc";
inline constexpr const char *kBootSha256 = "3ac56eda66cbd0b3fff22ccac961449a4f2690842c6c0b9839ab450c206fc7df";
inline constexpr const char *kMainSha256 = "fae1888fd9519670739b503da3c74025d61201667216e0a7075d525cd7147726";
inline constexpr const char *kSecondSha256 = "56572146b01505830ba2a07bdb2f590a124105b9fd3d67c8f2385d42c72caeab";
inline constexpr std::uint32_t kMainAddress = 0x1F0180, kSecondAddress = 0x488000;
// End of the EE code of each module: the last "jr ra" and its delay slot (tools/inventory.py), padding included.
inline constexpr std::uint32_t kMainCodeEnd = 0x376760, kSecondCodeEnd = 0x515A40;

struct Segment {
    std::string name;
    std::uint32_t address;
    Bytes bytes;
    bool executable;
};

struct GameImage {
    std::uint32_t entry;
    std::vector<Segment> segments;  // sorted, without overlaps
};

// Boot ELF plus modules 5 and 6 at their load addresses. Throws when a hash, a range or an overlap is not the expected.
GameImage compose_main_image(Iso &iso);
// The image as one ELF32 little-endian MIPS file, the input of the recompiler's analysis. Protected content:
// it only ever goes to an ignored directory.
Bytes to_elf(const GameImage &image);

}
