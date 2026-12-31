// SPDX-License-Identifier: GPL-3.0-or-later
#include "boot.hpp"
#include "messages.hpp"
#include "settings.hpp"

#include "modes.hpp"
#include "play/card_store.hpp"
#include "ps2/disc.hpp"
#include "ps2/system.hpp"
#ifdef T5_GAME_DLL
#include "gamedll/host_loader.hpp"
#else
#include "isa.hpp"
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>

#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string_view>
#include <vector>

// The engine's in-memory loader is also used for LoadExecPS2. Avoid a temporary
// executable and pass it the exact same bytes that were checked below.
namespace ps2 {
bool load_elf_data(const std::vector<std::uint8_t> &data, std::uint32_t &entry);
}

namespace ps2g {
namespace fs = std::filesystem;

namespace {

std::string utf8(const fs::path &p) {
    const auto s = p.u8string();
    return {s.begin(), s.end()};
}

struct Disc {
    const char *game, *boot;
    std::uint64_t size;
    const char *boot_sha256;
};
constexpr Disc discs[] = {
    {"t5ps2", "SLUS_210.59", 4483547136ull, "3ac56eda66cbd0b3fff22ccac961449a4f2690842c6c0b9839ab450c206fc7df"},
    {"tag1", "SLUS_200.01", 634030080ull, "8057ac6ffcdbe86f1956804797be85fca808811bf9ceb5e9e8dac1e4b05f889a"},
};

bool verified(std::vector<std::uint8_t> &image, const char *expected) {
    BCRYPT_ALG_HANDLE alg{};
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return false;
    std::array<UCHAR, 32> hash{};
    const auto code = BCryptHash(alg, nullptr, 0, image.data(), static_cast<ULONG>(image.size()),
                                 hash.data(), static_cast<ULONG>(hash.size()));
    BCryptCloseAlgorithmProvider(alg, 0);
    if (code < 0) return false;
    constexpr char hex[] = "0123456789abcdef";
    for (auto byte : hash)
        if (*expected++ != hex[byte >> 4] || *expected++ != hex[byte & 15]) return false;
    return true;
}

bool mount(const Settings &settings, const Disc &disc, std::vector<std::uint8_t> &image, std::string &error) {
    fs::path file;
    if (const auto *v = _wgetenv(L"PS2G_ISO"); v && *v) file = v;
    else file = fs::path(std::u8string(settings.iso.begin(), settings.iso.end()));

    std::error_code ec;
    const auto size = fs::file_size(file, ec);
    if (ec) {
        error = "Choose your disc image in the launcher.";
        return false;
    }
    if (size != disc.size) {
        error = std::string("Choose a complete USA disc image for ") + disc.boot + ".";
        return false;
    }
    auto input = std::shared_ptr<std::FILE>(_wfopen(file.c_str(), L"rb"), [](std::FILE *fp) {
        if (fp) std::fclose(fp);
    });
    if (!input) {
        error = "Cannot read the disc image. Check the file and try again.";
        return false;
    }
    // Keep the wide-path handle for the lifetime of the disc reader.
    ps2::g_options.disc_path.clear();
    ps2::disc::open(utf8(file), size, [input](std::uint64_t offset, void *out, std::size_t count) -> std::size_t {
        if (_fseeki64(input.get(), static_cast<long long>(offset), SEEK_SET)) return 0;
        return std::fread(out, 1, count, input.get());
    });
    const auto exe = ps2::disc::find(disc.boot);
    if (exe && !exe->directory && exe->size && exe->size < 32u * 1024 * 1024) {
        const auto sectors = (exe->size + ps2::disc::kSector - 1) / ps2::disc::kSector;
        image.resize(sectors * ps2::disc::kSector);
        if (ps2::disc::read(exe->sector, sectors, image.data())) {
            image.resize(exe->size);
            if (verified(image, disc.boot_sha256)) return true;
        }
    }
    error = std::string("The disc does not contain the supported USA version of ") + disc.boot + ".";
    return false;
}

bool register_code(const fs::path &root, const std::string &game, std::string &id, std::string &error) {
#ifdef T5_GAME_DLL
    Game code;
    if (!load_game(utf8(root / "game" / "game.dll"), code, error)) return false;
    std::string built;
    std::ifstream(root / "game" / "build_id.txt") >> built;
    if (code.game != game || code.build_id.size() != 16 || code.build_id != built) {
        error = "The game files do not match. Choose Build Game in the launcher.";
        return false;
    }
    if (const char *wanted = std::getenv("PS2G_NET_BUILD"); wanted && *wanted && _stricmp(wanted, built.c_str())) {
        error = "The session requires another game build. Restart the launcher and try again.";
        return false;
    }
    id = code.build_id;
    std::printf("[boot] %s game.dll, ISA %u\n", game.c_str(), code.isa);
#else
    (void)root;
    (void)id;
#ifdef PS2PLAY_STATIC_ID
    if (game != PS2PLAY_STATIC_ID) {
        error = "This developer build was linked for a different game.";
        return false;
    }
#endif
    t5::IsaChoice isa;
    if (!t5::choose_isa("auto", isa, error)) return false;
    t5::register_translated(isa);
    std::printf("[boot] %s linked, %s\n", game.c_str(), t5::describe(isa).c_str());
#endif
    return true;
}

} // namespace

// Only one local instance can own a card. Windows releases the lock even
// on abnormal exit. OPEN_ALWAYS accepts a stale lock after a power loss.
class Boot::Card {
public:
    ~Card() {
        store_.close();
        if (lock_ != INVALID_HANDLE_VALUE) CloseHandle(lock_);
    }

    std::optional<Problem> problem, notice;

    bool open(const fs::path &root, const std::string &game, std::string &error) {
        using t5::play::CardFile;
        using t5::play::check_card;
        std::error_code ec;
        fs::create_directories(root / "save", ec);
        if (ec) {
            problem = Problem::save;
            error = "Cannot create the save folder. Move the game to a writable folder.";
            return false;
        }
        const auto path = root / "save" / (game + ".ps2");
        const auto sibling = [&](const char *suffix) { return fs::path(path) += suffix; };
        lock_ = CreateFileW(sibling(".lock").c_str(), GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS,
                            FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (lock_ == INVALID_HANDLE_VALUE) {
            problem = GetLastError() == ERROR_SHARING_VIOLATION ? Problem::playing : Problem::save;
            error = "Cannot open the memory card for saving. Close any other game window and check the save folder.";
            return false;
        }
        const auto state = check_card(path);
        if (state == CardFile::damaged) {
            // A copy of uncertain contents is always preserved, even after
            // repeated interrupted recovery attempts.
            const auto aside = sibling((".damaged." + std::to_string(GetTickCount64())).c_str());
            if (!MoveFileW(path.c_str(), aside.c_str())) {
                problem = Problem::save;
                error = "Cannot recover the memory card. Check that the save folder is writable.";
                return false;
            }
            notice = Problem::card_empty;
            std::puts("[save] damaged card preserved separately");
        }
        if (state != CardFile::good) {
            if (check_card(sibling(".part")) == CardFile::good) {
                fs::rename(sibling(".part"), path, ec);
                if (!ec) std::puts("[save] completed an interrupted save");
            } else if (check_card(sibling(".bak")) == CardFile::good) {
                fs::copy_file(sibling(".bak"), path, ec);
                if (!ec) std::puts("[save] recovered the backup card");
            }
            if (ec) {
                problem = Problem::save;
                error = "Cannot restore the last save. Check the free space and try again.";
                return false;
            }
            if (notice && check_card(path) == CardFile::good) notice = Problem::card_backup;
        }

        store_.open(path);
        ps2::g_options.memcard_path = utf8(path);
        ps2::g_options.store_memcard = [this](auto *data, std::size_t size) { return store_.store(data, size); };
        return true;
    }

    bool close() {
        ps2::flush_memcard();
        ps2::g_options.store_memcard = {};
        store_.close();
        const auto error = store_.last_error();
        if (!error.empty()) std::printf("[save] %s\n", error.c_str());
        else if (store_.written()) std::printf("[save] committed %llu card images\n", static_cast<unsigned long long>(store_.written()));
        return error.empty();
    }

private:
    HANDLE lock_ = INVALID_HANDLE_VALUE;
    t5::play::CardStore store_;
};

Boot::Boot() = default;
Boot::~Boot() { finish(); }

bool Boot::start(const fs::path &root, const std::string &game, const Settings &settings, std::string &error,
                 const std::function<bool()> &before_boot) {
    const Disc *disc = nullptr;
    for (const auto &d : discs)
        if (game == d.game) disc = &d;
    if (!disc) {
        error = "Unknown game. Start the game from its launcher.";
        return false;
    }
    std::vector<std::uint8_t> image;
    if (!mount(settings, *disc, image, error) || !register_code(root, game, build_id, error)) return false;
    std::uint32_t entry{};
    if (!ps2::load_elf_data(image, entry)) {
        error = "Cannot start the program on this disc. Check the disc image.";
        return false;
    }
    auto &options = ps2::g_options;
    const bool direct = settings.session || !settings.fight.empty() || !settings.ctl_dir.empty();
    if (direct) {
        // The network session may already have chosen the clock from its seed.
        if (options.rtc < 0) options.rtc = 1735689600;
    } else if (const char *rtc = std::getenv("PS2G_RTC"); rtc && *rtc) {
        const char *end = rtc + std::char_traits<char>::length(rtc);
        std::int64_t value{};
        auto parsed = std::from_chars(rtc, end, value);
        if (parsed.ec == std::errc{} && parsed.ptr == end && value >= 0) options.rtc = value;
    }
    // A direct match always starts without a card, independent of either
    // player's local progress. Headless audit comparison uses the same setup.
    const char *no_card = std::getenv("PS2G_NO_CARD");
    if (!direct && !(no_card && std::string_view(no_card) == "1")) {
        auto card = std::make_unique<Card>();
        const bool open = card->open(root, game, error);
        problem = card->problem;
        notice = card->notice;
        if (!open) return false;
        card_ = std::move(card);
    } else {
        options.memcard_path.clear();
        options.store_memcard = {};
    }
    if (game == "t5ps2") t5::install_modes();
    if (settings.session) {
        if (!std::getenv("PS2G_NET_CARD")) _putenv_s("PS2G_NET_CARD", "none");
        if (!std::getenv("PS2G_NET_DIR")) _putenv_s("PS2G_NET_DIR", utf8(root / "logs").c_str());
        if (!build_id.empty() && !std::getenv("PS2G_NET_BUILD")) _putenv_s("PS2G_NET_BUILD", build_id.c_str());
    }
    if (!before_boot()) {
        error = "Could not start the match.";
        return false;
    }
    const char *arg = direct ? nullptr : std::getenv("PS2G_BOOT_ARGV");
    ps2::boot(entry, {arg && *arg ? arg : disc->boot});
    return true;
}

bool Boot::finish() {
    if (!card_) return true;
    const bool ok = card_->close();
    card_.reset();
    return ok;
}

} // namespace ps2g

