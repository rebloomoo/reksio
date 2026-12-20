#pragma once
// cmd with a left click is the middle button on macos:
// a trackpad has no middle button, and riu's workshop msgbox and the like want one. the mac app and
// the page in a mac's browser only; every other host keeps its buttons. only the game hears it: the launcher, the game
// box, the msgbox and the page's own boxes keep the left click they had.
//
// the button is decided at the press: cmd held at the down makes the down and its up middle, even if cmd is let go
// before the up; a down without cmd stays left, even if cmd is pressed before the up (no button left held). cmd
// itself reaches no game: it has no dinput code (keymap.cpp dikFromSdl gives 0, Input::key drops it)
#include <SDL3/SDL.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace bloomoo::platform {

class CmdClick {
public:
    explicit CmdClick(bool on) : on_(on) {}

    bool on() const { return on_; }

    // the sdl button (SDL_BUTTON_LEFT, ...) the game is told for a press (down) or release of sdlButton, cmd: the
    // command key held at it. every mouse button event goes through here, the ones the game does not get too, so a
    // down's choice is its own up's
    int button(int sdlButton, bool down, bool cmd) {
        if (!on_ || sdlButton != SDL_BUTTON_LEFT) return sdlButton;
        if (down) {
            middle_ = cmd;
            return middle_ ? SDL_BUTTON_MIDDLE : SDL_BUTTON_LEFT;
        }
        const bool m = middle_;
        middle_ = false;
        return m ? SDL_BUTTON_MIDDLE : SDL_BUTTON_LEFT;
    }

    // a left press made with cmd whose up has not come yet
    bool held() const { return middle_; }

    // the command key in sdl's modifiers
    static bool cmdIn(SDL_Keymod mod) { return (mod & SDL_KMOD_GUI) != 0; }

    // the host is a mac: the mac app, or the page in a mac's browser (an ipad's safari says MacIntel too, it has touch
    // points and stays as it is)
    static bool macHost() {
#if defined(__EMSCRIPTEN__)
        return EM_ASM_INT({
            if (typeof navigator === 'undefined') return 0;
            var d = navigator.userAgentData;
            if (d && d.platform) return d.platform === 'macOS' ? 1 : 0;
            var p = navigator.platform || '';
            return p.indexOf('Mac') === 0 && !(navigator.maxTouchPoints > 1) ? 1 : 0;
        }) != 0;
#elif defined(SDL_PLATFORM_MACOS)
        return true;
#else
        return false;
#endif
    }

private:
    bool on_;
    bool middle_ = false;
};

}
