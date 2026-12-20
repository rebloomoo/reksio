#include "platform/esckey.h"

namespace bloomoo::platform {

static constexpr int kEscDik = 0x01;

bool escAlias(SDL_Scancode sc, SDL_Keycode key) {
    return sc == SDL_SCANCODE_GRAVE || sc == SDL_SCANCODE_NONUSBACKSLASH || key == SDLK_GRAVE || key == 0xa7;  // §
}

void webEscAlias(SDL_Event& ev) {
    if (ev.type != SDL_EVENT_KEY_DOWN && ev.type != SDL_EVENT_KEY_UP) return;
    if (!escAlias(ev.key.scancode, ev.key.key)) return;
    ev.key.scancode = SDL_SCANCODE_ESCAPE;
    ev.key.key = SDLK_ESCAPE;
}

bool EscKey::down(SDL_Scancode sc, bool repeat, uint64_t nowMs) {
    if (mode_ == EscMode::Key) {
        if (sc != kBoxKey) return false;
        if (!repeat && !boxKeyDown_) out_.push_back({Event::OpenBox});
        boxKeyDown_ = true;
        return true;
    }
    if (sc != SDL_SCANCODE_ESCAPE) return false;
    // the system's repeats are the hold's, none reaches the game
    if (repeat) return true;
    if (mode_ == EscMode::Always) {
        out_.push_back({Event::OpenBox});
        return true;
    }
    // a tap's release still due: it goes first, the new press starts over
    if (state_ == Tapped) out_.push_back({Event::KeyUp, kEscDik});
    state_ = Pending;
    at_ = nowMs;
    return true;
}

bool EscKey::up(SDL_Scancode sc, uint64_t nowMs) {
    if (mode_ == EscMode::Key) {
        if (sc != kBoxKey) return false;
        boxKeyDown_ = false;
        return true;
    }
    if (sc != SDL_SCANCODE_ESCAPE) return false;
    // a release whose press this never saw (the box took it, it closed on it): the game never had the press either
    if (mode_ == EscMode::Hold && state_ == Pending) {
        // let go before the hold: the tap is the game's
        out_.push_back({Event::KeyDown, kEscDik});
        state_ = Tapped;
        at_ = nowMs + kTapMs;
        return true;
    }
    if (state_ == Opened) state_ = Idle;
    return true;
}

void EscKey::update(uint64_t nowMs) {
    if (state_ == Pending && nowMs - at_ >= kHoldMs) {
        out_.push_back({Event::OpenBox});
        state_ = Opened;
    } else if (state_ == Tapped && nowMs >= at_) {
        out_.push_back({Event::KeyUp, kEscDik});
        state_ = Idle;
    }
}

std::vector<EscKey::Event> EscKey::take() {
    std::vector<Event> r;
    r.swap(out_);
    return r;
}

}
