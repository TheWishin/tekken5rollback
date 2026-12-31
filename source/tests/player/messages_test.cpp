// SPDX-License-Identifier: GPL-3.0-or-later
// The player's messages on their own: every problem has its own sentence in seven languages, a second start names the
// game that is open, a damaged card names the folder with the old file. No game, no window.
#include "messages.hpp"

#include <cstdio>
#include <set>

using ps2g::Problem;

int main() {
    int failed = 0;
    const auto check = [&](bool ok, const char *what, const char *language) {
        if (!ok) ++failed, std::printf("FAILED: %s (%s)\n", what, language);
    };
    for (const char *language : {"en", "de", "es", "fr", "pt-BR", "ja", "ko"}) {
        std::set<std::string> seen;
        for (int p = 0; p <= static_cast<int>(Problem::card_empty); ++p) {
            const char *text = ps2g::message(static_cast<Problem>(p), language);
            check(text && *text, "a sentence for every problem", language);
            check(text && seen.insert(text).second, "no sentence twice", language);
        }
        for (Problem p : {Problem::card_backup, Problem::card_empty})
            check(std::string(ps2g::message(p, language)).find("save") != std::string::npos, "the folder of the card", language);
        check(std::string_view(ps2g::message(Problem::playing, language)) != ps2g::message(Problem::boot, language),
              "an open game is not a wrong disc", language);
    }
    check(std::string_view(ps2g::message(Problem::playing, "de")).starts_with("Das Spiel läuft bereits"), "wording", "de");
    std::printf(failed ? "%d FAILED\n" : "ALL PASSED\n", failed);
    return failed != 0;
}
