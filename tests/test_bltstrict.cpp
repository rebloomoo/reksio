// BltFast with a rect off the destination (gfx/canvas.cpp bltClip): by default clipped to both surfaces; in strict
// mode refused as ddraw refuses it (DDERR_INVALIDRECT, the destination checked only), nothing drawn
#include "doctest.h"

#include "gfx/canvas.h"
#include "objects/behaviour.h"

namespace gfx = bloomoo::gfx;

namespace {

gfx::Surface filled(int w, int h, uint16_t v) {
    gfx::Surface s;
    s.resize(w, h);
    std::fill(s.px.begin(), s.px.end(), v);
    return s;
}

struct Strict {
    bool was = bloomoo::objects::strictMode();
    explicit Strict(bool on) { bloomoo::objects::strictMode() = on; }
    ~Strict() { bloomoo::objects::strictMode() = was; }
};

}  // namespace

TEST_CASE("bltfast: a rect running off the destination") {
    const gfx::Surface src = filled(100, 50, 0x1234);
    for (bool strict : {false, true}) {
        Strict s(strict);
        INFO(strict);
        // off the right edge: 100 wide at x 750 on an 800 wide screen
        gfx::Surface dst = filled(800, 600, 0);
        gfx::bltFast(dst, src, 750, 10, gfx::Rect{0, 0, 100, 50});
        CHECK(dst.px[10 * 800 + 760] == (strict ? 0 : 0x1234));
        CHECK(dst.px[10 * 800 + 799] == (strict ? 0 : 0x1234));
        // a negative x is off too
        dst = filled(800, 600, 0);
        gfx::bltFast(dst, src, -10, 10, gfx::Rect{0, 0, 100, 50});
        CHECK(dst.px[10 * 800 + 0] == (strict ? 0 : 0x1234));
        // inside: drawn either way
        dst = filled(800, 600, 0);
        gfx::bltFast(dst, src, 700, 550, gfx::Rect{0, 0, 100, 50});
        CHECK(dst.px[550 * 800 + 700] == 0x1234);
        CHECK(dst.px[599 * 800 + 799] == 0x1234);
    }
}
