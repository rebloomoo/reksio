#pragma once
// the window had none of the pointer for a while: a system dialog had it (load save, download, load
// custom iso), another app had the focus (alt tab), a pane over the picture went away (the launcher's "saves
// replaced"), the game started again under the pointer. what normal play has is put back: the window raised and given
// the input again, sdl's cursor applied anew (macos shows its own arrow over a window that is not the key one, whatever
// sdl hid; the dialog leaves it so), a scene's locked pointer (magic) locked again, and one move where the pointer is
// in sdl's queue, for whatever has the input (the launcher, the box, the game) to take as any move
#include <functional>

struct SDL_Window;

namespace bloomoo::platform {

// the window it is all for (the launcher's, which the game keeps)
void setPointerWindow(SDL_Window* w);
// the checks: where the pointer is in the window's coordinates (false: not known); empty: the system's
void setPointerQuery(std::function<bool(float& x, float& y)> q);

struct PointerBack {
    // raise and focus the window (after a dialog: the system leaves another one key). not on a focus already gained
    bool raise = true;
    // one move at the pointer. not where the game's mouse must stay: a locked pointer (magic, its moves relative, the
    // pointer elsewhere means nothing) or a state's own point
    bool move = true;
};
void pointerBack(const PointerBack& what);

// for the checks: what the last pointerBack did, and how many there were
struct PointerBackDone {
    int count = 0;
    bool raised = false, cursorApplied = false, relocked = false, moved = false;
    float x = 0, y = 0;
};
const PointerBackDone& lastPointerBack();

}
