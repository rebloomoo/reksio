// cmd with a left click is the middle button on a mac (platform/cmdclick.h): decided at the press,
// the up follows its down, other buttons and other hosts as they are
#include <doctest.h>

#include "platform/cmdclick.h"

using bloomoo::platform::CmdClick;

TEST_CASE("cmdclick: a left click with cmd is middle, down and up") {
    CmdClick c(true);
    CHECK(c.button(SDL_BUTTON_LEFT, true, true) == SDL_BUTTON_MIDDLE);
    CHECK(c.held());
    CHECK(c.button(SDL_BUTTON_LEFT, false, true) == SDL_BUTTON_MIDDLE);
    CHECK_FALSE(c.held());
}

TEST_CASE("cmdclick: a left click without cmd stays left") {
    CmdClick c(true);
    CHECK(c.button(SDL_BUTTON_LEFT, true, false) == SDL_BUTTON_LEFT);
    CHECK(c.button(SDL_BUTTON_LEFT, false, false) == SDL_BUTTON_LEFT);
}

TEST_CASE("cmdclick: cmd let go before the up, the up is still middle") {
    CmdClick c(true);
    CHECK(c.button(SDL_BUTTON_LEFT, true, true) == SDL_BUTTON_MIDDLE);
    CHECK(c.button(SDL_BUTTON_LEFT, false, false) == SDL_BUTTON_MIDDLE);
    // the next click without cmd is left again
    CHECK(c.button(SDL_BUTTON_LEFT, true, false) == SDL_BUTTON_LEFT);
    CHECK(c.button(SDL_BUTTON_LEFT, false, false) == SDL_BUTTON_LEFT);
}

TEST_CASE("cmdclick: cmd pressed after a plain down, the up stays left") {
    CmdClick c(true);
    CHECK(c.button(SDL_BUTTON_LEFT, true, false) == SDL_BUTTON_LEFT);
    CHECK(c.button(SDL_BUTTON_LEFT, false, true) == SDL_BUTTON_LEFT);
    CHECK_FALSE(c.held());
}

TEST_CASE("cmdclick: an up with no down seen is left") {
    CmdClick c(true);
    CHECK(c.button(SDL_BUTTON_LEFT, false, true) == SDL_BUTTON_LEFT);
    CHECK(c.button(SDL_BUTTON_LEFT, true, true) == SDL_BUTTON_MIDDLE);
    CHECK(c.button(SDL_BUTTON_LEFT, false, true) == SDL_BUTTON_MIDDLE);
    // its up taken, a second up is left
    CHECK(c.button(SDL_BUTTON_LEFT, false, true) == SDL_BUTTON_LEFT);
}

TEST_CASE("cmdclick: the other buttons are their own, cmd or not") {
    CmdClick c(true);
    for (int b : {SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE, SDL_BUTTON_X1, SDL_BUTTON_X2})
        for (bool cmd : {false, true}) {
            CHECK(c.button(b, true, cmd) == b);
            CHECK(c.button(b, false, cmd) == b);
        }
    // a right click in the middle of a cmd click leaves its up middle
    CHECK(c.button(SDL_BUTTON_LEFT, true, true) == SDL_BUTTON_MIDDLE);
    CHECK(c.button(SDL_BUTTON_RIGHT, true, false) == SDL_BUTTON_RIGHT);
    CHECK(c.button(SDL_BUTTON_RIGHT, false, false) == SDL_BUTTON_RIGHT);
    CHECK(c.button(SDL_BUTTON_LEFT, false, false) == SDL_BUTTON_MIDDLE);
}

TEST_CASE("cmdclick: off (not a mac) every button as it is") {
    CmdClick c(false);
    CHECK_FALSE(c.on());
    CHECK(c.button(SDL_BUTTON_LEFT, true, true) == SDL_BUTTON_LEFT);
    CHECK_FALSE(c.held());
    CHECK(c.button(SDL_BUTTON_LEFT, false, true) == SDL_BUTTON_LEFT);
}

TEST_CASE("cmdclick: cmd is either command key, nothing else") {
    CHECK(CmdClick::cmdIn(SDL_KMOD_LGUI));
    CHECK(CmdClick::cmdIn(SDL_KMOD_RGUI));
    CHECK(CmdClick::cmdIn(SDL_KMOD_LGUI | SDL_KMOD_SHIFT));
    CHECK_FALSE(CmdClick::cmdIn(SDL_KMOD_NONE));
    CHECK_FALSE(CmdClick::cmdIn(SDL_KMOD_CTRL));
    CHECK_FALSE(CmdClick::cmdIn(SDL_KMOD_ALT | SDL_KMOD_SHIFT | SDL_KMOD_CAPS));
}

TEST_CASE("cmdclick: the host") {
#if defined(SDL_PLATFORM_MACOS)
    CHECK(CmdClick::macHost());
#else
    CHECK_FALSE(CmdClick::macHost());
#endif
}
