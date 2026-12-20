// CMC_Timer::set per game (branch timerset): rikn N 0x10098f80 writes the limit +0x58, rikwa W 0x100996a0 the limit and
// 0 into the tick counter +0x54, riwc WC 0x100b54a0 and ric C 0x100acda0 the argument into the tick counter, the limit
// kept (listings read with rea ghidra)
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/container.h"
#include "objects/timer.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using script::Value;

namespace {
struct Run {
    int ticks, limit;
};
Run setOn(const engine::GameProfile& g) {
    const engine::GameProfile* was = engine::swapGame(&g);
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    scene.setEngine(&eng);
    script::Ctx ctx;
    ctx.cont = &scene;
    auto f = std::make_shared<script::CnvFile>(
        script::parseCnvLines({"OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=100", "T:TICKS=9"}));
    eng.initObjects(eng.createObjects(&scene, f));
    auto& t = *dynamic_cast<objects::Timer*>(scene.getObject("T"));
    t.ticks = 3;
    script::Args a{Value::ofInt(5)};
    t.call(ctx, "SET", a);
    Run r{t.ticks, t.tickLimit};
    engine::swapGame(was);
    return r;
}
}

TEST_CASE("timerset: CMC_Timer::set writes the limit in rikn / rikwa, the tick counter in riwc / ric") {
    Run n = setOn(engine::gameRikn);
    CHECK(n.ticks == 3);
    CHECK(n.limit == 5);
    Run w = setOn(engine::gameRikwa);
    CHECK(w.ticks == 0);
    CHECK(w.limit == 5);
    Run wc = setOn(engine::gameRiwc);
    CHECK(wc.ticks == 5);
    CHECK(wc.limit == 9);
    Run c = setOn(engine::ricRow());
    CHECK(c.ticks == 5);
    CHECK(c.limit == 9);
    CHECK_FALSE(engine::gameRikn.timerSetWritesTicks);
    CHECK_FALSE(engine::gameRikwa.timerSetWritesTicks);
}
