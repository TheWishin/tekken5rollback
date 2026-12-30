// SPDX-License-Identifier: GPL-3.0-or-later
// When a match counts: the rule behind "match_result_proven" of the result file.
#pragma once

namespace net {

struct Outcome {
    bool ended = false;     // the match driver saw the game's own end of the match (match::Phase::MatchOver)
    bool agreed = false;    // both machines had the same state and the same score at that frame
    int winner = 0;         // 1, 2, or 0: the game called it a draw
    int wins[2]{};
};

// A draw (Tekken: both took their last round together) is as good a result as a win. An aborted fight also has no
// winner and equal rounds, so the numbers alone never prove a draw: the end the driver saw does.
constexpr bool proven(const Outcome &o) {
    if (!o.ended || !o.agreed) return false;
    if (o.winner == 0) return o.wins[0] == o.wins[1];
    if (o.winner == 1) return o.wins[0] > o.wins[1];
    return o.winner == 2 && o.wins[1] > o.wins[0];
}

}
