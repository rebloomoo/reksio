#include "platform/pointerback.h"

#include <SDL3/SDL.h>

namespace bloomoo::platform {

static SDL_Window* pointerWindow = nullptr;
static std::function<bool(float&, float&)>& query() {
    static std::function<bool(float&, float&)> q;
    return q;
}
static PointerBackDone done;

void setPointerWindow(SDL_Window* w) { pointerWindow = w; }
void setPointerQuery(std::function<bool(float& x, float& y)> q) { query() = std::move(q); }
const PointerBackDone& lastPointerBack() { return done; }

// the pointer in the window, read from the system (the window heard none of its moves meanwhile)
static bool pointerNow(float& x, float& y) {
    if (query()) return query()(x, y);
    if (!pointerWindow) return false;
    // a driver with no system pointer (dummy, offscreen: the checks' windows) has none to read
    if (const char* d = SDL_GetCurrentVideoDriver(); d && (SDL_strcmp(d, "dummy") == 0 || SDL_strcmp(d, "offscreen") == 0)) return false;
    float gx = 0, gy = 0;
    int wx = 0, wy = 0;
    SDL_GetGlobalMouseState(&gx, &gy);
    if (!SDL_GetWindowPosition(pointerWindow, &wx, &wy)) return false;
    x = gx - (float)wx;
    y = gy - (float)wy;
    return true;
}

void pointerBack(const PointerBack& what) {
    PointerBackDone d;
    d.count = done.count + 1;
#ifndef __EMSCRIPTEN__
    // the window key again: macos's cursor rects (sdl's hidden cursor among them) only hold over the key window
    if (what.raise && pointerWindow) d.raised = SDL_RaiseWindow(pointerWindow);
    // sdl's cursor as sdl has it (shown or hidden) applied again: SDL_SetCursor(NULL) redraws it, the cocoa side
    // sets the window's cursor rects anew
    d.cursorApplied = SDL_SetCursor(nullptr);
    // a locked pointer locked again (sdl's relative mode as the window has it)
    if (pointerWindow && SDL_GetWindowRelativeMouseMode(pointerWindow)) d.relocked = SDL_SetWindowRelativeMouseMode(pointerWindow, true);
#endif
    float x = 0, y = 0;
    // only a pointer over the window: one elsewhere (the focus back by cmd-tab or the dock with the pointer outside)
    // is none of the window's, the game's mouse stays where the pointer left the window.
    // sdl's own move on the focus gained is the same
    // (SDL_cocoawindow.m windowDidBecomeKey: only a point inside the window)
    auto inside = [](float px, float py) {
        int ww = 0, wh = 0;
        if (!pointerWindow) return true;
        return SDL_GetWindowSize(pointerWindow, &ww, &wh) && px >= 0 && py >= 0 && px < (float)ww && py < (float)wh;
    };
    if (what.move && pointerNow(x, y) && inside(x, y)) {
        // one move where the pointer is, as sdl gives a mouse's: whatever has the input takes it as it takes any
        // move. no relative motion: a locked pointer stays put
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.common.timestamp = SDL_GetTicksNS();
        e.motion.windowID = pointerWindow ? SDL_GetWindowID(pointerWindow) : 0;
        e.motion.which = 0;
        e.motion.state = SDL_GetMouseState(nullptr, nullptr);
        e.motion.x = x;
        e.motion.y = y;
        d.moved = SDL_PushEvent(&e);
        d.x = x, d.y = y;
    }
    done = d;
}

}
