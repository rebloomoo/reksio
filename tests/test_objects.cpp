#include <doctest.h>

#include "engine/engine.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/timer.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using namespace bloomoo::script;
using objects::Container;
using objects::Variable;

static std::shared_ptr<CnvFile> cnv(const std::vector<std::string>& lines) {
    return std::make_shared<CnvFile>(parseCnvLines(lines));
}

static int intOf(Container& c, const std::string& n) { return c.getObject(n)->value().toInt(); }

TEST_CASE("factory creates in the original phase order and fires ONINIT") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    auto f = cnv({
        "OBJECT=V",
        "V:TYPE=INTEGER",
        "V:VALUE=5",
        "V:ONINIT={LOG^SET([LOG+\"V\"]);}",
        "OBJECT=LOG",
        "LOG:TYPE=STRING",
        "OBJECT=B",
        "B:TYPE=BEHAVIOUR",
        "B:CODE={V^ADD(1);}",
        "B:ONINIT={LOG^SET([LOG+\"B\"]);}",
    });
    auto objs = eng.createObjects(&scene, f);
    REQUIRE(objs.size() == 3);
    CHECK(objs[0]->name() == "B");  // behaviours first
    CHECK(objs[1]->name() == "V");
    eng.initObjects(objs);
    CHECK(scene.getObject("LOG")->value().s == "BV");
    Ctx ctx;
    ctx.cont = &scene;
    runText("B^RUN()", ctx);
    CHECK(intOf(scene, "V") == 6);
}

TEST_CASE("handlers by name with params and value specific signals") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    auto f = cnv({
        "OBJECT=OUT",
        "OUT:TYPE=STRING",
        "OBJECT=H",
        "H:TYPE=BEHAVIOUR",
        "H:CODE={OUT^SET([$1+$2]);}",
        "OBJECT=V",
        "V:TYPE=INTEGER",
        "V:ONCHANGED^3=H(X,Y)",
    });
    eng.initObjects(eng.createObjects(&scene, f));
    Ctx ctx;
    ctx.cont = &scene;
    runText("V^SET(2)", ctx);
    CHECK(scene.getObject("OUT")->value().s == "");
    runText("V^SET(3)", ctx);
    CHECK(scene.getObject("OUT")->value().s == "XY");
}

TEST_CASE("timer ticks on a fixed schedule, one per poll") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    auto f = cnv({
        "OBJECT=N",
        "N:TYPE=INTEGER",
        "OBJECT=T",
        "T:TYPE=TIMER",
        "T:ELAPSE=100",
        "T:TICKS=3",
        "T:ONTICK={N^INC();}",
        "T:ONTICK^2={N^ADD(10);}",
    });
    eng.initObjects(eng.createObjects(&scene, f));
    auto* t = static_cast<objects::Timer*>(scene.getObject("T"));
    clk.t += 99;
    eng.timers().poll();
    CHECK(intOf(scene, "N") == 0);
    clk.t += 1;
    eng.timers().poll();
    CHECK(intOf(scene, "N") == 1);
    // a long stall only fires once per poll, later polls catch up
    clk.t += 1000;
    eng.timers().poll();
    CHECK(intOf(scene, "N") == 11);  // tick 2 uses the ONTICK^2 handler
    eng.timers().poll();
    CHECK(intOf(scene, "N") == 12);
    CHECK(!t->enabled);  // TICKS=3 reached
    eng.timers().poll();
    CHECK(intOf(scene, "N") == 12);
    Ctx ctx;
    ctx.cont = &scene;
    runText("T^ENABLE()", ctx);
    CHECK(t->ticks == 0);
    clk.t += 100;
    eng.timers().poll();
    CHECK(intOf(scene, "N") == 13);
    CHECK(runText("T^GETTICKS()", ctx).i == 1);
}

TEST_CASE("disabled timers keep counting their schedule") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    eng.initObjects(eng.createObjects(&scene, cnv({"OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=50", "T:ENABLED=FALSE"})));
    auto* t = static_cast<objects::Timer*>(scene.getObject("T"));
    CHECK(!t->enabled);
    clk.t += 60;
    eng.timers().poll();
    CHECK(eng.timers().find(t)->count == 1);
    CHECK(t->ticks == 0);
}

TEST_CASE("TIMER serialize (N 0x10098fe0): ELAPSE and TICKS, read back with a second CXTimer entry") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    eng.initObjects(eng.createObjects(&scene, cnv({"OBJECT=N", "N:TYPE=INTEGER", "OBJECT=T", "T:TYPE=TIMER",
                                                   "T:ELAPSE=50", "T:TICKS=3", "T:ONTICK={N^INC();}"})));
    auto* t = static_cast<objects::Timer*>(scene.getObject("T"));
    objects::XArchive ar;
    t->serialize(ar);
    std::string want;
    for (uint32_t v : {2u}) want.append((const char*)&v, 4);
    want += "50";
    int32_t three = 3;
    want.append((const char*)&three, 4);
    CHECK(ar.data == want);
    // loading: ELAPSE "20", TICKS 0, and a second entry of 20 ms next to the ctor's 50 ms one
    objects::XArchive in;
    in.storing = false;
    uint32_t len = 2;
    in.data.append((const char*)&len, 4);
    in.data += "20";
    int32_t zero = 0;
    in.data.append((const char*)&zero, 4);
    t->serialize(in);
    CHECK(t->elapse == "20");
    CHECK(t->tickLimit == 0);
    clk.t += 50;
    eng.timers().poll();
    // both entries fired: ticks 2 in one pass
    CHECK(t->ticks == 2);
    CHECK(intOf(scene, "N") == 2);
}

TEST_CASE("TIMER: the dtor removes the first entry only, serialize's second one calls a freed notificator") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    eng.initObjects(eng.createObjects(&scene, cnv({"OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=50"})));
    auto* t = static_cast<objects::Timer*>(scene.getObject("T"));
    objects::XArchive in;
    in.storing = false;
    uint32_t len = 2;
    in.data.append((const char*)&len, 4);
    in.data += "10";
    int32_t zero = 0;
    in.data.append((const char*)&zero, 4);
    t->serialize(in);
    const void* id = t;
    auto own = scene.removeObject(t);
    own.reset();
    // the guard: the left entry does nothing when it is due
    objects::strictMode() = false;
    clk.t += 10;
    eng.timers().poll();
    REQUIRE(eng.timers().find(id));
    CHECK(eng.timers().find(id)->dangling);
    CHECK(eng.timers().find(id)->count == 1u);
}

TEST_CASE("clone naming and indices") {
    Container scene(nullptr, "S", objects::TScene);
    struct Cl : objects::Object {
        using Object::Object;
        std::unique_ptr<Object> cloneObject() override {
            return std::make_unique<Cl>(container(), name(), type());
        }
    };
    auto* a = scene.adopt(std::make_unique<Cl>(&scene, "ANN", objects::TAnimo));
    Ctx ctx;
    ctx.cont = &scene;
    runText("ANN^CLONE(3)", ctx);
    CHECK(scene.getObject("ANN_1"));
    CHECK(scene.getObject("ANN_3"));
    CHECK(scene.getObject("ANN_0") == a);
    CHECK(runText("ANN_2^GETCLONEINDEX()", ctx).i == 2);
    CHECK(runText("ANN^GETCLONEINDEX()", ctx).i == 0);
    runText("ANN^RESETCLONES()", ctx);
    runText("ANN^CLONE()", ctx);
    // reset only rewinds the counter, the new clone replaces ANN_1
    CHECK(scene.getObject("ANN_1")->isClone);
}

TEST_CASE("ADDBEHAVIOUR replaces handlers and maps $ to ^") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    eng.initObjects(eng.createObjects(&scene, cnv({
        "OBJECT=N", "N:TYPE=INTEGER",
        "OBJECT=A", "A:TYPE=BEHAVIOUR", "A:CODE={N^ADD(1);}",
        "OBJECT=B", "B:TYPE=BEHAVIOUR", "B:CODE={N^ADD(100);}",
        "OBJECT=V", "V:TYPE=INTEGER", "V:ONCHANGED^7=A",
    })));
    Ctx ctx;
    ctx.cont = &scene;
    runText("V^ADDBEHAVIOUR(\"ONCHANGED$7\",\"B\")", ctx);
    runText("V^SET(7)", ctx);
    CHECK(intOf(scene, "N") == 100);
    runText("V^REMOVEBEHAVIOUR(\"ONCHANGED$7\")", ctx);
    runText("V^SET(0)", ctx);
    runText("V^SET(7)", ctx);
    CHECK(intOf(scene, "N") == 100);
}

TEST_CASE("int setValue: CLAMP does not fire ONCHANGED whatever the value (0x10068940 zeroes the flag)") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    eng.initObjects(eng.createObjects(&scene, cnv({
        "OBJECT=N", "N:TYPE=INTEGER",
        "OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=1000", "V:ONCHANGED={N^INC();}",
    })));
    Ctx ctx;
    ctx.cont = &scene;
    runText("V^CLAMP(0,256)", ctx);  // 256 & 0xff == 0
    CHECK(intOf(scene, "V") == 256);
    CHECK(intOf(scene, "N") == 0);
    runText("V^CLAMP(0,200)", ctx);
    CHECK(intOf(scene, "V") == 200);
    CHECK(intOf(scene, "N") == 0);
}

TEST_CASE("string methods") {
    Container scene(nullptr, "S", objects::TScene);
    auto v = std::make_unique<Variable>(&scene, "S", VType::Str);
    v->setRaw(Value::ofStr("ABCDEF"));
    scene.adopt(std::move(v));
    Ctx ctx;
    ctx.cont = &scene;
    CHECK(runText("S^GET(0,3)", ctx).s == "ABC");
    CHECK(runText("S^GET(2)", ctx).s == "C");
    CHECK(runText("S^FIND(\"CD\")", ctx).i == 2);
    CHECK(runText("S^LENGTH()", ctx).i == 6);
    runText("S^SUB(1,2)", ctx);
    CHECK(scene.getObject("S")->value().s == "ADEF");
    runText("S^REPLACEAT(1,\"XY\")", ctx);
    CHECK(scene.getObject("S")->value().s == "AXYF");
    runText("S^INSERTAT(0,\"Q\")", ctx);
    CHECK(scene.getObject("S")->value().s == "QAXYF");
    runText("S^CUT(1,2)", ctx);
    CHECK(scene.getObject("S")->value().s == "AX");
}
