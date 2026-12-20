#include <doctest.h>

#include "engine/engine.h"
#include "engine/scene.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

TEST_CASE("deferred goto between scenes") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    auto def = script::parseCnvLines({
        "OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP", "APP:STARTWITH=EP",
        "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=A,B", "EP:STARTWITH=A", "EP:MUSIC=X.WAV",
        "OBJECT=A", "A:TYPE=SCENE",
        "OBJECT=B", "B:TYPE=SCENE", "B:MUSIC=Y.WAV",
    });
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    app->initialize(nullptr);
    auto* ep = app->current;
    REQUIRE(ep);
    CHECK(ep->name() == "EP");
    REQUIRE(ep->current);
    CHECK(ep->current->name() == "A");
    CHECK(ep->current->musicFilename() == "X.WAV");
    script::Ctx ctx;
    ctx.cont = ep->current;
    script::runText("EP^GOTO(\"B\")", ctx);
    CHECK(ep->current->name() == "A");  // nothing happens until the next loop pass
    app->domodal();
    CHECK(ep->current->name() == "B");
    CHECK(ep->current->musicToStart);
    CHECK(script::runText("EP^GETCURRENTSCENE()", ctx).s == "B");
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("rikn boots into START and its __INIT__ jumps to CUTSCENKI") {
    platform::Vfs& v = platform::vfs();
    REQUIRE(v.mount(BLOOMOO_GAME_DIR));
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    auto data = v.read("dane/application.def");
    REQUIRE(data);
    auto def = script::parseCnv(*data);
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    CHECK(app->name() == "GAME");
    REQUIRE(app->subs.size() == 1);
    CHECK(app->subs[0]->subs.size() == 24);
    app->initialize(nullptr);
    auto* ep = app->current;
    REQUIRE(ep);
    CHECK(ep->getLocal("SGSCENENAME"));
    REQUIRE(ep->current);
    CHECK(ep->current->name() == "START");
    CHECK(ep->current->getObject("SGSCENENAME")->value().s == "CUTSCENKI");
    app->domodal();
    CHECK(ep->current->name() == "CUTSCENKI");
    CHECK(ep->current->loaded);
}
#endif

#include "engine/runtime.h"

TEST_CASE("runtime frame follows CWindow::Tick order") {
    engine::ManualClock clk;
    engine::Runtime rt(&clk);
    auto def = script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION"});
    std::string order;
    rt.redraw = [&] { order += "R"; };
    rt.pollInput = [&] { order += "I"; };
    rt.tickAnimations = [&] { order += "A"; };
    rt.tickSounds = [&] { order += "S"; };
    rt.tickCollisions = [&] { order += "C"; };
    rt.timers().add(&order, 0, [&] { order += "T"; });
    // no app loaded: frame refuses to run
    CHECK(!rt.frame());
    CHECK(order.empty());
}
