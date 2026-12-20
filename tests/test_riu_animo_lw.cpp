// riu's animo group, ledger wave: CBackgroundManager::Redraw
// 0x1008afc0 of PIKLIB71.dll, with the other games' rows unchanged
#include <doctest.h>

#include <vector>

#include "engine/game.h"
#include "engine/game_animo_riu_risp.h"
#include "formats/image.h"
#include "gfx/canvas.h"

using namespace bloomoo;

namespace {

struct RiuBkg {
    engine::GameProfile g = engine::gameRikn;
    const engine::GameProfile* old;
    RiuBkg() {
        engine::applyRiuAnimo(g);
        old = engine::swapGame(&g);
    }
    ~RiuBkg() { engine::swapGame(old); }
};

// a w x h background whose pixel is its index + 1
formats::Bitmap numbered(int w, int h) {
    formats::Bitmap b;
    b.w = w;
    b.h = h;
    for (int i = 0; i < w * h; i++) b.px.push_back((uint16_t)(i + 1));
    return b;
}

gfx::Surface screen(int w, int h) {
    gfx::Surface s;
    s.resize(w, h);
    s.fill(0xeeee);
    return s;
}

}

TEST_CASE("riu animo lw: applyRiuAnimo sets bkgRedrawRiu, the other rows do not") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRiuAnimo(g);
    CHECK(g.bkgRedrawRiu);
    CHECK_FALSE(engine::gameRikn.bkgRedrawRiu);
    CHECK_FALSE(engine::gameRikwa.bkgRedrawRiu);
    CHECK_FALSE(engine::gameRiwc.bkgRedrawRiu);
    CHECK_FALSE(engine::ricRow().bkgRedrawRiu);
}

TEST_CASE("riu CBackgroundManager::Redraw 0x1008afc0: the whole screen at 0, 0, a smaller background centred") {
    RiuBkg riu;
    gfx::Canvas cv;
    cv.width = 4;
    cv.height = 2;
    cv.setBackground(numbered(4, 2));
    gfx::Surface s = screen(4, 2);
    cv.drawBackground(s);
    for (int i = 0; i < 8; i++) CHECK(s.px[(size_t)i] == i + 1);
    // the position is not taken modulo the size nor written back
    cv.setBackgroundPos(-9, 0);
    cv.drawBackground(s);
    CHECK(cv.backgroundX() == -9);
    // a 2 x 1 background: Blt 0x10017e70 centres a rect bigger than the surface ((4 - 2) >> 1, (2 - 1) >> 1)
    gfx::Canvas small;
    small.width = 4;
    small.height = 2;
    small.setBackground(numbered(2, 1));
    gfx::Surface t = screen(4, 2);
    small.drawBackground(t);
    CHECK(t.px[0] == 0xeeee);
    CHECK(t.px[1] == 1);
    CHECK(t.px[2] == 2);
    CHECK(t.px[3] == 0xeeee);
    CHECK(t.px[5] == 0xeeee);
}

TEST_CASE("riu CBackgroundManager::Redraw 0x1008afc0: a seam inside the screen, then the region paths") {
    RiuBkg riu;
    gfx::Canvas cv;
    cv.width = 4;
    cv.height = 2;
    cv.setBackground(numbered(4, 2));
    cv.setBackgroundPos(2, 0);
    gfx::Surface s = screen(4, 2);
    // 0x1008b18d: bx < bw < sw + bx: columns 2..3 at 0, then 0..1 at bw - bx
    cv.drawBackground(s);
    CHECK(s.px[0] == 3);
    CHECK(s.px[1] == 4);
    CHECK(s.px[2] == 1);
    CHECK(s.px[3] == 2);
    CHECK(s.px[4] == 7);
    // a region across the seam (0x1008b2a8): {0, 0, 2, 2} at bx 3: column 3 at 0, then column 0 at bw - bx = 1
    cv.setBackgroundPos(3, 0);
    gfx::Surface r = screen(4, 2);
    const gfx::Rect reg{0, 0, 2, 2};
    cv.drawBackground(r, &reg);
    CHECK(r.px[0] == 4);
    CHECK(r.px[1] == 1);
    CHECK(r.px[2] == 0xeeee);
    // a region that does not cross it (0x1008b31f): its x modulo bw, blitted at its own left top
    cv.setBackgroundPos(1, 0);
    gfx::Surface q = screen(4, 2);
    const gfx::Rect one{0, 0, 1, 2};
    cv.drawBackground(q, &one);
    CHECK(q.px[0] == 2);
    CHECK(q.px[4] == 6);
    CHECK(q.px[1] == 0xeeee);
    // both offsets above 0 (0x1008b096): the screen's rect kept inside the background, whatever the region
    cv.setBackgroundPos(1, 1);
    gfx::Surface b = screen(4, 2);
    cv.drawBackground(b, &one);
    CHECK(b.px[0] == 1);
    CHECK(b.px[3] == 4);
}

TEST_CASE("riu CBackgroundManager::Redraw 0x1008afc0: no background draws nothing (the dll calls through null)") {
    RiuBkg riu;
    gfx::Canvas cv;
    cv.width = 2;
    cv.height = 1;
    gfx::Surface s = screen(2, 1);
    cv.drawBackground(s);
    CHECK(s.px[0] == 0xeeee);
}

TEST_CASE("riu ROTATE static filter 0x10026b70: 0 degrees keeps the picture, a 0 alpha is not copied, no move") {
    formats::Bitmap b = numbered(3, 2);
    b.alpha = {255, 0, 255, 255, 255, 255};
    gfx::Rotated r = gfx::rotateFilterRiu(b, 0.0, 1);
    CHECK(r.bmp.w == 3);
    CHECK(r.bmp.h == 2);
    REQUIRE(r.bmp.alpha.size() == 6);
    CHECK(r.bmp.px[0] == 1);
    CHECK(r.bmp.px[1] == 0);
    CHECK(r.bmp.alpha[1] == 0);
    CHECK(r.bmp.px[5] == 6);
    CHECK(r.moveX == 0);
    CHECK(r.moveY == 0);
    // 90 degrees: a 3 x 2 picture turns 2 x 3 (|ftol| of the corner differences), the old centre less the new half
    gfx::Rotated q = gfx::rotateFilterRiu(b, 90.0, 0);
    CHECK(q.bmp.w == 2);
    CHECK(q.bmp.h == 3);
    CHECK(q.moveX == 1 - 1);
    CHECK(q.moveY == 1 - 1);
    engine::GameProfile g = engine::gameRikn;
    engine::applyRiuAnimo(g);
    CHECK(g.staticRotateRiu == &gfx::rotateFilterRiu);
    CHECK(g.staticRotate == nullptr);
    CHECK(engine::gameRikn.staticRotateRiu == nullptr);
    CHECK(engine::ricRow().staticRotateRiu == nullptr);
}

TEST_CASE("riu animo lw: the WATER tables and the randomized sound's IsPlaying are riu's only") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRiuAnimo(g);
    CHECK(g.waterTablesFsin);
    CHECK(g.randomSoundIsPlaying);
    CHECK_FALSE(engine::gameRikn.waterTablesFsin);
    CHECK_FALSE(engine::gameRiwc.randomSoundIsPlaying);
    CHECK_FALSE(engine::ricRow().waterTablesFsin);
    CHECK_FALSE(engine::ricRow().randomSoundIsPlaying);
}
