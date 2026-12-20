// risp-scene2a (RiSP-piklib61/PIKLib61.dll): CMC_Scene initialize
// / unload / domodal / restart / find, CMC_Episode, CMC_Application, the unflagged CMC_Object signals,
// initializeBehaviours' {} behaviour, the condition's operators and getGraphicsObject, under risp's row; the other
// games' paths unchanged
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/scene.h"
#include "objects/behaviour.h"
#include "objects/condition.h"
#include "objects/container.h"
#include "objects/object.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;
using objects::Object;
using script::Value;

namespace {
struct RispScope {
    const engine::GameProfile* was;
    RispScope() : was(engine::swapGame(&engine::rispRow())) {}
    ~RispScope() { engine::swapGame(was); }
};

const std::vector<std::string> kApp = {
    "OBJECT=PIRACI", "PIRACI:TYPE=APPLICATION", "PIRACI:EPISODES=EP", "PIRACI:STARTWITH=EP",
    "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=S1,S2", "EP:STARTWITH=S1",
    "OBJECT=S1", "S1:TYPE=SCENE", "OBJECT=S2", "S2:TYPE=SCENE"};

struct Game {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    std::unique_ptr<engine::Application> app;
    engine::SceneBase* ep = nullptr;
    engine::SceneBase* s1 = nullptr;
    engine::SceneBase* s2 = nullptr;
    Game() {
        auto def = script::parseCnvLines(kApp);
        app = engine::loadApplication(eng, def);
        REQUIRE(app);
        ep = app->subs[0];
        s1 = ep->subs[0];
        s2 = ep->subs[1];
    }
    void cnv(engine::SceneBase* s, const std::vector<std::string>& lines) {
        eng.putPreparsed(s->cnvPath(), std::make_shared<script::CnvFile>(script::parseCnvLines(lines)));
    }
    int64_t val(engine::SceneBase* s, const std::string& n) { return s->getObject(n)->value().toInt(); }
};
}

TEST_CASE("risp CMC_Scene::initialize 0x10038d70: RANDOM, SYSTEM, CNVLOADER, itself and its parents, then the cnv; "
          "onInit gives every object of the vector onInit, the scene's own onInit once more") {
    RispScope r;
    Game g;
    // the scene's ONINIT counts: once from onInit (the scene is in its own vector), once from initialize's
    // onSignal("onInit"). A's handler is a {} behaviour (beh_A_ONINIT) made by initializeBehaviours
    g.cnv(g.s1, {"OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0", "OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=0",
                 "A:ONINIT={N^INC();}", "OBJECT=C", "C:TYPE=INTEGER", "C:VALUE=0"});
    REQUIRE(g.app->initialize(nullptr));
    CHECK(g.ep->current == g.s1);
    for (const char* n : {"RANDOM", "SYSTEM", "CNVLOADER", "S1", "EP", "PIRACI", "N", "A", "BEH_A_ONINIT"})
        CHECK_MESSAGE(g.s1->getLocal(n) != nullptr, n);
    // A's onInit ran its behaviour once: the {} behaviour got no init of its own when it was made
    CHECK(g.val(g.s1, "N") == 1);
    // the vector's order: RANDOM, SYSTEM, CNVLOADER, the scene, the episode, the application, then the cnv's
    auto objs = g.s1->objects();
    REQUIRE(objs.size() >= 6);
    CHECK(objs[3] == g.s1);
    CHECK(objs[4] == g.ep);
    CHECK(objs[5] == g.app.get());
}

TEST_CASE("risp CMC_Scene::unload 0x10039170 through _goto 0x1003ac00: the table emptied, the objects deleted") {
    RispScope r;
    Game g;
    g.cnv(g.s1, {"OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=3"});
    REQUIRE(g.app->initialize(nullptr));
    REQUIRE(g.s1->getLocal("N") != nullptr);
    script::Ctx ctx;
    ctx.cont = g.s1;
    // EP^GOTO: CMC_Scene::find 0x1003aac0 compares with equalsIgnoreCase
    script::runText("EP^GOTO(\"s2\")", ctx);
    CHECK(g.ep->pending == g.s2);
    g.ep->domodal();
    CHECK(g.ep->current == g.s2);
    CHECK(g.s1->getLocal("N") == nullptr);
    CHECK(g.s1->getLocal("RANDOM") == nullptr);
    CHECK(g.s1->objects().empty());
    CHECK(g.s2->getLocal("S2") == g.s2);
    // the episode kept the name of the scene it left
    CHECK(static_cast<engine::Episode*>(g.ep)->latestScene == "S1");
}

TEST_CASE("risp CMC_Scene::restart 0x100392c0: CXVector::at(0), null for none; no flag") {
    RispScope r;
    Game g;
    g.s1->restart();
    CHECK(g.s1->pending == nullptr);
    g.ep->restart();
    CHECK(g.ep->pending == g.s1);
}

TEST_CASE("risp CMC_Condition 0x1002ee20: INSTANCEOF is no operator (1, equal); the other games keep 7") {
    script::CnvFile f = script::parseCnvLines({"OBJECT=C", "C:TYPE=CONDITION", "C:OPERAND1=A", "C:OPERATOR=INSTANCEOF",
                                               "C:OPERAND2=B"});
    {
        RispScope r;
        Container sc{nullptr, "S", objects::TScene};
        objects::Condition c(&sc, f.find("C"));
        CHECK(c.opCode == 1);
    }
    Container sc{nullptr, "S", objects::TScene};
    objects::Condition c(&sc, f.find("C"));
    CHECK(c.opCode == 7);
}

TEST_CASE("risp CMC_Object::init 0x10036ed0 / done 0x10036f00: onInit / onDone with no flag") {
    RispScope r;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container sc{nullptr, "S", objects::TScene};
    sc.setEngine(&eng);
    auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(
        {"OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0", "OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=0", "A:ONDONE={N^INC();}"}));
    auto made = eng.createObjects(&sc, f);
    Object* a = sc.getObject("A");
    REQUIRE(a);
    a->done();
    a->done();
    CHECK(sc.getObject("N")->value().toInt() == 2);
}
