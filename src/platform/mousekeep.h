#pragma once
// the game's mouse kept with the pointer where the game itself does not hear it: a box over the
// game closing, a scene that recentred the pointer ending, a state loading. app_main.cpp feeds it a frame at a time;
// what it decides goes through engine::Input (a move told as a real one, a warp of the system's pointer)
#include "engine/input.h"
#include "engine/state/container.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <utility>

namespace bloomoo::platform {

class MouseKeep {
public:
    // the frame's state. box: the game box (desktop) or the page's save box is up. leaving: the box's close ended
    // the game for a load (a state's, the saves'). recentred: the scene recentres the pointer and draws its own
    // cursor at cursorX, cursorY (GameProfile::recentredCursor). pointerKnown, pointerX, pointerY: the system's
    // pointer in game pixels (a mouse; a finger is none)
    struct Frame {
        bool box = false;
        bool leaving = false;
        bool recentred = false;
        int cursorX = 0, cursorY = 0;
        bool pointerKnown = false;
        int pointerX = 0, pointerY = 0;
    };

    // one frame, before its passes. true: the box closed in it (the game's mouse put at the pointer, or magic's
    // pointer back at its warp): the frame should run a pass before it shows a picture, so the game's own cursor
    // (ric's G_CURSOR, drawn from MOUSE ONMOVE in a pass) is at the pointer in the first picture without the box
    bool frame(engine::Input& in, const Frame& f) {
        bool closed = false;
        // the box closed: the moves over it were the box's. the game's mouse to the pointer as a move of it; a
        // recentring scene gets the pointer back at its warp's point (where its script left it), no move. not when
        // the box ended the game for a load: the state's point wins. nor a pointer the scene's warps are held off
        // (Input::hostWarpOff: locked, or let go for the box): it is at the wand and the lock is taken there again; a
        // warp to 400,300 here moved sdl's point from the wand the lock had just followed, and sdl's own let go
        // (another app's focus) showed the pointer at the centre
        if (boxWas_ && !f.box && !f.leaving) {
            closed = true;
            int wx = 0, wy = 0;
            if (f.recentred) {
                if (!in.hostWarpOff && in.lastWarp(wx, wy) && in.warpCursor) in.warpCursor(wx, wy);
            } else if (f.pointerKnown && (f.pointerX != in.mouseX() || f.pointerY != in.mouseY())) {
                in.mouseMoved(f.pointerX, f.pointerY);
            }
        }
        boxWas_ = f.box;
        // a recentring scene ended: the pointer to where its cursor was left, told there (Input::leaveRecentred), so
        // the next scene's cursor goes on from it and does not jump to the warp's point at the first move
        if (wasRecentred_ && !f.recentred) in.leaveRecentred(leftX_, leftY_);
        if (f.recentred) leftX_ = f.cursorX, leftY_ = f.cursorY;
        wasRecentred_ = f.recentred;
        return closed;
    }

    // before a state's start: the system's pointer to the state's point (state.json mouseX / mouseY), so the redraws
    // while it loads draw the cursor there and not where the pointer was over the box. false: no point, no warp
    static bool beforeStart(const engine::state::Meta& m, const std::function<void(int, int)>& warp) {
        if (!m.hasMouse || !warp) return false;
        warp(m.mouseX, m.mouseY);
        return true;
    }

    // where the box opens, its hover decided there at once: the real pointer when the window has a mouse's (after a
    // load or a game started again the game's mouse can be the state's point with the pointer elsewhere), else the
    // game's mouse (a finger, a scripted run). in a scene that recentres the pointer the scene's own cursor (the wand):
    // the game's mouse is its warp's point there (ric's magic: 400,300, the window's centre) and a locked pointer's
    // place means nothing (the box's
    // hand drawn at the game's 400,300 for its first frame)
    static void boxPoint(const Frame& f, const engine::Input& in, int& x, int& y) {
        x = in.mouseX(), y = in.mouseY();
        if (f.recentred) x = f.cursorX, y = f.cursorY;
        else if (f.pointerKnown) x = f.pointerX, y = f.pointerY;
    }

    // a locked pointer's moves (sdl's relative mode: the system's pointer hidden and still, its moves only) as a
    // mouse under the game's warps moves: from where the game's mouse is, the fractions of a game pixel carried over,
    // kept inside the picture. false: no whole pixel yet
    struct Relative {
        float restX = 0, restY = 0;
        void reset() { restX = restY = 0; }
        bool step(float gdx, float gdy, int fromX, int fromY, int w, int h, int& x, int& y) {
            restX += gdx;
            restY += gdy;
            const int mx = (int)restX, my = (int)restY;
            restX -= (float)mx;
            restY -= (float)my;
            if (!mx && !my) return false;
            x = std::clamp(fromX + mx, 0, w - 1);
            y = std::clamp(fromY + my, 0, h - 1);
            return true;
        }
    };

private:
    bool boxWas_ = false;
    bool wasRecentred_ = false;
    int leftX_ = 0, leftY_ = 0;
};

// the locked pointer (sdl's relative mode: magic on the desktop) taken and let go with the system's pointer never shown
// where sdl parks it. sdl 3.4.18 on
// macos: taking the lock warps the pointer to the window's centre, still shown, then holds it there hidden
// (SDL_cocoamouse.m Cocoa_SetRelativeMouseMode :377-379, CGAssociateMouseAndMouseCursorPosition(NO) :382, [NSCursor
// hide] :392); letting go shows it there first (:385, [NSCursor unhide] :394) and only then warps it to sdl's own point
// (SDL_mouse.c SDL_SetRelativeMouseMode :1393), which the relative moves took their own way, not the wand's. so: sdl's
// point kept at the wand while locked (a warp in relative mode moves sdl's point alone, no pointer, no event:
// SDL_mouse.c :1271-1283), the hidden pointer parked at the wand once the lock is taken and again before it is let go;
// the cursor hidden a frame before the lock is taken, and over the let go until the frame after it, when the warp has
// landed. sdl's own let go (another app's focus, SDL_keyboard.c :370) warps to the wand too
class PointerLock {
public:
    // what it does to sdl (app_main.cpp), stubs in the checks. relative: SDL_SetWindowRelativeMouseMode. warp:
    // SDL_WarpMouseInWindow (locked: sdl's point alone). park: the system's pointer itself to a point of the window
    // (SDL_WarpMouseGlobal; empty where there is none to move). visible, hide, show: SDL_CursorVisible, SDL_HideCursor,
    // SDL_ShowCursor. now: SDL_GetTicksNS, the clock of the events' timestamps
    struct Ops {
        std::function<bool(bool)> relative;
        std::function<void(float, float)> warp, park;
        std::function<bool()> visible;
        std::function<void()> hide, show;
        std::function<uint64_t()> now;
    };
    explicit PointerLock(Ops o) : ops_(std::move(o)) {}

    bool locked() const { return locked_; }
    // the scene's own warps (magic's MOUSE^SETPOSITION(400,300) at every move) stay off the system's pointer
    // (Input::hostWarpOff): while locked, and after a let go inside the scene (the box, another app's focus) until
    // the scene has ended (sceneLeft). the frame escape opens the box in still runs its passes, and a move read in
    // that frame ran ONMOVE after the let go: its SETPOSITION warped the pointer, now free, to 400,300 and the box's
    // hand went with it
    bool warpsHeld() const { return locked_ || kept_; }
    void sceneLeft() { kept_ = false; }
    // once a frame before the lock is asked for: the cursor hidden over a let go shown again, its warp has landed
    void frame() {
        if (!showNext_) return;
        showNext_ = false;
        if (ops_.show) ops_.show();
    }
    // the cursor is held hidden (a lock about to be taken, one just let go): the window's ::ShowCursor waits
    bool holdsHidden() const { return showNext_ || hiddenForTake_; }

    // the lock with the wand at x, y (window points). a shown cursor is hidden first and the lock taken the frame
    // after, so sdl's warp to the centre moves a hidden pointer. false: not yet (asked again the next frame)
    bool take(float x, float y) {
        if (locked_) return true;
        if (!hiddenForTake_ && ops_.visible && ops_.visible()) {
            if (ops_.hide) ops_.hide();
            hiddenForTake_ = true;
            return false;
        }
        if (!ops_.relative || !ops_.relative(true)) return false;
        locked_ = kept_ = true;
        have_ = false;
        follow(x, y);
        if (ops_.park) ops_.park(x, y);
        taken_ = ops_.now ? ops_.now() : 0;
        // the cursor sdl's own again: relative mode keeps it hidden (SDL_RedrawCursor)
        if (hiddenForTake_) {
            hiddenForTake_ = false;
            if (ops_.show) ops_.show();
        }
        return true;
    }
    // the lock no longer wanted before it was taken: a cursor hidden for it shown again
    void cancelTake() {
        if (!hiddenForTake_) return;
        hiddenForTake_ = false;
        if (ops_.show) ops_.show();
    }
    // sdl's point kept at the wand (x, y, window points) while locked: sdl's own let go warps there
    void follow(float x, float y) {
        if (!locked_ || (have_ && x == x_ && y == y_)) return;
        x_ = x, y_ = y, have_ = true;
        if (ops_.warp) ops_.warp(x, y);
    }
    // the wand's point last followed
    bool point(float& x, float& y) const {
        x = x_, y = y_;
        return have_;
    }
    // let go with the pointer at x, y (the wand, a state's point): sdl's point and the hidden pointer there while still
    // locked, then the lock let go, the cursor shown the frame after. also for a lock this one did not take (a run
    // before's, at a run's start). false: sdl kept it
    bool release(float x, float y) {
        const bool shown = ops_.visible && ops_.visible();
        if (shown && ops_.hide) ops_.hide();
        if (ops_.warp) ops_.warp(x, y);
        if (ops_.park) ops_.park(x, y);
        if (!ops_.relative || !ops_.relative(false)) {
            if (shown && ops_.show) ops_.show();
            return false;
        }
        locked_ = have_ = false;
        released_ = ops_.now ? ops_.now() : 0;
        showNext_ = showNext_ || shown;
        return true;
    }
    // a locked move (an event's timestamp and its xrel, yrel) for the game. one made before the lock was taken and read
    // after it (the mouse moving as the box closes) is held and told with the first one made after it; false: held.
    // sdl on macos takes what a warp of the pointer added to the next move's deltas out of the first relative move it
    // reads after the warp (SDL_cocoamouse.m Cocoa_HandleMouseEvent seenWarp :606, the place of the event before
    // less the warp's point). a move made before the warps (the lock's to the window's centre, the park at the wand)
    // has none of it in, so it came out as the way from the wand to where the pointer was over the box, and the next
    // one, with the warps in and nothing taken out, as the way back. told apart they were kept inside the picture
    // one at a time (MouseKeep::Relative, magic's CLAMP(0,800) / CLAMP(0,600)) and no longer summed to nothing: the
    // wand jumped, as far as off the picture's right or lower edge.
    // summed first, what the warps added is out. the hand may have stopped as the box
    // closed: the held move waits for the next one made with the lock on, however late; a move of the free pointer
    // read meanwhile (freeMove: the box's, the window's) has the warps in its own deltas, and nothing is held on
    bool lockedMove(uint64_t timestamp, float& dx, float& dy) {
        if (!locked_) {
            freeMove();
            return true;
        }
        if (timestamp < taken_) {
            heldX_ += dx, heldY_ += dy;
            return false;
        }
        dx += heldX_, dy += heldY_;
        heldX_ = heldY_ = 0;
        return true;
    }
    void freeMove() { heldX_ = heldY_ = 0; }
    // a move for the box over the game: none while the pointer is locked (sdl's point, not the pointer shown) or made
    // before the let go (macos's moves made while locked carry the parked point: SDL_cocoawindow.m mouseMoved :1889)
    bool boxTakes(uint64_t timestamp) const { return !locked_ && timestamp >= released_; }

private:
    Ops ops_;
    bool locked_ = false, kept_ = false, have_ = false, showNext_ = false, hiddenForTake_ = false;
    float x_ = 0, y_ = 0;
    uint64_t released_ = 0, taken_ = 0;
    float heldX_ = 0, heldY_ = 0;
};

}
