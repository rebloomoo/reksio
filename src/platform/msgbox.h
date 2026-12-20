#pragma once
// the dlls' MessageBoxA (engine/msgbox.h) drawn as the launcher's panes (Modal, gamepicker.h): in
// the game's picture (800 x 600, scaled with it), the picture under it darkened, the pane in the middle with the
// box's caption as its title, the text in rows of the launcher font (cp1250, the dll's bytes) broken to the pane's
// width and at the text's own line breaks, and an "OK" button (MB_OK's one button). a click anywhere (a press and its
// lift while it is up: the press of a click that made the box closes nothing), a tap, or a key's press closes it.
// the launcher's hand where the pointer is, as over the game options box (gamebox.h).
// MsgBoxLoop is the box's own message loop, as MessageBoxA's: sdl's events in, the picture out, a short sleep
// (emscripten_sleep on the page: asyncify keeps the engine's call where it is, the page's events come meanwhile),
// until the box is closed. nothing of the game steps meanwhile: the loop never calls the runtime. what the game is
// to hear after it (a key or a button let go during the box, a quit) is put back in sdl's queue for the app's loop
#include "gfx/surface.h"
#include "platform/gamepicker.h"

#include <SDL3/SDL_events.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::platform {

class Video;

class MsgBoxPane {
public:
    // the rows the text takes at most (the pane stays inside the picture); more lines end in "..."
    static constexpr size_t kMaxLines = 14;
    // buttons: none, the one "OK" that any press or key closes; else these, one a row under the text (the first the
    // default: enter with none lit), escape and the x cancel (choice -1), up and down go over them
    MsgBoxPane(const LauncherLook& look, const std::string& caption, const std::string& text, int pictureW, int pictureH,
               std::vector<std::string> buttons = {});
    // the text broken into lines no wider than w px in the font: at '\n' (a "\r\n" is one), between words, a word
    // longer than the line cut where it no longer fits
    static std::vector<std::string> lines(const formats::FntFile& f, const std::string& text, int w);
    // the pointer in picture pixels: 0 a move, 1 a press, 2 a lift
    void pointer(int kind, int x, int y);
    // a key's press (not a repeat): closes it (with buttons: escape cancels, enter takes the lit one, the arrows move)
    void key(SDL_Keycode k = SDLK_RETURN);
    // the button taken (its place in buttons), -1 cancelled; 0 for a box with no buttons
    int choice() const { return choice_; }
    bool closed() const { return closed_; }
    const Modal& modal() const { return *modal_; }
    // the picture under it with the pane and the hand
    const gfx::Surface& compose(const gfx::Surface& under);

private:
    const LauncherLook& look_;
    std::unique_ptr<Modal> modal_;
    bool closed_ = false, pressed_ = false;
    bool choosing_ = false;
    int choice_ = 0;
    size_t firstButton_ = 0;
    int mx_ = -1000, my_ = -1000;
    gfx::Surface out_;
};

class MsgBoxLoop {
public:
    // the window's ways, replaceable for the checks (no window there)
    std::function<bool(SDL_Event&)> poll = [](SDL_Event& e) { return SDL_PollEvent(&e); };
    std::function<void(const gfx::Surface&)> present;
    // window coordinates to picture pixels (Video::toGame)
    std::function<void(float, float, int&, int&)> toPicture;
    // the size of the window (a finger's place is a fraction of it)
    std::function<void(int&, int&)> windowSize;
    std::function<void(uint32_t)> sleep;
    // whether a touch device's fingers are a pointer (GameBox::takesFinger: a screen's, never a trackpad's); the
    // fingers sdl makes of the mouse and a pen never (their mouse events are)
    std::function<bool(SDL_TouchID)> takesFinger;
    // the fullscreen key while it is up (video.h isFullscreenKey): the window's, closes nothing
    std::function<void()> toggleFullscreen;
    // put back for the app's loop after the box
    std::function<void(const SDL_Event&)> pushBack = [](const SDL_Event& e) {
        SDL_Event c = e;
        SDL_PushEvent(&c);
    };
    // the box up over under until closed; IDOK. x, y: the pointer as it opens, picture pixels
    int run(MsgBoxPane& pane, const gfx::Surface& under, int x, int y);
    int frames = 0;  // pictures presented, for the checks
    // the loop of the app's window (video's present and mapping, sdl's events, a 16 ms sleep)
    static MsgBoxLoop forVideo(Video& video);
};

}
