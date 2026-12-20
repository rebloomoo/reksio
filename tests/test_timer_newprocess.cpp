// CXTimer::enabled across a game's restart in this process: the dll's static is 1 in its image (rikn 0x10232a84) and
// only CXTimer::enable 0x101006d0 writes it (the scene's PAUSE 0x10085770 and RESUME 0x10085820 / 0x10085990), so a
// game quit while its scene was paused starts again with its timers on. rikn's BDUSA pauses in BEHLEVELDONE and
// resumes when SEQGADA ends; a quit between the two left MAPA's TCANDROP (ELAPSE 220, TICKS 1, enabled by the pick)
// dead after a tas relaunch
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    Env() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({
            "OBJECT=BCANDROP", "BCANDROP:TYPE=BOOL", "BCANDROP:VALUE=FALSE",
            "OBJECT=TCANDROP", "TCANDROP:TYPE=TIMER", "TCANDROP:ENABLED=FALSE", "TCANDROP:ELAPSE=220",
            "TCANDROP:TICKS=1", "TCANDROP:ONTICK={BCANDROP^SET(TRUE);}"}));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    // the pick's TCANDROP^ENABLE(), then 60 passes (1 s)
    bool dropAllowedAfterPick() {
        script::Args none;
        scene.getObject("TCANDROP")->call(ctx, "ENABLE", none);
        for (int i = 0; i < 60; i++) {
            clk.t += 17;
            eng.timers().poll();
        }
        return scene.getObject("BCANDROP")->call(ctx, "GET", none).toBool();
    }
};
}

TEST_CASE("timer newprocess: a game started again has CXTimer enabled, whatever the last one's pause left") {
    const engine::GameProfile* was = engine::swapGame(&engine::gameRikn);
    {
        Env a;
        // CMC_Scene_Runner::pause with no argument: CXTimer::pause, then CXTimer::enable(false)
        a.eng.pauseScene(false);
        CHECK(!engine::TimerList::enabled);
        // the paused game itself: domodal 0x101005b0 returns at once
        CHECK(!a.dropAllowedAfterPick());
    }
    // the same process of the port, a new one of the original
    Env b;
    CHECK(engine::TimerList::enabled);
    CHECK(b.dropAllowedAfterPick());
    engine::swapGame(was);
}
