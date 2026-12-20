// the scene group of ric's port (RiC-Patched/PIKLIB8.dll): each
// ported function under a ric row (riwc's with the scene group's fields applied: the whole ric row is made at
// integration), and the other games' paths unchanged
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_coll_ric.h"
#include "engine/game_scene_ric.h"
#include "engine/game_riwc.h"
#include "engine/scene.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/object.h"
#include "objects/vgo.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/methodids.h"
#include "script/xstring.h"

#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;
using objects::Container;
using objects::Object;
using script::Value;

namespace {
const engine::GameProfile& ricRow() {
    static const engine::GameProfile g = [] {
        engine::GameProfile p = engine::gameRiwc;
        p.key = "ric";
        engine::applyRicScene(p);
        return p;
    }();
    return g;
}

struct RicScope {
    const engine::GameProfile* was;
    RicScope() : was(engine::swapGame(&ricRow())) {}
    ~RicScope() { engine::swapGame(was); }
};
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
};

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool strictStops(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return !(WIFEXITED(st) && WEXITSTATUS(st) == 0);
}

const std::vector<std::string> kApp = {
    "OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP", "APP:STARTWITH=EP",
    "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=A", "EP:STARTWITH=A", "OBJECT=A", "A:TYPE=SCENE"};
}

TEST_CASE("ric CMC_Scene::getBehavioursList 0x10093c90: six names, the application has the scene's list") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION", "OBJECT=A", "A:TYPE=SCENE"});
    {
        RicScope r;
        engine::Scene s(eng, def.find("A"));
        auto names = s.signalNames();
        CHECK(names == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONDOMODAL", "ONRESTART", "ONMUSICLOOPED"});
        engine::Application app(eng, def.find("APP"), "APP");
        CHECK(app.signalNames() == names);
    }
    // rikn: eight, the application one more (ONUPGRADE); riwc: nine, the application the scene's
    engine::Scene s(eng, def.find("A"));
    CHECK(s.signalNames().size() == 8);
    engine::Application app(eng, def.find("APP"), "APP");
    CHECK(app.signalNames().size() == 9);
    RiwcScope w;
    engine::Scene s2(eng, def.find("A"));
    CHECK(s2.signalNames().size() == 9);
}

TEST_CASE("ric CMC_Object::onSignal 0x100846f0: the pair's behaviour called with no null test") {
    const std::vector<std::string> lines = {"OBJECT=V", "V:TYPE=STRING"};
    {
        RicScope r;
        Env e(lines);
        // ADDBEHAVIOUR with a name that is no object: the pair holds null
        e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$A\",\"NONE\")");
        Object* v = e.scene.getObject("V");
        CHECK(v->onSignal("ONSIGNAL^A"));
        CHECK(strictStops([&] { v->onSignal("ONSIGNAL^A"); }));
        CHECK_FALSE(v->onSignal("ONSIGNAL^B"));
    }
    // riwc 0x1008c3b0 skips the null behaviour: true, no crash
    RiwcScope w;
    Env e(lines);
    e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$A\",\"NONE\")");
    Object* v = e.scene.getObject("V");
    CHECK(v->onSignal("ONSIGNAL^A"));
    CHECK_FALSE(strictStops([&] { v->onSignal("ONSIGNAL^A"); }));
}

TEST_CASE("ric CMC_RunnerFactory::getRunner 0x100926a0: no JOYSTICK or MOVIE runner") {
    {
        RicScope r;
        CHECK_FALSE(objects::factoryRunner(0x7e7));
        CHECK_FALSE(objects::factoryRunner(0x7e8));
        CHECK_FALSE(objects::factoryRunner(0x7ea));
        CHECK(objects::factoryRunner(0x7e6));
        CHECK(objects::factoryRunner(0xbb9));
    }
    CHECK(objects::factoryRunner(0x7e7));
    CHECK(objects::factoryRunner(0x7e8));
    RiwcScope w;
    CHECK(objects::factoryRunner(0x7e7));
    CHECK_FALSE(objects::factoryRunner(0x7ea));
}

TEST_CASE("ric CMC_Scene::monitorCollisions 0x10095bc0: the monitored flag is 1 whatever the alpha choice") {
    Env e({});
    {
        RicScope r;
        objects::VirtualGfx v(&e.scene, nullptr);
        v.sceneMonitorCollisions(false);
        CHECK(v.collisions);
        e.eng.collisions().removeNotifier(&v);
        e.eng.collisions().removeMonitoredObject(&v);
    }
    objects::VirtualGfx v(&e.scene, nullptr);
    v.sceneMonitorCollisions(false);
    CHECK_FALSE(v.collisions);
    e.eng.collisions().removeNotifier(&v);
    e.eng.collisions().removeMonitoredObject(&v);
}

TEST_CASE("ric CMC_Application::initialize 0x1003f010 / CMC_Episode::initialize 0x10069100: NETSERVER only, no RANDOM") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines(kApp);
    {
        RicScope r;
        auto app = engine::loadApplication(eng, def);
        REQUIRE(app);
        CHECK(app->initialize(nullptr));
        CHECK(app->getLocal("NETSERVER") != nullptr);
        CHECK(app->getLocal("NETCLIENT") == nullptr);
        CHECK(app->getLocal("RANDOM") == nullptr);
        REQUIRE(app->subs.size() == 1);
        engine::SceneBase* ep = app->subs[0];
        CHECK(app->current == ep);
        CHECK(ep->getLocal("RANDOM") == nullptr);
        CHECK(ep->current == ep->subs[0]);
        // the scene's own initialize is riwc's: RANDOM, SYSTEM, CNVLOADER
        CHECK(ep->subs[0]->getLocal("RANDOM") != nullptr);
    }
    // riwc: RANDOM, NETSERVER and NETCLIENT on the application, RANDOM on the episode
    RiwcScope w;
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    CHECK(app->initialize(nullptr));
    CHECK(app->getLocal("NETCLIENT") != nullptr);
    CHECK(app->getLocal("RANDOM") != nullptr);
    CHECK(app->subs[0]->getLocal("RANDOM") != nullptr);
}

TEST_CASE("ric CMC_Episode::initialize 0x10069100: no start scene, current 0 and false") {
    RicScope r;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP", "APP:STARTWITH=EP",
                                      "OBJECT=EP", "EP:TYPE=EPISODE"});
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    REQUIRE(app->subs.size() == 1);
    CHECK_FALSE(app->subs[0]->initialize(nullptr));
    CHECK(app->subs[0]->current == nullptr);
}

TEST_CASE("ric CMC_Application_Runner::runEnv 0x100409d0: a missing scene is getObject through null") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines(kApp);
    {
        RicScope r;
        auto app = engine::loadApplication(eng, def);
        REQUIRE(app);
        script::Ctx ctx;
        ctx.cont = app.get();
        CHECK(strictStops([&] { script::runText("APP^RUNENV(\"NOPE\",\"B\")", ctx); }));
        CHECK_FALSE(strictStops([&] { script::runText("APP^RUNENV(\"A\",\"B\")", ctx); }));
    }
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    script::Ctx ctx;
    ctx.cont = app.get();
    CHECK_FALSE(strictStops([&] { script::runText("APP^RUNENV(\"NOPE\",\"B\")", ctx); }));
}

TEST_CASE("ric prepareMthHashSet tables: the names ric's runners lack") {
    CHECK(engine::runnerLacksRic(objects::TScene, "RESUMESEQONLY"));
    CHECK_FALSE(engine::runnerLacksRic(objects::TScene, "RESUMEONLY"));
    CHECK(engine::runnerLacksRic(objects::TInteger, "REMOVEALLBEHAVIOURS"));
    CHECK(engine::runnerLacksRic(objects::TScene, "OVERIDESIGNALS"));
    CHECK_FALSE(engine::runnerLacksRic(objects::TInteger, "REMOVEBEHAVIOUR"));
    CHECK(engine::runnerLacksRic(objects::TApplication, "EXISTSENV"));
    CHECK(engine::runnerLacksRic(objects::TApplication, "RELOAD"));
    CHECK_FALSE(engine::runnerLacksRic(objects::TApplication, "RUNENV"));
    // VARIABLE's names are the coll group's table (game_coll_ric.cpp), which ric's row asks too (game_ric.cpp)
    CHECK_FALSE(engine::runnerLacksRic(objects::TString, "LOWER"));
    CHECK(engine::runnerLacksRicColl(objects::TString, "LOWER"));
    CHECK(engine::gameRic.runnerLacks(objects::TString, "LOWER"));
    CHECK_FALSE(engine::gameRic.runnerLacks(objects::TString, "UPPER"));
    CHECK(engine::gameRic.runnerLacks(objects::TAnimo, "ROTATERZ"));
    CHECK_FALSE(engine::gameRic.runnerLacks(objects::TImage, "ROTATERZ"));
    CHECK(engine::gameRic.runnerLacks(objects::TNetServer, "SENDTEXT"));
    CHECK_FALSE(engine::gameRic.runnerLacks(objects::TNetServer, "SENDCMD"));
    // a lacking name is null on a ric object, the shared method elsewhere
    {
        struct Swap {
            const engine::GameProfile* was = engine::swapGame(&engine::gameRic);
            ~Swap() { engine::swapGame(was); }
        } swap;
        Env e({"OBJECT=V", "V:TYPE=STRING", "V:VALUE=Ab"});
        e.run("V^LOWER()");
        CHECK(e.scene.getObject("V")->value().s == "Ab");
    }
    Env e({"OBJECT=V", "V:TYPE=STRING", "V:VALUE=Ab"});
    e.run("V^LOWER()");
    CHECK(e.scene.getObject("V")->value().s == "ab");
}

TEST_CASE("ric CXString::toString(double) 0x100d4cd0 and FindLast(char) 0x100d34d0: riwc's, shared") {
    {
        RicScope r;
        CHECK(script::doubleToString(-0.5) == "0.-50000");
        CHECK(script::doubleToString(2.5) == "2.50000");
    }
    CHECK(script::doubleToString(-0.5) == "-0.50000");
    CHECK(script::findLastNoStart("a|b|c", '|') == 3);
    CHECK(script::findLastNoStart("abc", '|') == -1);
}

TEST_CASE("ric's scene group fields: what the profile says") {
    const engine::GameProfile& g = ricRow();
    CHECK(g.sceneCtor == nullptr);
    CHECK(g.afterGoto == nullptr);
    CHECK(g.parserAfterElement == nullptr);
    CHECK(g.parserNoDemoRename);
    CHECK(g.noSubSceneDone);
    CHECK(g.noSceneStats);
    CHECK(g.applicationEpisodesOnly);
    CHECK(g.derefFactoryOnly);
    CHECK(g.graphicsNameNoCanvasNoParent);
    CHECK(g.behaviourPairs == &engine::behaviourPairsRiwc);
    CHECK(g.literalIsNumber == engine::literalIsNumberRiwc);
    CHECK(g.sceneAfterCnv == engine::sceneAfterCnvRiwc);
    CHECK(g.episodeParsed == engine::episodeParsedRiwc);
    // the other rows keep the new fields off
    for (const engine::GameProfile* o : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc}) {
        CHECK(o->sceneSignals == nullptr);
        CHECK_FALSE(o->signalNullBehaviourCalls);
        CHECK_FALSE(o->factoryNoJoystickMovie);
        CHECK_FALSE(o->monitorFlagAlwaysSet);
        CHECK_FALSE(o->runEnvNoSceneCheck);
    }
}
