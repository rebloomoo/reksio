// riwcw p1: the functions where RiKN's and RiKwA's dlls branch differently, against RiWC-Patched/BlooMooDLL.dll.
// the riwc row is not a game that runs yet, so its hooks are driven directly; the shared rows keep their
// own behaviour
#include <doctest.h>

#include "engine/collision.h"
#include "engine/runtime.h"
#include "engine/game.h"
#include "engine/timers.h"
#include "formats/image.h"
#include "objects/behaviour.h"

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <functional>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif
#include <string>
#include <tuple>
#include <vector>

using namespace bloomoo;

namespace bloomoo::gfx {
uint16_t blendAlpha16Riwc(uint16_t d, uint16_t s, uint8_t a);
void scaleRiwc(formats::Bitmap& b, double sx, double sy);
}
namespace bloomoo::engine {
void collisionTickRiwc(CollisionInspector& ci);
}

namespace {
struct Box : gfx::Drawable {
    gfx::Rect r;
    explicit Box(int x0, int y0, int x1, int y1) : r{x0, y0, x1, y1} {}
    bool isVisible() const override { return true; }
    void setVisible(bool) override {}
    gfx::Rect boundingBox() const override { return r; }
    void draw(gfx::Surface&) override {}
    void drawAt(gfx::Surface&, int, int) override {}
    int gfxWidth() const override { return r.x1 - r.x0; }
    int gfxHeight() const override { return r.y1 - r.y0; }
    const uint8_t* gfxAlpha() const override { return nullptr; }
};
using Call = std::tuple<int, gfx::Drawable*, gfx::Drawable*>;
struct Recorder : engine::CollisionObserver {
    std::vector<Call> calls;
    void onCollision(gfx::Drawable* a, gfx::Drawable* b) override { calls.push_back({1, a, b}); }
    void onCollisionFinished(gfx::Drawable* a, gfx::Drawable* b) override { calls.push_back({2, a, b}); }
};
formats::Bitmap ramp(int w, int h, bool alpha) {
    formats::Bitmap b;
    b.w = w;
    b.h = h;
    for (int i = 0; i < w * h; i++) b.px.push_back((uint16_t)i);
    if (alpha)
        for (int i = 0; i < w * h; i++) b.alpha.push_back((uint8_t)(i + 1));
    return b;
}
}

TEST_CASE("riwcw p1: the riwc row's hooks are filled") {
    const engine::GameProfile& c = engine::gameRiwc;
    CHECK(c.blendAlpha16 != nullptr);
    CHECK(c.imageNameIsImg != nullptr);
    // dx, dy added once, as RiKN's
    int px = 1, py = 2, bx = 0, by = 0;
    c.frameOffset(px, py, bx, by, 10, 20);
    CHECK(px == 11);
    CHECK(py == 22);
    CHECK(c.frameOpacityOnlyWhenUnset);
    CHECK_FALSE(engine::gameRikn.frameOpacityOnlyWhenUnset);
    CHECK_FALSE(engine::gameRikwa.frameOpacityOnlyWhenUnset);
    CHECK(c.animoRotateRZ == nullptr);
    CHECK(c.frameExtra == nullptr);
    CHECK(c.turnFrame == nullptr);
    CHECK(c.rotozoom == nullptr);
    CHECK(c.soundPause == engine::gameRikn.soundPause);
    CHECK(c.cxAppendAt == engine::gameRikn.cxAppendAt);
    CHECK(c.collisionTick != nullptr);
    CHECK(c.timerPause != nullptr);
    CHECK(c.timerResume != nullptr);
    // the RiKN branches that RiWC takes too
    CHECK_FALSE(c.fileTilde);
    CHECK_FALSE(c.copyFileMakesDirs);
    CHECK_FALSE(c.exeProduct);
    CHECK_FALSE(c.getPathColonAnywhere);
    CHECK(c.productPath == nullptr);
    CHECK(c.rootPath == nullptr);
}

TEST_CASE("riwcw p1: CImage::Load 0x10034830 takes a name ending in .IMG, the case counting (as RiKN)") {
    auto img = engine::gameRiwc.imageNameIsImg;
    CHECK(img("A.IMG"));
    CHECK_FALSE(img("a.img"));
    CHECK_FALSE(img("A.IMG.JPG"));
    CHECK(engine::gameRikwa.imageNameIsImg("A.IMG.JPG"));
    CHECK_FALSE(img("IMG"));
}

TEST_CASE("riwcw p1: CLanguageOSVer 0x10037570 / 0x100377f0: RiKN's codes without 0422 and UKR") {
    const engine::GameProfile& c = engine::gameRiwc;
    REQUIRE(c.languageCount == 7);
    REQUIRE(c.languageFolderCount == 8);
    const char* codes[] = {"0405", "0402", "0418", "0419", "040E", "041B", "0415"};
    int ids[] = {2, 3, 4, 5, 6, 7, 1};
    for (int i = 0; i < 7; i++) {
        CHECK(std::string(c.languages[i].code) == codes[i]);
        CHECK(c.languages[i].id == ids[i]);
    }
    const char* folders[] = {"", "POL", "CZE", "BUL", "ROM", "RUS", "HUN", "SLO"};
    for (int i = 0; i < 8; i++) CHECK(std::string(c.languageFolders[i]) == folders[i]);
    // RiKN keeps its Ukrainian
    CHECK(engine::gameRikn.languageCount == 8);
    CHECK(std::string(engine::gameRikn.languageFolders[8]) == "UKR");
}

TEST_CASE("riwcw p1: __copy_alpha16 0x1002ab60, no +1 and no clamp, green and red losing their low bits") {
    auto bl = gfx::blendAlpha16Riwc;
    CHECK(bl(0x1234, 0xabcd, 0) == 0x1234);
    CHECK(bl(0x1234, 0xabcd, 0xff) == 0xabcd);
    // white over black at half: each channel ((src - dst) * a + dst * 256) >> 8 on 16 bits
    // blue 31 * 128 >> 8 = 15; green (0x7e0 >> 6 = 31) -> 15 << 6; red (0xf700 >> 11 = 30) -> 15 << 11 & 0xf700
    CHECK(bl(0x0000, 0xffff, 0x80) == (uint16_t)(15 | (15 << 6) | ((15 << 11) & 0xf700)));
    // black over white at half: (-31 * 128 + 31 * 256) >> 8 = 15 for blue; green 31 -> 15; red 30 -> 15
    CHECK(bl(0xffff, 0x0000, 0x80) == (uint16_t)(15 | (15 << 6) | ((15 << 11) & 0xf700)));
    // RiKN's adds one and clamps
    CHECK(engine::gameRikn.blendAlpha16(0x0000, 0xffff, 0x80) != bl(0x0000, 0xffff, 0x80));
    // green bit 5 and red bit 11 never survive a blend
    CHECK((bl(0x0820, 0x0820, 0x80) & 0x0820) == 0);
}

TEST_CASE("riwcw p1: Scale 0x10030520 on doubles, the alpha rows stepping by the new height") {
    // 4x2 -> 8x4 (sx 2, sy 2): pixels as RiKWA's, alpha row y at y * 4
    formats::Bitmap b = ramp(4, 2, true);
    gfx::scaleRiwc(b, 2.0, 2.0);
    REQUIRE(b.w == 8);
    REQUIRE(b.h == 4);
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 8; x++) CHECK(b.px[(size_t)y * 8 + x] == (uint16_t)((y / 2) * 4 + x / 2));
    REQUIRE(b.alpha.size() == 32);
    // rows overlap: a later row overwrites the tail of the one before
    for (int i = 0; i < 3 * 4 + 8; i++) {
        int y = std::min(i / 4, 3);
        int x = i - y * 4;
        CHECK(b.alpha[(size_t)i] == (uint8_t)((y / 2) * 4 + x / 2 + 1));
    }
    // the tail no row reaches stays as the block came (0 here)
    for (size_t i = 3 * 4 + 8; i < 32; i++) CHECK(b.alpha[i] == 0);
    // the double the runner holds: ftol(10 * 0.7) = 7 (x87 at the crt's 53 bits), where RiKWA's float
    // 0.7f gives ftol(6.99999988) = 6
    formats::Bitmap c = ramp(10, 1, false);
    gfx::scaleRiwc(c, 0.7, 1.0);
    CHECK(c.w == 7);
    formats::Bitmap w = ramp(10, 1, false);
    engine::gameRikwa.observerSaveScale(w, 0.7, 1.0);
    CHECK(w.w == 6);
    CHECK(c.h == 1);
}

TEST_CASE("riwcw p1: Scale 0x10030520 with the new height above the width writes past the alpha block") {
    formats::Bitmap b = ramp(1, 2, true);
    // nw 1, nh 2: row 1's alpha at 2, the block is 2 long. strict mode is off in the tests: dropped
    gfx::scaleRiwc(b, 1.0, 1.0);
    REQUIRE(b.alpha.size() == 2);
    CHECK(b.alpha[0] == 1);
    CHECK(b.alpha[1] == 0);
}

TEST_CASE("riwcw p1: the save hooks scale only when sx or sy is not 1, as doubles") {
    formats::Bitmap b = ramp(4, 4, false);
    float sxs = 0, sys = 0;
    engine::gameRiwc.canvasSaveScaleDbl(b, 1.0, 1.0, false);
    CHECK(b.w == 4);
    engine::gameRiwc.canvasSaveScaleDbl(b, 0.5, 1.0, false);
    CHECK(b.w == 2);
    CHECK(b.h == 4);
    engine::gameRiwc.observerSaveScaleDbl(b, 1.0, 0.5);
    CHECK(b.w == 2);
    CHECK(b.h == 2);
    // a double that is 1 only as a float: RiWC scales (to the same size), RiKN stores nothing
    formats::Bitmap d = ramp(4, 4, false);
    engine::gameRiwc.observerSaveScaleDbl(d, 1.00000001, 1.0);
    CHECK(d.w == 4);
    engine::gameRikn.canvasSaveScale(d, 1.00000001, 1.0, false, sxs, sys);
    CHECK(sxs == 0.0f);
}

TEST_CASE("riwcw p1: CXTimer::pause 0x100e4ff0 / resume 0x100e5030") {
    engine::TimerEntry e;
    e.elapse = 100;
    e.start = 1000;
    e.count = 3;
    engine::gameRiwc.timerPause(e, 1350);
    CHECK(e.paused == 350);
    engine::gameRiwc.timerResume(e, 5000);
    CHECK(e.start == 4650);
    CHECK(e.count == 3);
    // the next firing is 50 after the resume, as it was 50 after the pause
    CHECK(e.start + e.elapse * (e.count + 1) == 5050);
    // RiKwA clears the count
    engine::TimerEntry w = e;
    engine::gameRikwa.timerResume(w, 5000);
    CHECK(w.count == 0);
}

TEST_CASE("riwcw p1: CCollisionInspector::tick 0x10017d00: every queued entry, each change told once") {
    engine::CollisionInspector ci;
    Recorder rec;
    ci.addNotifier(&rec);
    Box a(0, 0, 10, 10), b(5, 0, 15, 10), c(100, 0, 110, 10), d(105, 0, 115, 10);
    for (Box* x : {&a, &b, &c, &d}) ci.addMonitoredObject(x, false);
    ci.onPositionChanged(&a);
    ci.onPositionChanged(&c);
    engine::collisionTickRiwc(ci);
    CHECK(rec.calls == std::vector<Call>{{1, &a, &b}, {1, &c, &d}});
    CHECK((ci.find(&a)->flags & 1) == 0);
    CHECK((ci.find(&c)->flags & 1) == 0);
    CHECK(ci.queue().empty());
    CHECK(ci.find(&b)->with == std::vector<gfx::Drawable*>{&a});
    rec.calls.clear();
    a.r = {50, 0, 60, 10};
    ci.onPositionChanged(&a);
    engine::collisionTickRiwc(ci);
    CHECK(rec.calls == std::vector<Call>{{2, &a, &b}});
    CHECK(ci.find(&b)->with.empty());
}

TEST_CASE("riwcw p1: CWindow::Tick 0x100e9ae0 runs only while the window is active") {
    CHECK(engine::gameRiwc.tickOnlyWhenActive);
    CHECK(engine::windowTickRuns(engine::gameRiwc, true));
    CHECK_FALSE(engine::windowTickRuns(engine::gameRiwc, false));
    // RiKN and RiKwA tick the rest always and gate only their pollers (pollersOnlyWhenActive)
    CHECK(engine::windowTickRuns(engine::gameRikn, false));
    CHECK(engine::windowTickRuns(engine::gameRikwa, false));
    CHECK_FALSE(engine::gameRikn.tickOnlyWhenActive);
    CHECK_FALSE(engine::gameRikwa.tickOnlyWhenActive);
    CHECK(engine::gameRikwa.pollersOnlyWhenActive);
}

TEST_CASE("riwcw p1: CMC_Canvas_Runner::save 0x1005c6f9 deletes the canvas's own graphic without a crop") {
    // the hook answers whether the deleted object is the canvas's own graphic (the runner's strict stop)
    REQUIRE(engine::gameRiwc.canvasSaveScaleDbl != nullptr);
    CHECK(engine::gameRikn.canvasSaveScaleDbl == nullptr);
    CHECK(engine::gameRikwa.canvasSaveScaleDbl == nullptr);
    formats::Bitmap b = ramp(2, 2, false);
    CHECK(engine::gameRiwc.canvasSaveScaleDbl(b, 1.0, 1.0, false));
    // a cropped copy going away is no stop
    CHECK_FALSE(engine::gameRiwc.canvasSaveScaleDbl(b, 1.0, 1.0, true));
}
