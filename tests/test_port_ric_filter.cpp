// port-ric: ric's FILTER (RiC-Patched/PIKLIB8.dll) where it differs from rikn's: the WATER tables 0x1006b250 /
// 0x10027540 (fsin / fcos / fsqrt of the register), the kernels' static crt _ftol, the fades' nan compares
// (0x1001f9f0, 0x1001faa0). each case runs the shared filter under ric's row and under rikn's
#include <doctest.h>

#include <cmath>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/runners_riwc_ric.h"
#include "objects/container.h"
#include "objects/filter.h"
#include "objects/image.h"
#include "objects/msvcr80_sincos.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {

struct Scope {
    const engine::GameProfile* was;
    explicit Scope(const engine::GameProfile& g) : was(engine::swapGame(&g)) {}
    ~Scope() { engine::swapGame(was); }
};

struct DynScene {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Filter* f = nullptr;
    objects::Image* im = nullptr;
    explicit DynScene(const std::string& action) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto file = std::make_shared<script::CnvFile>(
            script::parseCnvLines({"OBJECT=IM", "IM:TYPE=IMAGE", "OBJECT=F", "F:TYPE=FILTER", "F:ACTION=" + action}));
        eng.initObjects(eng.createObjects(&scene, file));
        f = static_cast<objects::Filter*>(scene.getObject("F"));
        im = static_cast<objects::Image*>(scene.getObject("IM"));
        REQUIRE(f);
        REQUIRE(im);
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    void pixels(int w, int h) {
        formats::Bitmap b;
        b.w = w;
        b.h = h;
        b.px.assign((size_t)w * h, 7);
        im->setBitmapRef(std::make_shared<formats::Bitmap>(std::move(b)), true);
    }
};

}  // namespace

TEST_CASE("port-ric WATER 0x10027540: fsqrt, then fsin / fcos of that register (no float distance)") {
    Scope s(engine::gameRic);
    DynScene d("WATER");
    d.pixels(5, 3);
    d.run("F^LINK(\"IM\")");
    const auto& r = *d.f->filter()->records()[0];
    REQUIRE(r.wsin.size() == 15);
    // pixel (0, 0): dx = 2, dy = 1, sqrt(5) kept at 53 bits
    const double dist = std::sqrt(5.0);
    CHECK(r.wsin[0] == objects::x87::toFloat(engine::fsinFcos(dist, false)));
    CHECK(r.wcos[0] == objects::x87::toFloat(engine::fsinFcos(dist, true)));
}

TEST_CASE("port-ric WATER under rikn's row keeps msvcr80's _CIsin of the float distance") {
    Scope s(engine::gameRikn);
    DynScene d("WATER");
    d.pixels(5, 3);
    d.run("F^LINK(\"IM\")");
    const auto& r = *d.f->filter()->records()[0];
    const float dist = (float)std::sqrt(5.0);
    CHECK(r.wsin[0] == objects::x87::toFloat(objects::msvcr80::sinEntry((double)dist, objects::x87::nowMxcsr(),
                                                                         objects::x87::nowCw())));
}

TEST_CASE("port-ric FADEOUT: the fade runs down to END and stops there under both rows") {
    for (const engine::GameProfile* g : {&engine::gameRic, &engine::gameRikn}) {
        Scope s(*g);
        DynScene d("FADEOUT");
        d.pixels(1, 1);
        d.run("F^SETPROPERTY(\"SPEED\",\"100\")");
        d.run("F^LINK(\"IM\")");
        d.run("F^START(\"IM\")");
        CHECK(d.im->opacity == 255);
        d.f->filter()->tick();
        CHECK(d.im->opacity == 155);
        d.f->filter()->tick();
        d.f->filter()->tick();
        CHECK(d.im->opacity == 0);
    }
}
