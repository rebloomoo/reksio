#pragma once
// a small right click menu drawn over the game's picture, desktop and web. the debug overlay's is
// one of them (debugmenu.h); the tas work adds entries of its own through the same api.
//
// api:
//   - MenuEntry: a row: its label, whether it can be picked, and what picking it does (run after the menu closed)
//   - entriesAt: asked on each open with the point, gives the rows (the owner's builders, in order: debugmenu.h)
//   - handle(MenuInput): the one way in. an open, the pointer's moves, presses and lifts, the keys' up, down, pick and
//     close all come through it, and nothing else changes the menu's state, so a recording of the inputs given to it
//     (recorded, called with each one) played back into handle shows the same menu, highlight and picks
//   - draw(surface): over a copy of the picture, after the game's cursor
// the look: the debug overlay's 5x7 font, a black box at 70% over the picture with 3 px round the text of each row,
// the lit row on #aaaaaa at 80%, a row that cannot be picked in grey. the highlight follows navgrid.h's one rule:
// a move of the mouse lights the row under it (or none), the keys take over until the next real move
#include "gfx/surface.h"
#include "platform/navgrid.h"

#include <functional>
#include <string>
#include <vector>

namespace bloomoo::platform {

struct MenuEntry {
    std::string label;
    bool enabled = true;
    std::function<void()> action;
};

// x, y in picture pixels. Open opens at x, y (again there when it is open); a Press outside the menu closes it, a
// Lift over a row that can be picked after a press in the menu picks it; Up, Down move the highlight round the rows
// that can be picked; Pick picks the lit one; Close closes
struct MenuInput {
    enum Kind { Open, Move, Press, Lift, Up, Down, Pick, Close } kind = Move;
    int x = 0, y = 0;
};

class ContextMenu {
public:
    static constexpr int kMargin = 3;      // round the text of a row
    static constexpr int kGlyphH = 7;      // the debug font's
    static constexpr int kRowH = kGlyphH + 2 * kMargin;

    std::function<std::vector<MenuEntry>(int x, int y)> entriesAt;
    std::function<void(const MenuInput&)> recorded;
    int screenW = 800, screenH = 600;

    // whether the menu took the input (any input while it is open, and an open)
    bool handle(const MenuInput& in);
    bool isOpen() const { return open_; }
    void draw(gfx::Surface& s) const;

    // for the checks and the owner
    const std::vector<MenuEntry>& entries() const { return entries_; }
    int highlight() const { return lit_; }
    gfx::Rect box() const { return box_; }
    // the row at x, y, -1 for none
    int rowAt(int x, int y) const;
    // the point it was opened at
    int openX() const { return openX_; }
    int openY() const { return openY_; }

private:
    void close();
    void pick(int row);
    bool open_ = false;
    bool pressed_ = false;  // a press began inside the menu
    std::vector<MenuEntry> entries_;
    int lit_ = -1;
    int col_ = -1;
    int openX_ = 0, openY_ = 0;
    gfx::Rect box_{};
    HoverOwner hover_;
};

}
