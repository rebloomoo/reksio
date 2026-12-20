#pragma once
// fingers and the pen of a window, for whatever runs in it: the launcher and the game take them
// through this same code. fingers go through the gesture classifier, a pen comes as sdl's mouse
// events (SDL_PEN_MOUSEID) and never counts as a finger; MouseOwner keeps the two apart
#include "platform/gestures.h"

#include <SDL3/SDL_events.h>
#include <cmath>
#include <vector>

namespace bloomoo::platform {

class DebugOverlay;
class Video;

class Pointers {
public:
    GestureClassifier gestures;
    Pointers() { gestures.moveOnLand = true; }
    // the hints that make it so, before the window opens
    static void setHints();
    // a finger event goes to the classifier, in game pixels (a finger outside the picture stays at
    // lastX, lastY). false: not a finger event
    bool finger(const SDL_Event& ev, Video& video, int lastX, int lastY);
    // a finger event's point in a ww x wh window's coordinates
    static void fingerAt(const SDL_Event& ev, int ww, int wh, float& wx, float& wy);
    // false: a mouse event of the pen that a finger's press has to go without
    bool mouseAllowed(const SDL_Event& ev);
    // advances the timers: what the fingers did since the last call, mouse events the pen is
    // holding left out
    std::vector<GestureEvent> take(uint32_t nowMs);
    // what is the same wherever the fingers are (the overlay, fullscreen, the page's panels); false
    // when the event is for the caller
    bool common(const GestureEvent& g, Video& video, DebugOverlay& overlay);
    // the desktop: the five finger tap asked for the game options box, as the page's opens its save box with the
    // states alone (the loop opens it and clears this)
    bool saveBoxAsked = false;
    // the page's joystick overlay (web/joystick.js), told only of changes
    void showJoystick(int pictureW, int pictureH);
    // what is under way ends here: a pick was made, what is on its way is not for the game
    void drop(uint32_t nowMs);
    // the fingers the page hands over (web/joystick.js, app_main.cpp) have ids from here on
    static constexpr int64_t pageFingerBase = 0x40000000;
    // a finger at x, y in a scene that draws its own cursor at cursorX, cursorY from how far each move takes the
    // mouse from the point it warps it to (GameProfile::recentredCursor): the mouse goes that far from the warp's
    // point, so the script's cursor lands under the finger
    // divisor: what the scene divides a move by first (GameProfile::recentredDivisor), the way told that much longer
    static void underDrawnCursor(int warpX, int warpY, int cursorX, int cursorY, int& x, int& y, double divisor = 1) {
        x = warpX + (int)std::lround((x - cursorX) * divisor);
        y = warpY + (int)std::lround((y - cursorY) * divisor);
    }
    // the page saw a finger begin a touch with no other one down anywhere: the canvas's fingers the classifier
    // still has are of a touch whose lift never came. they go as a cancel would take them, with their keys. the
    // page's own handed over ones it lifts itself (their lift may still be on its way here)
    void freshTouch(uint32_t nowMs);
    // the page's word that a touch began (web/joystick.js, its pointerdown ahead of sdl's), not yet taken by a canvas
    // finger's down; and forgetting it (a game started again from a state: what began before it is the old game's)
    static bool touchFreshPending();
    static void forgetTouchFresh();

private:
    MouseOwner owner_;
    JoystickState shown_;
};

}
