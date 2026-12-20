// the scene group of riu's port (RiU-piklib71/PIKLIB71.dll): the line
// interpreter under a riu row (riwc's with the scene group's fields applied: the whole riu row is made at
// integration), and the other games' paths unchanged
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/game_scene_riu.h"
#include "objects/behaviour.h"
#include "objects/condition.h"
#include "objects/container.h"
#include "objects/object.h"
#include "objects/variable.h"
#include "engine/scene.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/interp_riu_risp.h"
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
const engine::GameProfile& riuRow() {
    static const engine::GameProfile g = [] {
        engine::GameProfile p = engine::gameRiwc;
        p.key = "riu";
        engine::applyRiuScene(p);
        return p;
    }();
    return g;
}

struct RiuScope {
    const engine::GameProfile* was;
    RiuScope() : was(engine::swapGame(&riuRow())) {}
    ~RiuScope() { engine::swapGame(was); }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    objects::Behaviour* beh(const std::string& n) { return dynamic_cast<objects::Behaviour*>(scene.getObject(n)); }
    Value val(const std::string& n) { return scene.getObject(n)->value(); }
};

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
}

TEST_CASE("riu CStringTokenizer on ';' 0x10096160: no paren count, spaces kept, empty tokens skipped") {
    auto l = script::codeLinesRiu("A^B(1;2); C^D( \"x y\" );;E^F()");
    CHECK(l == std::vector<std::string>{"A^B(1", "2)", " C^D( \"x y\" )", "E^F()"});
}

TEST_CASE("riu CMC_Behaviour::fillParams 0x1003d330: one replace pass per parameter, in order") {
    CHECK(script::fillParamsRiu("X^SET($1);Y^SET($10)", {"A"}) == "X^SET(A);Y^SET(A0)");
    // the first parameter's text is filled before $2 is replaced
    CHECK(script::fillParamsRiu("$1", {"$2", "B"}) == "B");
    CHECK(script::fillParamsRiu("$3$0", {"A"}) == "$3$0");
    CHECK(script::replaceRiu("aaa", "aa", "b") == "ba");
}

TEST_CASE("riu CMC_Variable::resolve 0x100775a0") {
    CHECK(script::resolveRiu("TRUE").type == script::VType::Bool);
    CHECK(script::resolveRiu("\"A B\"").s == "A B");
    CHECK(script::resolveRiu("-5").i == -5);
    CHECK(script::resolveRiu("1.5").type == script::VType::Dbl);
    CHECK(script::resolveRiu("").type == script::VType::Str);
    // an unquoted word is null: resolveParameters leaves it out
    CHECK(script::resolveRiu("ABC").isNull());
}

TEST_CASE("riu runLine 0x1003e6d0: spaces in a string kept, a missing ')' read, THIS, @IF") {
    RiuScope r;
    Env e({"OBJECT=V", "V:TYPE=STRING", "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0", "OBJECT=B", "B:TYPE=BEHAVIOUR",
           "B:CODE={V^SET( \"A B\" );I^ADD(2;I^ADD([I*10]);}", "OBJECT=T", "T:TYPE=BEHAVIOUR", "T:CODE={I^SET(7);}",
           "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={@IF(\"I\", \"_\", \"7\", \"T\", \"B\");}"});
    e.beh("B")->run(nullptr, nullptr, false);
    CHECK(e.val("V").s == "A B");
    // "I^ADD(2" adds 2, then [I*10] reads I as 2
    CHECK(e.val("I").i == 22);
    e.beh("C")->run(nullptr, nullptr, false);
    // I is not 7: the else behaviour B runs again (22 + 2 + 240)
    CHECK(e.val("I").i == 264);
}

TEST_CASE("riu CMC_Behaviour_Runner::run 0x100402b0: a BREAK stops only the behaviour it is in, __RETURN__ answers") {
    RiuScope r;
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0", "OBJECT=K", "K:TYPE=CONDITION", "K:OPERAND1=I",
           "K:OPERATOR=EQUAL", "K:OPERAND2=0", "OBJECT=IN", "IN:TYPE=BEHAVIOUR",
           "IN:CODE={K^BREAK(TRUE);I^ADD(100);}", "OBJECT=OUT", "OUT:TYPE=BEHAVIOUR",
           "OUT:CODE={IN^RUN();I^ADD(1);@RETURN(I);}", "OBJECT=R", "R:TYPE=INTEGER"});
    e.beh("OUT")->run(nullptr, nullptr, false);
    CHECK(e.val("I").i == 1);
    Object* ret = e.scene.getObject("__RETURN__");
    REQUIRE(ret);
    CHECK(ret->value().i == 1);
}

TEST_CASE("riu RUN's getParams 0x10040090: a variable's name stays, anything else is quoted") {
    RiuScope r;
    Env e({"OBJECT=S", "S:TYPE=STRING", "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=5", "OBJECT=P", "P:TYPE=BEHAVIOUR",
           "P:CODE={S^SET($1);}", "OBJECT=Q", "Q:TYPE=BEHAVIOUR", "Q:CODE={P^RUN(\"I\");}", "OBJECT=W",
           "W:TYPE=BEHAVIOUR", "W:CODE={P^RUN(\"NOTHING\");}"});
    e.beh("Q")->run(nullptr, nullptr, false);
    // $1 is I itself: S takes its value
    CHECK(e.val("S").toStr() == "5");
    e.beh("W")->run(nullptr, nullptr, false);
    CHECK(e.val("S").s == "NOTHING");
}

TEST_CASE("riu CMC_BasicCondition 0x1003c9f0: ONRUNTIMESUCCESS kept and fired by CHECK") {
    RiuScope r;
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=3", "OBJECT=OK", "OK:TYPE=BEHAVIOUR", "OK:CODE={I^SET(9);}",
           "OBJECT=K", "K:TYPE=CONDITION", "K:OPERAND1=I", "K:OPERATOR=GREATER", "K:OPERAND2=2",
           "K:ONRUNTIMESUCCESS=OK", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={K^CHECK(TRUE);}"});
    e.beh("B")->run(nullptr, nullptr, false);
    CHECK(e.val("I").i == 9);
}

TEST_CASE("riu lacks: BEHAVIOUR has no BREAK / ENABLE, CONDITION no ONE_BREAK") {
    CHECK(engine::runnerLacksRiuScene(objects::TBehaviour, "BREAK"));
    CHECK(engine::runnerLacksRiuScene(objects::TCondition, "ONE_BREAK"));
    CHECK(engine::runnerLacksRiuScene(objects::TAnimo, "RESETCLONES"));
    CHECK_FALSE(engine::runnerLacksRiuScene(objects::TBehaviour, "RUNLOOPED"));
}

TEST_CASE("riu runLine: a line without '(' is Left(-1)") {
    RiuScope r;
    Env e({"OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={NOPAREN}"});
    CHECK(strictStops([&] { e.beh("B")->run(nullptr, nullptr, false); }));
}

TEST_CASE("riu CMElementsLoader::load 0x1007ec30: a space separates tokens, the value's words joined by one") {
    {
        RiuScope r;
        auto f = script::parseCnvLines({"OBJECT=V", "V :TYPE=STRING", "V:VALUE=A  B:C=D"});
        REQUIRE(f.find("V"));
        CHECK(f.find("V")->get("TYPE") == "STRING");
        CHECK(f.find("V")->get("VALUE") == "A B C D");
    }
    auto f = script::parseCnvLines({"OBJECT=V", "V:VALUE=A  B"});
    CHECK(f.find("V")->get("VALUE") == "A  B");
}

TEST_CASE("riu CXString::toString(double) 0x100952b0: two decimals, no leading 0.") {
    RiuScope r;
    CHECK(script::doubleToStringRiu(1.5) == "1.50");
    CHECK(script::doubleToStringRiu(-2.25) == "-2.25");
    CHECK(script::doubleToStringRiu(0.5) == "50");
    CHECK(script::doubleToStringRiu(0.0) == "00");
    CHECK(script::doubleToStringRiu(123.456) == "123.46");
}

TEST_CASE("riu CMC_Scene::getObject 0x100644c0: no \"_0\" step") {
    {
        RiuScope r;
        Env e({"OBJECT=A", "A:TYPE=STRING"});
        CHECK(e.scene.getObject("A_0") == nullptr);
        CHECK(script::sceneGetObjectRiu(&e.scene, "A") == e.scene.getObject("A"));
    }
    Env e({"OBJECT=A", "A:TYPE=STRING"});
    CHECK(e.scene.getObject("A_0") == e.scene.getObject("A"));
}

TEST_CASE("riu CHashtable 0x10027380 / 0x100273e0 / 0x10027450: linear probing, a removed slot ends the search") {
    RiuScope r;
    // "AB" and "BA" have the same sum: BA takes the next slot
    auto a = std::make_unique<Object>(nullptr, "AB", 0);
    auto b = std::make_unique<Object>(nullptr, "BA", 0);
    auto a2 = std::make_unique<Object>(nullptr, "AB", 0);
    Container c{nullptr, "S", objects::TScene};
    c.addObject(a.get(), false);
    c.addObject(b.get(), false);
    // a second AB is put as well (no look for the old one), the first stays the answer
    c.addObject(a2.get(), false);
    CHECK(c.getLocal("AB") == a.get());
    CHECK(c.getLocal("BA") == b.get());
    c.removeObject(a.get());
    // AB's slot is empty now: neither BA nor the second AB past it is found
    CHECK(c.getLocal("BA") == nullptr);
    CHECK(c.getLocal("AB") == nullptr);
    c.dropEntries();
}

TEST_CASE("riu split: the other games keep the entry model") {
    // riwc strips the spaces of a line (getCodeLines) and counts parens
    Env e({"OBJECT=V", "V:TYPE=STRING", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={V^SET(\"A B\");}"});
    e.beh("B")->run(nullptr, nullptr, false);
    CHECK(e.val("V").s == "AB");
    CHECK_FALSE(engine::game().lineInterp);
}

// wave 2: PIKLIB71's name tables (engine/scene_riu_risp.cpp)
namespace {
const std::vector<std::string> kRiuApp = {
    "OBJECT=UFO", "UFO:TYPE=APPLICATION", "UFO:EPISODES=EP", "UFO:STARTWITH=EP",
    "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=S1,S2", "EP:STARTWITH=S1",
    "OBJECT=S1", "S1:TYPE=SCENE", "OBJECT=S2", "S2:TYPE=SCENE"};
}

TEST_CASE("riu CMC_Scene::initialize 0x10064710 / unload 0x10064d90: the scene's table is made and emptied by them") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines(kRiuApp);
    RiuScope r;
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    REQUIRE(app->subs.size() == 1);
    engine::SceneBase* ep = app->subs[0];
    REQUIRE(ep->subs.size() == 2);
    engine::SceneBase* s1 = ep->subs[0];
    engine::SceneBase* s2 = ep->subs[1];
    // the ctors put nothing: no scene in the episode's or the application's table, none in its own
    CHECK(app->getLocal("UFO") == nullptr);
    CHECK(app->getLocal("EP") == nullptr);
    CHECK(ep->getLocal("S1") == nullptr);
    CHECK(s1->getLocal("S1") == nullptr);
    CHECK(s1->parent() == ep);
    CHECK(ep->parent() == app.get());
    CHECK(app->initialize(nullptr));
    // the application: NETSERVER and NETCLIENT, nothing of the later dlls' RANDOM / SYSTEM / CNVLOADER
    CHECK(app->getLocal("NETSERVER") != nullptr);
    CHECK(app->getLocal("NETCLIENT") != nullptr);
    CHECK(app->getLocal("RANDOM") == nullptr);
    // the episode's initialize puts the application
    CHECK(ep->getLocal("UFO") == app.get());
    CHECK(ep->getLocal("S1") == nullptr);
    CHECK(ep->current == s1);
    // the scene's: RANDOM, SYSTEM, CNVLOADER, itself, the episode and the application
    for (const char* n : {"RANDOM", "SYSTEM", "CNVLOADER"}) CHECK(s1->getLocal(n) != nullptr);
    CHECK(s1->getLocal("S1") == s1);
    CHECK(s1->getLocal("EP") == ep);
    CHECK(s1->getLocal("UFO") == app.get());
    CHECK(s1->getLocal("S2") == nullptr);
    CHECK(s1->scene3c == s1);
    CHECK(ep->scene3c == s1);
    CHECK(app->scene3c == s1);
    // GOTO S2: S1's unload empties its table, S2's initialize fills its own
    script::Ctx ctx;
    ctx.cont = s1;
    script::runText("EP^GOTO(\"S2\")", ctx);
    CHECK(ep->pending == s2);
    ep->domodal();
    CHECK(ep->current == s2);
    CHECK(s1->getLocal("RANDOM") == nullptr);
    CHECK(s1->getLocal("S1") == nullptr);
    CHECK(s1->objects().empty());
    CHECK(s2->getLocal("S2") == s2);
    CHECK(s2->getLocal("UFO") == app.get());
}

TEST_CASE("riu CMC_Episode::next 0x1004bd20: getId 0x10066f50 is 0 for no current scene") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines(kRiuApp);
    RiuScope r;
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    engine::SceneBase* ep = app->subs[0];
    // the episode is in no table of its own: the runner is called on it directly
    script::Ctx ctx;
    ctx.cont = ep;
    script::Args none;
    ep->call(ctx, "NEXT", none);
    CHECK(ep->pending == ep->subs[1]);
}

TEST_CASE("riu CMC_Scene_Runner::runClones 0x10068610: a behaviour name that finds nothing is a call through null") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines(kRiuApp);
    RiuScope r;
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    REQUIRE(app->initialize(nullptr));
    engine::SceneBase* s1 = app->subs[0]->subs[0];
    auto v = std::make_unique<objects::Variable>(s1, "V", script::VType::Int);
    s1->adopt(std::move(v));
    script::Ctx ctx;
    ctx.cont = s1;
    s1->getObject("V")->cloneCount = 2;
    CHECK(strictStops([&] { script::runText("S1^RUNCLONES(\"V\", -1, -1, \"NOBEH\")", ctx); }));
    // no clones: the loop does not run, nothing is called
    s1->getObject("V")->cloneCount = 0;
    CHECK_FALSE(strictStops([&] { script::runText("S1^RUNCLONES(\"V\", -1, -1, \"NOBEH\")", ctx); }));
}

TEST_CASE("riu CMC_Expression(scene, element) 0x1004c780 / calculate 0x1004d330: OPERATOR names only, operands resolved") {
    RiuScope r;
    Env e({"OBJECT=A", "A:TYPE=INTEGER", "A:VALUE=5", "OBJECT=B", "B:TYPE=INTEGER", "B:VALUE=3",
           "OBJECT=E", "E:TYPE=EXPRESSION", "E:OPERAND1=A", "E:OPERATOR=SUB", "E:OPERAND2=B",
           "OBJECT=F", "F:TYPE=EXPRESSION", "F:OPERAND1=A", "F:OPERATOR=-", "F:OPERAND2=B"});
    CHECK(e.val("E").toInt() == 2);
    // "-" is none of ADD SUB MUL DIV MOD: +0x5c stays 1, ADD
    CHECK(e.val("F").toInt() == 8);
    // the operands are read again at each calculate
    dynamic_cast<objects::Variable*>(e.scene.getObject("B"))->setRaw(Value::ofInt(1));
    CHECK(e.val("E").toInt() == 4);
}

TEST_CASE("riu CMC_Scene::resolve 0x10065600: RAND, CNVLOADER, STRUCT and DIALOG make nothing, PATH and GROUP do") {
    RiuScope r;
    Env e({"OBJECT=R", "R:TYPE=RAND", "OBJECT=L", "L:TYPE=CNVLOADER", "OBJECT=ST", "ST:TYPE=STRUCT",
           "OBJECT=D", "D:TYPE=DIALOG", "OBJECT=G", "G:TYPE=GROUP", "OBJECT=I", "I:TYPE=INTEGER"});
    CHECK(e.scene.getObject("R") == nullptr);
    CHECK(e.scene.getObject("L") == nullptr);
    CHECK(e.scene.getObject("ST") == nullptr);
    CHECK(e.scene.getObject("D") == nullptr);
    CHECK(e.scene.getObject("G") != nullptr);
    CHECK(e.scene.getObject("I") != nullptr);
}
