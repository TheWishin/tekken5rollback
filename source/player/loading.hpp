// SPDX-License-Identifier: GPL-3.0-or-later
// What the game window says until the game shows its first picture: a big line, a small line and a moving bar.
// A child window drawn with GDI, so it does not depend on the renderer. It never takes the focus, a key or a click.
#pragma once

#include <string>

namespace ps2g {

class Loading {
public:
    // Main thread only, like the window it lies in. It follows that window's size and DPI by itself.
    // `match` chooses the default text when PS2G_LOADING_TEXT is missing.
    void show(void *parent, bool match);
    void paint();   // now, not with the next events: the renderer starts next and takes a second
    void hide();
    bool visible() const { return window_ != nullptr; }

private:
    void *window_ = nullptr;
};

// PS2G_LOADING_TEXT: the big and the small line, divided by a line break (or by the two characters \n).
void loading_lines(std::wstring text, bool match, std::wstring &big, std::wstring &small_line);

}
