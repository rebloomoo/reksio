// rispspeed-60hz: GameProfile::logicHz. every dll's fullscreen CWindow::Redraw flips once something changed, and
// CSurface::Flip waits in GetFlipStatus for the flip before it (engine::VblankPacer, app_main.cpp's shown passes)
#include <doctest.h>

#include "engine/game.h"
#include "engine/game_core_risp.h"
#include "engine/runtime.h"

using namespace bloomoo;

TEST_CASE("rispspeed-60hz: every game's dll waits on the flip, logicHz 60") {
    CHECK(engine::gameRikn.logicHz == 60);
    CHECK(engine::gameRikwa.logicHz == 60);
    CHECK(engine::gameRiwc.logicHz == 60);
    CHECK(engine::ricRow().logicHz == 60);
    CHECK(engine::riuRow().logicHz == 60);
    CHECK(engine::rispRow().logicHz == 60);
}

TEST_CASE("rispspeed-60hz: a pass that flips while a flip is pending ends at the vblank") {
    engine::VblankPacer v(4);
    // vblanks of a 60 hz screen: 16, 33, 50, 66, ...
    CHECK(engine::VblankPacer::vblankAfter(0, 60) == 16);
    CHECK(engine::VblankPacer::vblankAfter(16, 60) == 33);
    CHECK(engine::VblankPacer::vblankAfter(49, 60) == 50);
    // nothing changed: the next pass 4 ms on
    v.passed(100, false, 60);
    CHECK(v.gap == 4);
    // a flip with none pending goes at once (shown at 116), the next pass 4 ms on
    v.passed(104, true, 60);
    CHECK(v.gap == 4);
    CHECK(v.flipDone == 116);
    // passes without a change run on
    v.passed(108, false, 60);
    CHECK(v.gap == 4);
    // a second flip before 116: it waits for 116, shows at 133, the next pass starts at 116
    v.passed(112, true, 60);
    CHECK(v.gap == 4);
    v = engine::VblankPacer(4);
    v.passed(104, true, 60);
    v.passed(110, true, 60);
    CHECK(v.gap == 6);
    CHECK(v.flipDone == 133);
    // a change every pass: a pass per vblank
    v = engine::VblankPacer(4);
    uint32_t t = 0;
    int passes = 0;
    while (t < 1000) {
        v.passed(t, true, 60);
        t += v.gap;
        passes++;
    }
    CHECK(passes >= 60);
    CHECK(passes <= 62);
}
