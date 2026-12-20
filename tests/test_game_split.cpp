// the per game rows of engine/game.cpp: each game gets its own dll's result
#include "doctest.h"

#include "engine/game.h"
#include "engine/timers.h"
#include "gfx/surface.h"

using namespace bloomoo;

namespace {
struct UseGame {
    explicit UseGame(const char* key) { REQUIRE(engine::setGame(key)); }
    ~UseGame() { engine::setGame("rikn"); }
};
}

TEST_CASE("game split: __copy_alpha16 of RiKWA, 0x100b5090") {
    UseGame g("rikwa");
    // below 8 nothing, from 0xf8 a copy
    CHECK(gfx::blendAlpha16(0x1234, 0xffff, 7) == 0x1234);
    CHECK(gfx::blendAlpha16(0x1234, 0xffff, 0xf8) == 0xffff);
    // (src - dst) * a >> 8 + dst per channel, the shift arithmetic: down rounds away from dst
    CHECK(gfx::blendAlpha16(0x0005, 0x0004, 100) == 0x0004);
    CHECK(gfx::blendAlpha16(0x0004, 0x0005, 100) == 0x0004);
    uint16_t d = (uint16_t)(10 << 11 | 20 << 5 | 30), s = (uint16_t)(20 << 11 | 40 << 5 | 2);
    int a = 128;
    int r = ((20 - 10) * a >> 8) + 10, gg = ((40 - 20) * a >> 8) + 20, b = ((2 - 30) * a >> 8) + 30;
    CHECK(gfx::blendAlpha16(d, s, (uint8_t)a) == (uint16_t)(r << 11 | gg << 5 | b));
}

TEST_CASE("game split: __copy_alpha16 of RiKN keeps its +1 and clamp") {
    CHECK(engine::game().key == std::string("rikn"));
    CHECK(gfx::blendAlpha16(0x0000, 0x0000, 100) == (uint16_t)(1 << 11 | 1 << 5 | 1));
    CHECK(gfx::blendAlpha16(0x1234, 0x4321, 0) == 0x1234);
    CHECK(gfx::blendAlpha16(0x1234, 0x4321, 255) == 0x4321);
}

TEST_CASE("game split: the frame's dx, dy once in RiKN, twice in RiKWA") {
    int px = 10, py = 20, bx = 0, by = 0;
    engine::gameRikn.frameOffset(px, py, bx, by, 3, -2);
    CHECK(px == 13);
    CHECK(py == 18);
    CHECK(bx == 0);
    px = 10, py = 20;
    engine::gameRikwa.frameOffset(px, py, bx, by, 3, -2);
    CHECK(px == 16);
    CHECK(py == 16);
    CHECK(bx == 13);
    CHECK(by == 18);
    CHECK(engine::gameRikn.animoRotateRZ == nullptr);
    engine::gameRikwa.animoRotateRZ(px, py, bx, by);
    CHECK(px == 13);
    CHECK(py == 18);
}

TEST_CASE("game split: timers pause and resume") {
    engine::TimerEntry e;
    e.elapse = 100;
    e.start = 1000;
    e.count = 2;
    // RiKN loses the remainder, RiKWA keeps it: at 1250 it is 50 into the third period
    engine::gameRikwa.timerPause(e, 1250);
    CHECK(e.paused == 50);
    engine::gameRikwa.timerResume(e, 2000);
    CHECK(e.start == 1950);
    CHECK(e.count == 0);
    e.start = 1000;
    e.count = 2;
    engine::gameRikn.timerPause(e, 1250);
    CHECK(e.paused == 950);
    engine::gameRikn.timerResume(e, 2000);
    CHECK(e.start == 2000 + (100u - 950u));
}

TEST_CASE("game split: CGraphicsObject::Scale of RiKWA halves by nearest neighbour, for good") {
    formats::Bitmap b;
    b.w = 4;
    b.h = 2;
    b.px = {1, 2, 3, 4, 5, 6, 7, 8};
    float x = 1, y = 1;
    engine::gameRikwa.canvasSaveScale(b, 0.5f, 0.5f, false, x, y);
    CHECK(b.w == 2);
    CHECK(b.h == 1);
    CHECK(b.px == std::vector<uint16_t>{1, 3});
    engine::gameRikn.canvasSaveScale(b, 0.5f, 0.25f, false, x, y);
    CHECK(b.w == 2);
    CHECK(x == 0.5f);
    CHECK(y == 0.25f);
}

TEST_CASE("game split: the language tables") {
    CHECK(engine::gameRikn.languageFolderCount == 9);
    CHECK(engine::gameRikwa.languageFolders[9] == std::string("NIEM"));
}

TEST_CASE("game split: RiKN's Rotozoomer 0x100b9bf0 keeps the size plus its margin at 0 and turns by 90") {
    formats::Bitmap b;
    b.w = 4;
    b.h = 2;
    b.px = {1, 2, 3, 4, 5, 6, 7, 8};
    b.alpha = {255, 255, 255, 255, 255, 255, 255, 255};
    auto same = engine::gameRikn.rotozoom(b, 0.0f);
    // the extent one more on each side
    CHECK(same.w == 6);
    CHECK(same.h == 4);
    CHECK(same.px[(size_t)1 * same.w + 1] == 1);
    CHECK(same.px[(size_t)2 * same.w + 4] == 8);
    CHECK(same.alpha[0] == 0);
    auto turned = engine::gameRikn.rotozoom(b, 90.0f);
    CHECK(turned.h > turned.w);
    CHECK(engine::gameRikwa.rotozoom == nullptr);
}

TEST_CASE("game split: Rotozoomer 0x100b9bf0 at x == w reads the next row's first pixel") {
    formats::Bitmap b;
    b.w = 4;
    b.h = 2;
    b.px = {1, 2, 3, 4, 5, 6, 7, 8};
    auto same = engine::gameRikn.rotozoom(b, 0.0f);
    // the source position runs from -1 to w and h: row 0's last column is x == w, so px[4]
    CHECK(same.px[(size_t)1 * same.w + 5] == 5);
}

TEST_CASE("game split: redraw 0x100be600's scale branches") {
    formats::Bitmap b, out;
    b.w = 4;
    b.h = 2;
    b.px = {1, 2, 3, 4, 5, 6, 7, 8};
    b.alpha = {255, 255, 255, 255, 255, 255, 255, 255};
    int mx = 9, my = 9;
    CHECK_FALSE(engine::gameRikn.turnFrame(b, 0.0f, 1.0f, 1.0f, out, mx, my));
    // angle 0: the 6 by 4 copy of Rotozoomer(0) read with the rows of w * sx, h * sy
    REQUIRE(engine::gameRikn.turnFrame(b, 0.0f, 0.5f, 1.0f, out, mx, my));
    CHECK(out.w == 2);
    CHECK(out.h == 2);
    CHECK(mx == 1);
    CHECK(my == 0);
    CHECK(out.px[(size_t)1 * 6 + 1] == 1);
    // angle and scale: the size is Rotozoomer's, the scale only moves it, by half of the growth
    auto turned = engine::gameRikn.rotozoom(b, 90.0f);
    REQUIRE(engine::gameRikn.turnFrame(b, 90.0f, 2.0f, 2.0f, out, mx, my));
    CHECK(out.w == turned.w);
    CHECK(out.h == turned.h);
    CHECK(mx == -((turned.w - 4) / 2));
    CHECK(my == -((turned.h - 2) / 2));
    // angle, both scales 1: no move
    REQUIRE(engine::gameRikn.turnFrame(b, 90.0f, 1.0f, 1.0f, out, mx, my));
    CHECK(mx == 0);
    CHECK(my == 0);
    CHECK(engine::gameRikwa.turnFrame == nullptr);
}
