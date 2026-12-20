// the scene group of risp's port (RiSP-piklib61/PIKLib61.dll): the
// cnv loader's upper-casing, the line interpreter with no BREAK and no @ lines, the runners' name chains and
// CMC_Runner::run, under risp's row; the other games' paths unchanged
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/object.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/interp_risp.h"
#include "script/interp_riu_risp.h"

#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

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
    void run(const std::string& n) { beh(n)->run(nullptr, nullptr, false); }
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

TEST_CASE("risp CMElementsLoader::load 0x100426b0: every token upper-cased, the value's words joined, no DEF") {
    {
        RispScope r;
        auto f = script::parseCnvLines({"object=varX", "varX:type=INTEGER", "varX:onInit={saverozdzial6^set(\"LawaA\");}",
                                        "DEF?A(B=C)"});
        REQUIRE(f.find("VARX"));
        CHECK(f.find("VARX")->get("TYPE") == "INTEGER");
        CHECK(f.find("VARX")->get("ONINIT") == "{SAVEROZDZIAL6^SET(\"LAWAA\");}");
        // cp1250 lower letters go up as CXString::Upper 0x10053f50 takes them
        auto g = script::parseCnvLines({"object=a", "a:value=\xb3\xb9\xf3"});
        CHECK(g.find("A")->get("VALUE") == "\xa3\xa5\xd3");
        // DEF?A is looked up as an element: none, the line ends
        CHECK(f.find("A") == nullptr);
    }
    // the other games keep the case
    auto f = script::parseCnvLines({"OBJECT=x", "x:TYPE=INTEGER"});
    CHECK(f.find("x"));
}

TEST_CASE("risp CXString::equalsIgnoreCase 0x10054f80 and CMC_Variable::resolve 0x10040810") {
    CHECK(script::equalsIgnoreCaseRisp("setPosition", "SETPOSITION"));
    CHECK_FALSE(script::equalsIgnoreCaseRisp("set", "SETX"));
    CHECK(script::resolveRisp("true").type == script::VType::Bool);
    CHECK(script::resolveRisp("False").b == 0);
    CHECK(script::resolveRisp("\"A B\"").s == "A B");
    CHECK(script::resolveRisp("\"A").s == "A");
    CHECK(script::resolveRisp("-5").i == -5);
    CHECK(script::resolveRisp("2.5").type == script::VType::Dbl);
    CHECK(script::resolveRisp("").type == script::VType::Str);
    CHECK(script::resolveRisp("ABC").isNull());
}

TEST_CASE("risp runner chains: names in any case, a name no chain has goes to CMC_Runner::run and does nothing") {
    RispScope r;
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=1", "OBJECT=B", "B:TYPE=BEHAVIOUR",
           "B:CODE={I^add(2);I^RESETCLONES();I^GETCLONEINDEX();I^Inc();}"});
    // the loader upper-cases the code; equalsIgnoreCase takes "add" too
    e.run("B");
    CHECK(e.val("I").i == 4);
    // a name outside the chain: CMC_Runner::run, no send / addToGroup / addToArray: null
    script::Args none;
    script::Ctx ctx;
    ctx.cont = &e.scene;
    CHECK(objects::runMethod(*e.scene.getObject("I"), ctx, "getCloneIndex", none).isNull());
    CHECK(script::runnerNamesRisp(objects::TAnimo)->size() == 37);
    CHECK(script::runnerNamesRisp(objects::TEditBox)->empty());
    CHECK(script::runnerNamesRisp(objects::TMusic) == nullptr);
}

TEST_CASE("risp CMC_Behaviour::run 0x1002ab70: no BREAK, no @ lines; every line runs") {
    RispScope r;
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0", "OBJECT=K", "K:TYPE=CONDITION", "K:OPERAND1=I",
           "K:OPERATOR=EQUAL", "K:OPERAND2=0", "OBJECT=B", "B:TYPE=BEHAVIOUR",
           "B:CODE={K^BREAK(TRUE);@BREAK();@IF(\"I\",\"_\",\"0\",\"X\",\"Y\");I^ADD(100);}"});
    e.run("B");
    CHECK(e.val("I").i == 100);
}

TEST_CASE("risp runLine 0x1002ac90: an unknown object runs nothing, its arguments are not resolved") {
    RispScope r;
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0", "OBJECT=B", "B:TYPE=BEHAVIOUR",
           "B:CODE={NOBODY^PLAY(I^ADD(5));APPLICATION^EXIT();I^ADD(1);}"});
    e.run("B");
    CHECK(e.val("I").i == 1);
}

TEST_CASE("risp resolveParameter 0x1002b4d0: a '^' in a quoted text runs it as a line; THIS any case") {
    RispScope r;
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0", "OBJECT=S", "S:TYPE=STRING", "OBJECT=T", "T:TYPE=BEHAVIOUR",
           "T:CODE={this^ADD(4);}"});
    // the text is a line: its object is "\"I", none, so the parameter is null, not the string
    CHECK(script::resolveParameterRisp(&e.scene, "\"I^ADD(3)\"").isNull());
    CHECK(e.val("I").i == 0);
    CHECK(script::resolveParameterRisp(&e.scene, " \"A\" ").s == "A");
    // a name in any case finds the upper-cased object
    CHECK(script::resolveParameterRisp(&e.scene, "s").var == e.scene.getObject("S"));
    e.beh("T")->run(e.scene.getObject("I"), nullptr, false);
    CHECK(e.val("I").i == 4);
}

TEST_CASE("risp CMC_Expression 0x10031170: '/' divides, findOneOf(\"+-*/%\")") {
    RispScope r;
    Value v = script::expressionRisp(nullptr, "9/3");
    CHECK(v.toInt() == 3);
    CHECK(script::expressionRisp(nullptr, "7%4").toInt() == 3);
    CHECK(strictStops([] { script::expressionRisp(nullptr, "7"); }));
}

TEST_CASE("risp CMC_Runner::run 0x10037f60: send, addToGroup, addToArray") {
    RispScope r;
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0", "OBJECT=J", "J:TYPE=INTEGER", "J:VALUE=6", "OBJECT=G",
           "G:TYPE=GROUP", "OBJECT=A", "A:TYPE=ARRAY", "OBJECT=OK", "OK:TYPE=BEHAVIOUR", "OK:CODE={I^SET(9);}",
           "J:ONSIGNAL^GO=OK", "OBJECT=B", "B:TYPE=BEHAVIOUR",
           "B:CODE={I^SEND(\"J\",\"GO\");J^addToGroup(\"G\");J^ADDTOGROUP(\"G\");J^addToArray(\"A\");}"});
    e.run("B");
    CHECK(e.val("I").i == 9);
    auto* g = dynamic_cast<objects::Group*>(e.scene.getObject("G"));
    REQUIRE(g);
    CHECK(g->members.size() == 1);
    auto* a = dynamic_cast<objects::Array*>(e.scene.getObject("A"));
    REQUIRE(a);
    REQUIRE(a->items.size() == 1);
    CHECK(a->items[0].i == 6);
    // send with no vector: getParameterString of null
    Env f({"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={I^SEND();}"});
    CHECK(strictStops([&] { f.run("B"); }));
}

TEST_CASE("risp CMC_Behaviour_Runner::run 0x1002bbd0: RUN answers null, with arguments getParams never ends") {
    RispScope r;
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0", "OBJECT=P", "P:TYPE=BEHAVIOUR", "P:CODE={I^ADD(1);}",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={P^RUN();P^runc();}", "OBJECT=Q", "Q:TYPE=BEHAVIOUR",
           "Q:CODE={P^RUN(1);}"});
    e.run("B");
    CHECK(e.val("I").i == 2);
    CHECK(strictStops([&] { e.run("Q"); }));
}

TEST_CASE("risp CMC_Behaviour 0x1002a500: an empty code has no line array, run reads through null") {
    RispScope r;
    Env e({"OBJECT=E", "E:TYPE=BEHAVIOUR", "E:CODE=", "OBJECT=F", "F:TYPE=BEHAVIOUR", "F:CODE={}"});
    CHECK(strictStops([&] { e.run("E"); }));
    CHECK_FALSE(strictStops([&] { e.run("F"); }));
}

namespace bloomoo::objects {
int stringHashCodeRisp(const std::string& key);
}

TEST_CASE("risp CStringHashCode 0x10055590: (i + 1) * char, signed") {
    CHECK(objects::stringHashCodeRisp("AB") == 65 + 2 * 66);
    CHECK(objects::stringHashCodeRisp("BA") == 66 + 2 * 65);
    CHECK(objects::stringHashCodeRisp("\xa3") == -93);
}

TEST_CASE("risp CXString::toString(double) 0x10055140 and toString(bool) 0x100550d0") {
    RispScope r;
    CHECK(Value::ofDbl(1.5).toStr() == "150");
    CHECK(Value::ofDbl(-2.25).toStr() == "225");
    CHECK(Value::ofBool(true).toStr() == "true");
    CHECK(Value::ofBool(false).toStr() == "false");
}

TEST_CASE("risp CMC_Scene::addObject 0x10038bc0 / getObject 0x10038c90: the name Upper'd on both sides") {
    RispScope r;
    auto m = std::make_unique<Object>(nullptr, "Mouse", objects::TMouse);
    Container c{nullptr, "S", objects::TScene};
    c.addObject(m.get(), false);
    CHECK(c.getLocal("MOUSE") == m.get());
    CHECK(c.getLocal("mouse") == m.get());
    CHECK(script::sceneGetObjectRisp(&c, "Mouse") == m.get());
    c.removeObject(m.get());
}

TEST_CASE("risp CXObject::toString 0x10046e20: \"CMC_Object\\n\" for every class but the variables") {
    RispScope r;
    Env e({"OBJECT=G", "G:TYPE=GROUP", "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={G^ADD(\"I\");}", "OBJECT=I",
           "I:TYPE=INTEGER", "I:VALUE=5"});
    CHECK(e.scene.getObject("G")->toString() == "CMC_Object\n");
    CHECK(e.scene.getObject("B")->toString() == "CMC_Object\n");
    CHECK(e.scene.getObject("I")->toString() == "5");
}

namespace {
int gSlotCalls = 0;
bool slotTakesInc(Object&, script::Ctx&, const std::string& m, script::Args&, Value& out) {
    if (m != "INC") return false;
    gSlotCalls++;
    out = Value::ofInt(77);
    return true;
}
}

TEST_CASE("risp GameProfile::runnerRisp: a group's slot is asked for a chain name before the object's call") {
    engine::GameProfile p = engine::rispRow();
    p.runnerRisp[5] = slotTakesInc;
    const engine::GameProfile* was = engine::swapGame(&p);
    {
        Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=1"});
        script::Args none;
        script::Ctx ctx;
        ctx.cont = &e.scene;
        CHECK(objects::runMethod(*e.scene.getObject("I"), ctx, "inc", none).i == 77);
        CHECK(e.val("I").i == 1);
        // a name outside the chain never reaches the slots
        CHECK(objects::runMethod(*e.scene.getObject("I"), ctx, "NOPE", none).isNull());
        CHECK(gSlotCalls == 1);
    }
    engine::swapGame(was);
}

TEST_CASE("risp CMC_Object::addBehaviour 0x10037730: the first of two same signals wins") {
    RispScope r;
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0", "OBJECT=A", "A:TYPE=BEHAVIOUR", "A:CODE={I^ADD(1);}",
           "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={I^ADD(10);}", "OBJECT=J", "J:TYPE=INTEGER", "J:ONSIGNAL^X=A",
           "J:ONSIGNAL^X=B", "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={I^SEND(\"J\",\"X\");}"});
    e.run("C");
    CHECK(e.val("I").i == 1);
    // getBehaviour 0x10037850 Upper's the key: a signal raised in any case finds its pair
    CHECK(e.scene.getObject("J")->onSignal("onSignal^x"));
    CHECK(e.val("I").i == 2);
}
