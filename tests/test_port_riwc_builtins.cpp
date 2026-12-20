// port-riwc: the rows of riwc's BlooMooDLL.dll the port wave settled,
// each against the dll function it names
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/button.h"
#include "objects/container.h"
#include "objects/vector.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "gfx/surface.h"
#include "objects/misc.h"

#include <cmath>

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
struct RiwcScope {
    const engine::GameProfile* was;
    RiwcScope() : was(engine::swapGame(&engine::gameRiwc)) {}
    ~RiwcScope() { engine::swapGame(was); }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    Value run(const std::string& s) { return script::runText(s, ctx); }
    std::string log() { return run("LOG^GET()").s; }
};
}

TEST_CASE("riwc's dummy runner 0x10067d90 / 0x10069000 has no FOR: @FOR runs nothing") {
    const std::vector<std::string> lines = {"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=LOG", "LOG:TYPE=STRING",
                                            "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={LOG^SET([LOG+I]);}"};
    {
        // rikn's 0x10053790 names FOR (0x13), its run 0x100568c0 loops
        Env e(lines);
        e.run("@FOR(I,\"B\",0,3,1)");
        CHECK(e.log() == "012");
    }
    {
        RiwcScope riwc;
        CHECK(engine::game().builtinNoFor);
        Env e(lines);
        Value r = e.run("@FOR(I,\"B\",0,3,1)");
        CHECK(e.log() == "");
        CHECK(r.type == script::VType::None);
        // the names riwc's table has still run: LOOP 0x1006a680, twice (B logs I, which LOOP leaves alone)
        e.run("@LOOP(\"B\",0,2,1)");
        CHECK(e.log() == "00");
    }
}

TEST_CASE("riwc CButton::Accent(_accent) 0x10015420: CHotSpot::Set on the standard, onMove or onClick graphic") {
    Container scene{nullptr, "S", objects::TScene};
    objects::Button b(&scene, objects::Button::Bare{});
    gfx::Drawable* std = reinterpret_cast<gfx::Drawable*>(0x10);
    gfx::Drawable* mv = reinterpret_cast<gfx::Drawable*>(0x20);
    gfx::Drawable* ck = reinterpret_cast<gfx::Drawable*>(0x30);
    b.gfxStd = std;
    b.gfxOnMove = mv;
    b.gfxOnClick = ck;
    b.rect = {1, 2, 3, 4};
    b.accentState(1);
    CHECK(b.gfx == mv);
    CHECK(b.rect.x1 == b.rect.x0);
    CHECK(b.gfxAccent == nullptr);
    b.accentState(2);
    CHECK(b.gfx == ck);
    b.accentState(0);
    CHECK(b.gfx == std);
    // any other value leaves the hotspot as it was
    b.rect = {1, 2, 3, 4};
    b.accentState(3);
    CHECK(b.gfx == std);
    CHECK(b.rect.x1 == 3);
    b.gfxStd = b.gfxOnMove = b.gfxOnClick = nullptr;
    b.gfx = nullptr;
}

namespace {
formats::Bitmap patternBitmap(int w, int h) {
    formats::Bitmap b;
    b.w = w;
    b.h = h;
    b.px.resize((size_t)w * h);
    for (size_t i = 0; i < b.px.size(); i++) b.px[i] = (uint16_t)(i * 37 + 1);
    return b;
}
}

TEST_CASE("riwc STATICFILTER ROTATE 0x10031d60: the folded angle, fsin / fcos and (y c + h / 2) + x0 s") {
    const formats::Bitmap b = patternBitmap(37, 23);
    // 0 degrees: the same picture, no move
    gfx::Rotated z = gfx::rotateFilterRiwcRic(b, 0.0);
    CHECK(z.bmp.w == 37);
    CHECK(z.bmp.h == 23);
    CHECK(z.bmp.px == b.px);
    CHECK(z.moveX == 0);
    CHECK(z.moveY == 0);
    // the listing's sums for every destination pixel; somewhere they part from rikn's kernel
    int differs = 0, bad = 0;
    for (int deg = 1; deg < 360; deg++) {
        gfx::Rotated r = gfx::rotateFilterRiwcRic(b, (double)deg);
        gfx::Rotated n = gfx::rotateFilter(b, (double)deg, 0);
        if (r.bmp.px != n.bmp.px) differs++;
        const double a = (double)deg * -0.017453233333333335;
        const double s = std::sin(a), c = std::cos(a);
        const int W2 = r.bmp.w / 2, H2 = r.bmp.h / 2;
        for (int ix = 0; ix < r.bmp.w; ix++)
            for (int iy = 0; iy < r.bmp.h; iy++) {
                const double x0 = ix - W2, y = iy - H2;
                const int sx = (int)((x0 * c - y * s) + 18.0);
                const int sy = (int)((y * c + 11.0) + x0 * s);
                const uint16_t want = (sx < 0 || sy < 0 || sx >= 37 || sy >= 23) ? 0 : b.px[(size_t)sy * 37 + sx];
                if (r.bmp.px[(size_t)iy * r.bmp.w + ix] != want) bad++;
            }
    }
    CHECK(bad == 0);
    // the angle: one fmul by the folded constant is not rikn's (deg * -3.141582) / 180 for every angle
    int angleBits = 0;
    for (int deg = 1; deg < 360; deg++)
        if ((double)deg * -0.017453233333333335 != ((double)deg * -3.141582) / 180.0) angleBits++;
    CHECK(angleBits > 0);
    // the pictures of these sizes and whole angles come out alike all the same: the sums seldom truncate apart
    MESSAGE("angles whose radians differ: " << angleBits << ", pictures that differ: " << differs);
}

TEST_CASE("riwc STATICFILTER settings 0x100a9000 / 0x100aa710 / 0x100aa810: ONEATTIME through 0x10071a70, no SMOOTH") {
    const std::vector<std::string> lines = {"OBJECT=FR", "FR:TYPE=STATICFILTER", "FR:ACTION=ROTATE",
                                            "OBJECT=FS", "FS:TYPE=STATICFILTER", "FS:ACTION=SCALE"};
    auto set = [](Env& e) {
        e.run("FR^SETPROPERTY(\"SMOOTH\",\"1\")");
        e.run("FR^SETPROPERTY(\"ONEATTIME\",\"TRUE\")");
        e.run("FR^SETPROPERTY(\"ANGLE\",\"30\")");
        e.run("FR^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
        e.run("FS^SETPROPERTY(\"SMOOTH\",\"2\")");
        e.run("FS^SETPROPERTY(\"FACTORX\",\"2\")");
    };
    {
        Env e(lines);
        set(e);
        auto* fr = dynamic_cast<objects::StaticFilter*>(e.scene.getObject("FR"));
        auto* fs = dynamic_cast<objects::StaticFilter*>(e.scene.getObject("FS"));
        REQUIRE(fr);
        REQUIRE(fs);
        CHECK(fr->smooth == 1);
        CHECK(fr->oneAtTime);
        CHECK(fs->scaleSmooth == 2);
    }
    {
        RiwcScope riwc;
        Env e(lines);
        set(e);
        auto* fr = dynamic_cast<objects::StaticFilter*>(e.scene.getObject("FR"));
        auto* fs = dynamic_cast<objects::StaticFilter*>(e.scene.getObject("FS"));
        REQUIRE(fr);
        REQUIRE(fs);
        CHECK(fr->smooth == 0);
        // the base's else 0x100a90e8 calls 0x10071a70 (= ric 0x1006c890), which takes ONEATTIME (dllports merge)
        CHECK(fr->oneAtTime);
        CHECK(fr->angle == 30.0);
        CHECK(fr->canUndo);
        CHECK(fs->scaleSmooth == 0);
        CHECK(fs->factorX == 2.0);
    }
}
