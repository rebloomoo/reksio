// CSecondaryDisplay N 0x100268d0.. 0x10026e20 (W 0x10026c20.. 0x10027170) and the tokens that make it
#include <doctest.h>

#include "engine/secondary.h"
#include "platform/launcher.h"

using namespace bloomoo;

namespace {
gfx::Surface filled(int w, int h, uint16_t base) {
    gfx::Surface s;
    s.resize(w, h);
    for (int i = 0; i < w * h; i++) s.px[(size_t)i] = (uint16_t)(base + i);
    return s;
}
}

TEST_CASE("CSecondaryDisplay: only with window and delay n > 0 (CCommandLine6 +0x13, +0x38)") {
    auto o = platform::launchOptions({"-window", "-delay", "250"});
    CHECK(o.window);
    CHECK(o.delay == 250);
    // parse N 0x10018ad2 reads it only after findToken("delay"), which takes "-delay" or
    // "/delay": a bare "delay" leaves +0x38 0
    CHECK(platform::launchOptions({"-window", "delay", "250"}).delay == 0);
    // getNextToken takes "-delay", "/delay" or "delay"; toNumber is atoi
    CHECK(platform::launchOptions({"-delay", "7x"}).delay == 7);
    CHECK(platform::launchOptions({"/delay"}).delay == 0);
    CHECK(platform::launchOptions({"-window"}).delay == 0);
}

TEST_CASE("CSecondaryDisplay::update / redraw(info): the rect's pixels, shown at the rect's place") {
    engine::SecondaryDisplay d(8, 6, 100);
    CHECK(d.pending());  // +0x14 1 from the ctor
    gfx::Surface src = filled(8, 6, 1000);
    d.update(src, {2, 1, 5, 3}, 10);
    REQUIRE(d.list().size() == 1);
    auto* i = d.list()[0].get();
    CHECK(i->time == 10);
    CHECK(i->surface.w == 3);
    CHECK(i->surface.h == 2);
    CHECK(i->surface.px[0] == 1000 + 1 * 8 + 2);
    d.redraw(i);
    CHECK(!d.pending());
    CHECK(d.shown.px[1 * 8 + 2] == 1000 + 1 * 8 + 2);
    CHECK(d.shown.px[2 * 8 + 4] == 1000 + 2 * 8 + 4);
    CHECK(d.shown.px[0] == 0);
}

TEST_CASE("CSecondaryDisplay::getSurfaceToRedraw: +0x14 shows the first once, then the late ones go") {
    engine::SecondaryDisplay d(4, 4, 100);
    // an empty list: slot 0 of the zeroed CXArray buffer, null
    CHECK(d.surfaceToRedraw(0) == nullptr);
    gfx::Surface a = filled(4, 4, 1), b = filled(4, 4, 100), c = filled(4, 4, 200), e = filled(4, 4, 300);
    d.update(a, {0, 0, 4, 4}, 0);
    // one or two infos: the loop stops at once (c 1), +0x14 set: info 0
    CHECK(d.surfaceToRedraw(1000) == d.list()[0].get());
    d.redraw(1000);
    CHECK(!d.pending());
    CHECK(d.shown.px[0] == 1);
    d.update(b, {0, 0, 4, 4}, 50);
    CHECK(d.surfaceToRedraw(1000) == nullptr);
    d.update(c, {0, 0, 4, 4}, 60);
    d.update(e, {0, 0, 4, 4}, 70);
    // four infos at 0, 50, 60, 70, delay 100: at 155 info 0 (0 + 100 < 155) and 1 (150 < 155) are
    // late, i stops at 2 (c 3 >= count - 1): info 1 kept, info 0 flushed with its redraw
    auto* keep = d.list()[1].get();
    CHECK(d.surfaceToRedraw(155) == keep);
    CHECK(d.list().size() == 3);
    CHECK(d.list()[0].get() == keep);
    CHECK(d.shown.px[0] == 1);
    // nothing late (time + delay not below now): c 1, +0x14 clear: null
    CHECK(d.surfaceToRedraw(150) == nullptr);
}

TEST_CASE("CSecondaryDisplay::flush: 0 nothing, n the first n with or without the redraw, -1 all") {
    engine::SecondaryDisplay d(4, 4, 0);
    gfx::Surface a = filled(4, 4, 1), b = filled(4, 4, 100), c = filled(4, 4, 200);
    d.update(a, {0, 0, 4, 4}, 0);
    d.update(b, {0, 0, 4, 4}, 0);
    d.update(c, {0, 0, 4, 4}, 0);
    d.flush(0, true);
    CHECK(d.list().size() == 3);
    d.flush(2, true);
    CHECK(d.list().size() == 1);
    CHECK(d.shown.px[0] == 100);  // the second one was redrawn last
    d.flush(-1, false);
    CHECK(d.list().empty());
    CHECK(d.shown.px[0] == 100);
}
