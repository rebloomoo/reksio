#pragma once
// the keys' way over the launcher's boxes (gamepicker.h Picker) and over the rows of its panes (Modal: the settings, a
// game's menu, the game options box with its save states), and the one rule of their highlight:
// any move of the mouse lights what is under the pointer, or nothing when it is over nothing, over what the keys lit;
// it stays the mouse's until the next key, which goes on from what is lit (the first item when nothing is). a mouse
// event that does not move the pointer (one sent again, a pane rebuilt under a still pointer) leaves what the keys
// lit: one highlight at a time, no flicker
#include <utility>
#include <vector>

namespace bloomoo::platform {

class HoverOwner {
public:
    // a move of the mouse to x, y: whether it decides the highlight (always while the mouse has it; while the keys
    // have it only when the pointer moved, and then it is the mouse's again)
    bool mouseMove(int x, int y) {
        const bool moved = x != x_ || y != y_;
        x_ = x, y_ = y;
        if (!keys_ || moved) {
            keys_ = false;
            return true;
        }
        return false;
    }
    // a press or a lift: the mouse's, where it is
    void mouseButton(int x, int y) {
        x_ = x, y_ = y;
        keys_ = false;
    }
    // a key that moves the highlight: the keys' from now on
    void key() { keys_ = true; }
    bool keys() const { return keys_; }

private:
    bool keys_ = false;
    int x_ = -100000, y_ = -100000;
};

enum class NavDir { Up, Down, Left, Right };

// the box the keys go to from `from` (-1 none) among boxes given by their middles: none lit, the first that can be
// picked; else of those that can be picked whose middle lies that way, one on the same row (up and down: column)
// first, then the nearest that way, then the least aside. `from` when there is none that way (no wrap)
int navSpatial(const std::vector<std::pair<int, int>>& middles, const std::vector<bool>& can, int from, NavDir d);

// the row the keys go to over a pane's rows: line[i] the line row i sits on (the rows of a line side by side),
// button[i] whether it is a button. none lit (or a row that is no button), the first button. up and down go to the
// next line that has buttons, round at the ends, onto the button at `col` of it (the last one when it has fewer);
// col < 0 takes the column of `from` and keeps it there, so it stays over lines of one button. left and right go
// to the button beside on the same line (none past its ends) and set col to it
int navLines(const std::vector<int>& line, const std::vector<bool>& button, int from, NavDir d, int& col);

}
