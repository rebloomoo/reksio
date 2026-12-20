// CMC_Animo::done N 0x1002edb0 / W 0x1002f100 / riwc 0x1003af90 (ric 0x10035ba0) never calls
// CWindow::removeMouseListener; only ~CMC_Animo does, when +0x61 is set (N 0x1002dba0, W 0x1002def0,
// riwc 0x100390b0, ric 0x10033c00)
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {
std::shared_ptr<engine::AnnData> oneFrameAnn() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    formats::AnnImage im;
    im.w = im.h = 10;
    im.packed.w = im.packed.h = 10;
    im.packed.data.assign(200, 0);
    d->file.images.push_back(im);
    formats::AnnEvent e;
    e.name = "A";
    e.raw.assign(0x43, 0);
    e.raw[0x20] = 1;
    e.raw[0x36] = 0xff;
    e.imageIndex = {0};
    e.frames.resize(1);
    d->file.events.push_back(e);
    return d;
}

// a scene with ANIMO AN on P.ANN and an ONCLICK handler, which registers it with the window
struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    std::shared_ptr<engine::AnnData> ann = oneFrameAnn();
    Env() {
        scene.setEngine(&eng);
        engine::Resources::Prepared p;
        p.anns.push_back({engine::resolveFile("P.ANN", scene.fileDir()), ann});
        eng.resources().adopt(p);
        std::vector<std::string> lines{"OBJECT=B",          "B:TYPE=BEHAVIOUR",  "B:CODE={}",
                                       "OBJECT=AN",         "AN:TYPE=ANIMO",     "AN:FILENAME=P.ANN",
                                       "AN:TOCANVAS=TRUE",  "AN:ONCLICK=B"};
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    objects::Animo* animo() { return static_cast<objects::Animo*>(scene.getObject("AN")); }
    int listed(objects::Animo* a) { return eng.input().mouseListenerCount(static_cast<engine::MouseListener*>(a)); }
};
}  // namespace

TEST_CASE("ricleft: CMC_Animo::done keeps the mouse listener, ~CMC_Animo removes it") {
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc}) {
        const engine::GameProfile* was = engine::swapGame(g);
        {
            Env e;
            auto* an = e.animo();
            REQUIRE(an);
            REQUIRE(an->listening);
            CHECK(e.listed(an) == 1);
            // done's body runs only with a player (+0x58)
            REQUIRE(an->hasPlayer());
            an->done();
            CHECK(an->listening);
            CHECK(e.listed(an) == 1);
            const engine::MouseListener* l = an;
            auto own = e.scene.removeObject(an);
            REQUIRE(own);
            own.reset();
            CHECK(e.eng.input().mouseListenerCount(l) == 0);
        }
        engine::swapGame(was);
    }
}
