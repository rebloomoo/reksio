// the refresh regions of risp and riu in strict mode (gfx/refreshregion_riwc_ric_riu_risp.cpp): the region list's add
// (risp FUN_1004bc60 slot 0x60, riu 0x1008a520 slot 0x58), CRefreshScreen::Invalidate (risp 0x1004d0e0, riu
// 0x1008c2d0), __redraw (risp 0x1004c9d0, riu 0x1008ba60) blending an object once per region it touches, and the
// whole-frame draw outside strict mode
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "gfx/canvas.h"
#include "gfx/surface.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/image.h"

using namespace bloomoo;

namespace {
struct GameScope {
    explicit GameScope(const char* g) { REQUIRE(engine::setGame(g)); }
    ~GameScope() { engine::setGame("rikn"); }
};
struct StrictScope {
    bool was;
    explicit StrictScope(bool on) : was(objects::strictMode()) { objects::strictMode() = on; }
    ~StrictScope() { objects::strictMode() = was; }
};
std::shared_ptr<formats::Bitmap> bitmap(int w, int h, uint16_t px, uint8_t a) {
    auto b = std::make_shared<formats::Bitmap>();
    b->w = w;
    b->h = h;
    b->px.assign((size_t)w * h, px);
    b->alpha.assign((size_t)w * h, a);
    return b;
}
std::vector<gfx::Rect> rects(const gfx::Canvas& c) {
    std::vector<gfx::Rect> v;
    for (auto& q : c.regions.rects) v.push_back(q ? *q : gfx::Rect{-1, -1, -1, -1});
    return v;
}
bool same(const gfx::Rect& a, const gfx::Rect& b) { return a.x0 == b.x0 && a.y0 == b.y0 && a.x1 == b.x1 && a.y1 == b.y1; }
}  // namespace

TEST_CASE("refreshregion: risp's add keeps the larger of two rects that hold one another, else both (FUN_1004bc60)") {
    GameScope g("risp");
    StrictScope s(true);
    gfx::Canvas c;
    // the ctor's list: full with one null entry (0x1004bb30 with 1); a full list takes nothing
    CHECK(c.regions.flag == 1);
    gfx::Rect r{0, 0, 10, 10};
    c.regionAdd(&r);
    CHECK(c.regions.rects.size() == 1);
    c.regionClear();
    c.regionAdd(&r);
    gfx::Rect in{2, 2, 5, 5};
    c.regionAdd(&in);  // inside a kept one: dropped
    REQUIRE(rects(c).size() == 1);
    gfx::Rect big{0, 0, 20, 20};
    c.regionAdd(&big);  // holds the kept one: it goes, the new one is appended
    REQUIRE(rects(c).size() == 1);
    CHECK(same(rects(c)[0], big));
    gfx::Rect over{15, 15, 30, 30};
    c.regionAdd(&over);  // overlapping, neither inside: both kept (the overlap drawn twice)
    REQUIRE(rects(c).size() == 2);
    CHECK(same(rects(c)[1], over));
    // {0, 0, 800, 600} is a rect like any other in risp (Invalidate 0x1004d0e0 never passes null)
    c.regionAdd(nullptr);
    CHECK(c.regions.flag == 1);
}

TEST_CASE("refreshregion: riu's add splits the new rect against the first kept one it overlaps (0x1008a520)") {
    GameScope g("riu");
    StrictScope s(true);
    gfx::Canvas c;
    c.regionClear();
    gfx::Rect k{0, 0, 10, 10}, n{5, 0, 15, 10};
    c.regionAdd(&k);
    c.regionAdd(&n);
    // case 0x1008a8e9: P(kx1, ny0, nx1, ny1), P(nx0, ky1, kx1, ny1) (0 high: it overlaps nothing, appended so)
    auto v = rects(c);
    REQUIRE(v.size() == 3);
    CHECK(same(v[0], k));
    CHECK(same(v[1], gfx::Rect{10, 0, 15, 10}));
    CHECK(same(v[2], gfx::Rect{5, 10, 10, 10}));
    // n holds k (0x1008a882): k removed, n added again
    gfx::Rect all{0, 0, 20, 20};
    c.regionClear();
    c.regionAdd(&k);
    c.regionAdd(&all);
    v = rects(c);
    REQUIRE(v.size() == 1);
    CHECK(same(v[0], all));
    // k holds n: nothing
    gfx::Rect small{1, 1, 2, 2};
    c.regionAdd(&small);
    CHECK(rects(c).size() == 1);
    // exactly {0, 0, 800, 600}: full
    gfx::Rect screen{0, 0, 800, 600};
    c.regionAdd(&screen);
    CHECK(c.regions.flag == 1);
    REQUIRE(c.regions.rects.size() == 1);
    CHECK(!c.regions.rects[0]);
}

TEST_CASE("refreshregion: Invalidate cuts to the screen; risp also lists the background rect (0x1004d0e0, 0x1004c140)") {
    GameScope g("risp");
    StrictScope s(true);
    gfx::Canvas c;
    c.regionClear();
    gfx::Rect r{-5, 590, 20, 700};
    c.invalidate(&r);
    REQUIRE(rects(c).size() == 1);
    CHECK(same(rects(c)[0], gfx::Rect{0, 590, 20, 600}));
    REQUIRE(c.bgRects.size() == 1);
    CHECK(same(c.bgRects[0], gfx::Rect{0, 590, 20, 600}));
    gfx::Rect off{900, 0, 950, 10};
    c.invalidate(&off);  // nothing left of it: neither list
    CHECK(rects(c).size() == 1);
    CHECK(c.bgRects.size() == 1);
    // null: the whole 800 x 600 into both; the background's list is then the whole screen alone and takes nothing
    c.invalidate(nullptr);
    REQUIRE(c.bgRects.size() == 2);
    c.bgInvalidate(nullptr);
    REQUIRE(c.bgRects.size() == 1);
    c.bgInvalidate(&r);
    CHECK(c.bgRects.size() == 1);
    c.presented();  // CWindow::Redraw's Validate
    CHECK(c.bgRects.empty());
    // not strict: Invalidate does nothing
    StrictScope off2(false);
    c.regionClear();
    c.invalidate(&r);
    CHECK(c.regions.rects.empty());
}

namespace {
// an IMAGE of 4 x 1 white pixels at alpha 0x80 at (10, 10) over a black background, in a canvas of the game
struct Scene {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    objects::Image im{&scene, nullptr};
    gfx::Surface screen;
    Scene() {
        scene.setEngine(&eng);
        im.setBitmapRef(bitmap(4, 1, 0xffff, 0x80), true);
        im.x = 10;
        im.y = 10;
        im.visible = true;
        eng.canvas().setBackgroundPixels(800, 600, std::vector<uint16_t>((size_t)800 * 600, 0));
        screen.resize(800, 600);
    }
    ~Scene() { eng.canvas().remove(&im); }
    uint16_t at(int x) const { return screen.px[(size_t)10 * 800 + x]; }
};
}  // namespace

TEST_CASE("refreshregion: risp __redraw blends an object once per region it touches, the overlap twice (0x1004c9d0)") {
    GameScope g("risp");
    StrictScope s(true);
    Scene sc;
    gfx::Canvas& cv = sc.eng.canvas();
    cv.regionClear();
    cv.put(&sc.im, 0);  // put 0x1004d230 invalidates the box
    REQUIRE(rects(cv).size() == 1);
    CHECK(same(rects(cv)[0], gfx::Rect{10, 10, 14, 11}));
    cv.render(sc.screen);
    cv.presented();
    CHECK(rects(cv).empty());  // __redraw cleared the regions (vt 0x4c)
    const uint16_t once = sc.at(10);
    CHECK(once != 0);
    CHECK(sc.at(13) == once);
    // two regions that overlap at x 11: the background back in both, the image drawn in each
    gfx::Rect a{10, 10, 12, 11}, b{11, 10, 14, 11};
    cv.invalidate(&a);
    cv.invalidate(&b);
    REQUIRE(rects(cv).size() == 2);
    cv.render(sc.screen);
    cv.presented();
    CHECK(sc.at(10) == once);
    CHECK(sc.at(12) == once);
    CHECK(sc.at(11) != once);  // blended twice over the background
    // nothing invalidated: the screen is left as it is (a pixel written in the meantime stays)
    sc.screen.px[(size_t)10 * 800 + 12] = 0x1234;
    cv.render(sc.screen);
    CHECK(sc.at(12) == 0x1234);
    // a region holding the whole object marks it: a second region over it draws nothing more (the drawn mark)
    gfx::Rect whole{0, 0, 100, 100}, again{9, 9, 30, 30};
    cv.invalidate(&whole);
    cv.regionClear();
    cv.regionAdd(&whole);
    cv.regionAdd(&again);  // inside the first: dropped by the add
    gfx::Rect part{12, 0, 200, 50};
    cv.regionAdd(&part);  // overlaps, kept: but the image is marked by the first
    cv.render(sc.screen);
    cv.presented();
    CHECK(sc.at(12) == once);
    CHECK(sc.at(11) == once);
}

TEST_CASE("refreshregion: outside strict mode every frame is drawn whole, each object once") {
    GameScope g("risp");
    StrictScope s(false);
    Scene sc;
    gfx::Canvas& cv = sc.eng.canvas();
    cv.put(&sc.im, 0);
    cv.render(sc.screen);
    const uint16_t once = sc.at(11);
    sc.screen.px[(size_t)10 * 800 + 12] = 0x1234;
    cv.render(sc.screen);
    CHECK(sc.at(11) == once);
    CHECK(sc.at(12) == once);
    CHECK(sc.im.canvas3c == nullptr);
}

TEST_CASE("refreshregion: riu draws an invalidated object once, cut to the screen, and keeps the regions for the window") {
    GameScope g("riu");
    StrictScope s(true);
    Scene sc;
    gfx::Canvas& cv = sc.eng.canvas();
    cv.regionClear();
    cv.put(&sc.im, 0);
    cv.render(sc.screen);
    const uint16_t once = sc.at(11);
    // __redraw 0x1008ba60 leaves the regions; CWindow::Redraw 0x100a43c0 clears them on the blit path
    CHECK(rects(cv).size() == 1);
    cv.presented();
    CHECK(rects(cv).empty());
    // CGraphicsObject::Invalidate 0x10025b60 sets +0x108: the next redraw draws it once whatever the regions
    gfx::Canvas::gfxInvalidate(sc.im);
    CHECK(sc.im.invalidated108);
    gfx::Rect a{10, 10, 12, 11};
    cv.invalidate(&a);
    cv.render(sc.screen);
    CHECK(!sc.im.invalidated108);
    CHECK(sc.at(11) != 0);
    cv.presented();
    // a flip chain ("pf"): the regions are never cleared
    cv.flipChain = true;
    cv.invalidate(&a);
    cv.presented();
    CHECK(!rects(cv).empty());
    cv.flipChain = false;
    cv.presented();
    (void)once;
}

TEST_CASE("refreshregion: ric and riwc invalidate without a canvas test for their flag (0x1002b500, 0x1002fbd0)") {
  for (const char* game : {"ric", "riwc"}) {
    CAPTURE(game);
    GameScope g(game);
    StrictScope s(true);
    Scene sc;
    gfx::Canvas& cv = sc.eng.canvas();
    // not on a canvas: +0x11c set all the same, no region
    cv.regionClear();
    gfx::Canvas::gfxInvalidate(sc.im);
    CHECK(sc.im.invalidated108);
    CHECK(rects(cv).empty());
    sc.im.invalidated108 = false;
    cv.put(&sc.im, 0);
    REQUIRE(rects(cv).size() == 1);
    // the riu split (0x100c8140) and the background per region by the scroll mode (0x100c8de0)
    cv.render(sc.screen);
    const uint16_t once = sc.at(11);
    CHECK(once != 0);
    CHECK(rects(cv).size() == 1);  // __redraw 0x100c9cc0 leaves them
    cv.presented();                // CWindow::Redraw 0x100e1440 clears them (blit path)
    CHECK(rects(cv).empty());
    // two overlapping regions are split, so nothing is drawn twice (the 0 high piece {11, 11, 12, 11} is kept)
    gfx::Rect a{10, 10, 12, 11}, b{11, 10, 14, 11};
    cv.invalidate(&a);
    cv.invalidate(&b);
    REQUIRE(rects(cv).size() == 3);
    CHECK(same(rects(cv)[1], gfx::Rect{12, 10, 14, 11}));
    CHECK(same(rects(cv)[2], gfx::Rect{11, 11, 12, 11}));
    cv.render(sc.screen);
    CHECK(sc.at(11) == once);
    cv.presented();
  }
}

TEST_CASE("refreshregion: risp's CImage redraw is not cut to the screen, a row past the right edge goes on in the next (0x100210a0)") {
    // +0x69 (autoClip) 0 from CGraphicsObject(CWindow*) 0x1001f950: the copy runs on through the surface's rows
    GameScope g("risp");
    gfx::Surface s;
    s.resize(4, 3);
    formats::Bitmap b;
    b.w = 3;
    b.h = 2;
    b.px = {1, 2, 3, 4, 5, 6};
    gfx::blitLinear(s, b, 2, 0, 0xff, gfx::Rect{0, 0, 3, 2});
    CHECK(s.px[2] == 1);
    CHECK(s.px[3] == 2);
    CHECK(s.px[4] == 3);  // row 1, x 0
    CHECK(s.px[6] == 4);
    CHECK(s.px[7] == 5);
    CHECK(s.px[8] == 6);  // row 2, x 0
    CHECK(s.px[5] == 0);
    // past the left edge the row before ends it
    gfx::Surface t;
    t.resize(4, 2);
    formats::Bitmap c;
    c.w = 2;
    c.h = 1;
    c.px = {7, 8};
    gfx::blitLinear(t, c, -1, 1, 0xff, gfx::Rect{0, 0, 2, 1});
    CHECK(t.px[3] == 7);  // row 0, x 3
    CHECK(t.px[4] == 8);  // row 1, x 0
}
