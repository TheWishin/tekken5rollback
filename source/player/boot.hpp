// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace ps2g {

struct Settings;

// One machine per process. The game thread owns the machine and its card.
class Boot {
public:
    Boot();
    ~Boot();
    bool start(const std::filesystem::path &root, const std::string &game, const Settings &settings, std::string &error,
               const std::function<bool()> &before_boot);
    // After ps2::run, while the machine's card is still accessible.
    bool finish();
    std::string build_id;

private:
    class Card;
    std::unique_ptr<Card> card_;
};

}
