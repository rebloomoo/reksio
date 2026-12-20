#include "platform/pointers.h"

#include "platform/overlay.h"
#include "platform/video.h"

#include <SDL3/SDL.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace bloomoo::platform {

#ifdef __EMSCRIPTEN__
// what the page's own count of fingers found, for touches the picture only partly saw (web/joystick.js)
static int gPageGesture = 0;
extern "C" EMSCRIPTEN_KEEPALIVE float bloomoo_diagonal_tan() { return GestureClassifier::diagonalTan; }
extern "C" EMSCRIPTEN_KEEPALIVE void bloomoo_page_gesture(int kind) { gPageGesture |= kind; }
// the page's touch with no other finger down began (web/joystick.js), ahead of sdl's down for it
static bool gTouchFresh = false;
extern "C" EMSCRIPTEN_KEEPALIVE void bloomoo_touch_fresh() { gTouchFresh = true; }
#endif

void Pointers::setHints() {
    // touches go through the gesture classifier, never as fake mouse events; a pen is the mouse
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint(SDL_HINT_PEN_MOUSE_EVENTS, "1");
    SDL_SetHint(SDL_HINT_PEN_TOUCH_EVENTS, "0");
}

bool Pointers::finger(const SDL_Event& ev, Video& video, int lastX, int lastY) {
    if (ev.type != SDL_EVENT_FINGER_DOWN && ev.type != SDL_EVENT_FINGER_MOTION && ev.type != SDL_EVENT_FINGER_UP &&
        ev.type != SDL_EVENT_FINGER_CANCELED)
        return false;
    if (ev.tfinger.touchID == SDL_PEN_TOUCHID || ev.tfinger.touchID == SDL_MOUSE_TOUCHID) return true;
    int ww = 0, wh = 0;
    SDL_GetWindowSize(video.window(), &ww, &wh);
    int gx = lastX, gy = lastY;
    // on the black around the picture too: where it is, off the picture (the original's mouse outside its
    // window, CDXMouse::tick 0x10001b59)
    float wx = 0, wy = 0;
    fingerAt(ev, ww, wh, wx, wy);
    video.toGame(wx, wy, gx, gy);
    // when the finger did it, not when this frame got to it: a long frame would otherwise stretch
    // a quick tap past tapMs
    uint32_t t = (uint32_t)SDL_NS_TO_MS(ev.tfinger.timestamp);
#ifdef __EMSCRIPTEN__
    // a canvas finger beginning the page's fresh touch: what the classifier still has is stale (freshTouch)
    if (ev.type == SDL_EVENT_FINGER_DOWN && gTouchFresh && (int64_t)ev.tfinger.fingerID < pageFingerBase) {
        gTouchFresh = false;
        freshTouch(t);
    }
#endif
    // ios cancels the touches of its own multi finger gestures: a lift where it stood
    if (ev.type == SDL_EVENT_FINGER_DOWN) gestures.mouseBefore(lastX, lastY);
    if (ev.type == SDL_EVENT_FINGER_DOWN) gestures.down((int64_t)ev.tfinger.fingerID, gx, gy, t);
    else if (ev.type == SDL_EVENT_FINGER_MOTION) gestures.move((int64_t)ev.tfinger.fingerID, gx, gy, t);
    else gestures.up((int64_t)ev.tfinger.fingerID, gx, gy, t);
    return true;
}

void Pointers::fingerAt(const SDL_Event& ev, int ww, int wh, float& wx, float& wy) {
#ifdef __EMSCRIPTEN__
    // sdl's touch is the css point over the canvas's css size less one (SDL_emscriptenevents.c
    // Emscripten_UpdateTouchFromEvent: targetX / (client_w - 1)); the page's own fingers the same (web/joystick.js
    // toEngine). times the full size it came up to a css pixel too far right and down (not 1:1)
    const float sx = ww > 1 ? (float)(ww - 1) : (float)ww, sy = wh > 1 ? (float)(wh - 1) : (float)wh;
#else
    const float sx = (float)ww, sy = (float)wh;
#endif
    wx = ev.tfinger.x * sx;
    wy = ev.tfinger.y * sy;
}

bool Pointers::mouseAllowed(const SDL_Event& ev) {
    if (ev.type == SDL_EVENT_MOUSE_MOTION) return ev.motion.which != SDL_PEN_MOUSEID || owner_.penMove();
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) return ev.button.which != SDL_PEN_MOUSEID || owner_.penDown();
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) return ev.button.which != SDL_PEN_MOUSEID || owner_.penUp();
    return true;
}

std::vector<GestureEvent> Pointers::take(uint32_t nowMs) {
#ifdef __EMSCRIPTEN__
    if (gPageGesture & 1) gestures.drown();
#endif
    gestures.update(nowMs);
    std::vector<GestureEvent> all = gestures.take(), out;
    // fingers landing in one frame: the first never was a lone one, no press to undo
    for (size_t i = 0; i < all.size(); i++)
        if (all[i].type == GestureEvent::Land)
            for (size_t j = i + 1; j < all.size(); j++)
                if (all[j].type == GestureEvent::LandOver) {
                    all.erase(all.begin() + j);
                    all.erase(all.begin() + i);
                    i--;
                    break;
                }
    for (auto& g : all)
        if (owner_.finger(g.type)) out.push_back(g);
#ifdef __EMSCRIPTEN__
    if (gPageGesture & 2) out.push_back({GestureEvent::ToggleOverlay});
    if (gPageGesture & 4) out.push_back({GestureEvent::SaveBox});
    gPageGesture = 0;
#endif
    return out;
}

bool Pointers::common(const GestureEvent& g, Video& video, DebugOverlay& overlay) {
    switch (g.type) {
    case GestureEvent::ToggleOverlay: overlay.toggle(); return true;
    case GestureEvent::EnterFullscreen: video.setFullscreen(true); return true;
    case GestureEvent::ToggleDiag:
#ifdef __EMSCRIPTEN__
        EM_ASM({ if (Module.toggleDiag) Module.toggleDiag(); });
#endif
        return true;
    case GestureEvent::SaveBox:
#ifdef __EMSCRIPTEN__
        // none before a game runs: saves.js comes with the choice. 'touch': the box has the states alone
        EM_ASM({ if (Module.showSaveBox) Module.showSaveBox('touch'); });
#else
        // the desktop's box (gamebox.h), the loop opens it
        saveBoxAsked = true;
#endif
        return true;
    default: return false;
    }
}

void Pointers::showJoystick(int pictureW, int pictureH) {
#ifdef __EMSCRIPTEN__
    if (JoystickState js = gestures.joystick(); js != shown_) {
        shown_ = js;
        EM_ASM({ if (Module.joystick) Module.joystick($0, $1, $2, $3, $4, $5, $6, $7, $8); }, js.engaged, js.ox, js.oy,
               js.x, js.y, js.keys, gestures.deadZone, pictureW, pictureH);
    }
#else
    (void)pictureW;
    (void)pictureH;
#endif
}

bool Pointers::touchFreshPending() {
#ifdef __EMSCRIPTEN__
    return gTouchFresh;
#else
    return false;
#endif
}

void Pointers::forgetTouchFresh() {
#ifdef __EMSCRIPTEN__
    gTouchFresh = false;
#endif
}

void Pointers::freshTouch(uint32_t nowMs) {
    auto ids = gestures.fingerIds();
    if (ids.empty()) return;
    for (int64_t id : ids)
        if (id >= pageFingerBase) return;
    gestures.cancel(nowMs);
}

void Pointers::drop(uint32_t nowMs) {
    gestures.cancel(nowMs);
    gestures.take();
    owner_ = {};
}

}
