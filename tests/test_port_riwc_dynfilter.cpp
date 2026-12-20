// port-riwc-2: riwc's dynamic FILTER where BlooMooDLL.dll differs from N:
// the WATER tables (createFilter 0x100704c0, 0x1002bf30) and WAVING 0x1002c180 on the fsin / fcos
// instructions, the fade kernels' unordered compares (0x1001ff40, 0x1001fff0)
#include <doctest.h>

#include <cmath>
#include <limits>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/runners_riwc_ric.h"
#include "objects/container.h"
#include "objects/filter.h"
#include "objects/image.h"
#include "objects/x87_math.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {
struct RiwcScope {
    const engine::GameProfile* was;
    RiwcScope() : was(engine::swapGame(&engine::gameRiwc)) {}
    ~RiwcScope() { engine::swapGame(was); }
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
        formats::Bitmap b;
        b.w = 5;
        b.h = 3;
        b.px.assign(15, 7);
        im->setBitmapRef(std::make_shared<formats::Bitmap>(std::move(b)), true);
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
};
}  // namespace

TEST_CASE("riwc WATER 0x1002bf30: fsqrt kept on the register, fsin / fcos of it, each stored to a float") {
    RiwcScope riwc;
    DynScene s("WATER");
    s.run("F^LINK(\"IM\")");
    const auto& r = *s.f->filter()->records()[0];
    REQUIRE(r.wsin.size() == 15);
    // pixel (c, row): dx = 2 - c, dy = 1 - row, d = sqrt(dx * dx + dy * dy) as a double
    for (int row = 0, k = 0; row < 3; row++)
        for (int c = 0; c < 5; c++, k++) {
            const int dx = 2 - c, dy = 1 - row;
            const double d = std::sqrt((double)(dx * dx + dy * dy));
            CHECK(r.wsin[(size_t)k] == objects::x87::toFloat(engine::fsinFcos(d, false)));
            CHECK(r.wcos[(size_t)k] == objects::x87::toFloat(engine::fsinFcos(d, true)));
        }
}

TEST_CASE("riwc FADEOUT 0x1001ff40: an unordered compare is the end, the opacity is not set") {
    const double inf = std::numeric_limits<double>::infinity();
    for (bool riwcGame : {false, true}) {
        const engine::GameProfile* was = riwcGame ? engine::swapGame(&engine::gameRiwc) : nullptr;
        {
            DynScene s("FADEOUT");
            // START inf, SPEED inf: e +8 = inf on START, inf - inf is a nan
            s.run("F^SETPROPERTY(\"START\",\"1e999\")");
            s.run("F^SETPROPERTY(\"SPEED\",\"1e999\")");
            s.run("F^LINK(\"IM\")");
            s.run("F^START(\"IM\")");
            auto* r = s.f->filter()->records()[0].get();
            REQUIRE(r->value == inf);
            s.f->filter()->tick();
            if (riwcGame) CHECK(r->value == 0.0);  // END, done
            else CHECK(std::isnan(r->value));
        }
        if (was) engine::swapGame(was);
    }
}
