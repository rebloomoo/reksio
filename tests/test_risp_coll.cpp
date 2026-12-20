// risp's coll group (engine/game_coll_risp.cpp, objects/*_risp.cpp): risp's row with applyRispColl is put in place for a
// case (engine::swapGame). each case checks the risp path against RiSP-piklib61/PIKLib61.dll and that the other rows
// keep their own
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_coll_risp.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/timer.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
struct RispGame {
    engine::GameProfile row = engine::rispRow();
    const engine::GameProfile* was = engine::swapGame(&row);
    ~RispGame() { engine::swapGame(was); }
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
    template <class T> T& obj(const std::string& n) { return *dynamic_cast<T*>(scene.getObject(n)); }
    Value call(const std::string& n, const std::string& m, script::Args a) {
        return scene.getObject(n)->call(ctx, m, a);
    }
    int intOf(const std::string& n) { return obj<objects::Variable>(n).value().i; }
};
}

TEST_CASE("risp coll: applyRispColl's values, the other rows keep theirs") {
    const engine::GameProfile& g = engine::rispRow();
    CHECK(g.runnerOverrideColl == engine::runnerOverrideRispColl);
    CHECK(g.runnerRisp[5] == engine::runnerOverrideRispColl);
    CHECK(g.variableOnChange == engine::variableOnChangeRisp);
    CHECK(g.timerNoEnabledProp);
    CHECK(g.timerEnableAlways);
    CHECK(g.timerSetWritesTicks);
    CHECK(g.arrayNoOnChanged);
    CHECK(g.variableNoNetChange);
    for (const engine::GameProfile* p :
         {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc, &engine::ricRow(), &engine::riuRow()}) {
        CHECK(p->variableOnChange == nullptr);
        CHECK(p->runnerOverrideColl != engine::runnerOverrideRispColl);
    }
    CHECK(engine::runnerHasRispColl(objects::TInteger, "SETDEFAULT"));
    CHECK_FALSE(engine::runnerHasRispColl(objects::TInteger, "GET"));
    CHECK(engine::runnerHasRispColl(objects::TGroup, "ADDCLONE"));
    CHECK_FALSE(engine::runnerHasRispColl(objects::TTimer, "PAUSE"));
    CHECK(engine::runnerHasRispColl(objects::TButton, "DISABLEBUTVISIBLE"));
    CHECK_FALSE(engine::runnerHasRispColl(objects::TButton, "GETONCLICK"));
}

TEST_CASE("risp coll: CMC_Variable_Runner::run 0x100410f0 gives the variable, onChange 0x10040ef0 signals always") {
    RispGame risp;
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=3", "I:ONBRUTALCHANGED=B", "I:ONCHANGED=C", "OBJECT=NB",
           "NB:TYPE=INTEGER", "NB:VALUE=0", "OBJECT=NC", "NC:TYPE=INTEGER", "NC:VALUE=0", "OBJECT=B", "B:TYPE=BEHAVIOUR",
           "B:CODE={NB^INC();}", "OBJECT=C", "C:TYPE=BEHAVIOUR", "C:CODE={NC^INC();}", "OBJECT=D", "D:TYPE=DOUBLE",
           "D:VALUE=1", "D:ONBRUTALCHANGED=B"});
    // SET of the same value: ONBRUTALCHANGED, no ONCHANGED; the result is the variable
    Value r = e.call("I", "SET", {Value::ofInt(3)});
    CHECK(r.var == &e.obj<objects::Variable>("I"));
    CHECK(e.intOf("NB") == 1);
    CHECK(e.intOf("NC") == 0);
    e.call("I", "SET", {Value::ofInt(4)});
    CHECK(e.intOf("NB") == 2);
    CHECK(e.intOf("NC") == 1);
    // ADD and MUL set the result
    e.call("I", "ADD", {Value::ofInt(2)});
    e.call("I", "MUL", {Value::ofInt(3)});
    CHECK(e.intOf("I") == 18);
    // a name 6.1's table lacks (SUB, GET): CMC_Runner::run, nothing done, the variable back
    r = e.call("I", "SUB", {Value::ofInt(1)});
    CHECK(e.intOf("I") == 18);
    CHECK(r.var == &e.obj<objects::Variable>("I"));
    // CMC_Double::swap 0x1002fa70: one onChange, 1 for the change (0x1002fab6..0x1002fada): ONBRUTALCHANGED once
    const int nb = e.intOf("NB");
    e.call("D", "SWITCH", {Value::ofDbl(2.0), Value::ofDbl(5.0)});
    CHECK(e.obj<objects::Variable>("D").value().d == 2.0);
    CHECK(e.intOf("NB") == nb + 1);
    // a SWITCH without two parameters does nothing
    e.call("D", "SWITCH", {Value::ofDbl(7.0)});
    CHECK(e.obj<objects::Variable>("D").value().d == 2.0);
}

TEST_CASE("risp coll: CMC_Array_Runner::run 0x10029ab0") {
    RispGame risp;
    Env e({"OBJECT=A", "A:TYPE=ARRAY"});
    auto& arr = e.obj<objects::Array>("A");
    e.call("A", "ADD", {Value::ofInt(7), Value::ofInt(8), Value::ofInt(9)});
    CHECK(e.call("A", "GETSIZE", {}).i == 3);
    // past the count: null, no "NULL"
    CHECK(e.call("A", "GET", {Value::ofInt(3)}).isNull());
    // insertAt -1 is getRealPosition's count - 1
    e.call("A", "INSERTAT", {Value::ofInt(-1), Value::ofInt(5)});
    REQUIRE(arr.items.size() == 4);
    CHECK(arr.items[2].i == 5);
    CHECK(arr.items[3].i == 9);
    // insertAt at the count appends
    e.call("A", "INSERTAT", {Value::ofInt(4), Value::ofInt(6)});
    CHECK(arr.items.back().i == 6);
    // removeAt / changeAt past the count: nothing
    e.call("A", "REMOVEAT", {Value::ofInt(10)});
    e.call("A", "CHANGEAT", {Value::ofInt(10), Value::ofInt(1)});
    CHECK(arr.items.size() == 5);
    e.call("A", "CHANGEAT", {Value::ofInt(0), Value::ofInt(1)});
    CHECK(arr.items[0].i == 1);
    // FIND is not a 6.1 array name
    CHECK(e.call("A", "FIND", {Value::ofInt(1)}).isNull());
    e.call("A", "REMOVEALL", {});
    CHECK(arr.items.empty());
}

TEST_CASE("risp coll: CMC_Groupped_Runner::run 0x10032280 sends every other name to the members") {
    RispGame risp;
    Env e({"OBJECT=G", "G:TYPE=GROUP", "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=1", "OBJECT=J", "J:TYPE=INTEGER",
           "J:VALUE=5"});
    // ADDCLONE adds the named object itself, once
    e.call("G", "ADD", {Value::ofStr("I")});
    e.call("G", "ADDCLONE", {Value::ofStr("J"), Value::ofStr("I")});
    CHECK(e.call("G", "GETSIZE", {}).i == 2);
    CHECK(e.call("G", "GETNAME", {Value::ofInt(1)}).toStr() == "J");
    CHECK(e.call("G", "GETNAME", {Value::ofInt(2)}).isNull());
    e.call("G", "INC", {});
    CHECK(e.intOf("I") == 2);
    CHECK(e.intOf("J") == 6);
    e.call("G", "REMOVE", {Value::ofStr("I")});
    CHECK(e.call("G", "GETSIZE", {}).i == 1);
}

TEST_CASE("risp coll: CMC_Timer 0x10040160 and its runner 0x100405b0, CMC_Rand_Runner 0x10037b80") {
    RispGame risp;
    Env e({"OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=100", "T:TICKS=5", "T:ENABLED=FALSE"});
    auto& t = e.obj<objects::Timer>("T");
    CHECK(t.enabled);
    e.call("T", "SET", {Value::ofInt(4)});
    CHECK(t.ticks == 4);
    CHECK(t.tickLimit == 5);
    CHECK(e.call("T", "GETTICKS", {}).i == 4);
    // PAUSE is no name of 6.1's timer runner: nothing
    e.call("T", "PAUSE", {});
    CHECK(t.enabled);
    e.call("T", "DISABLE", {});
    CHECK_FALSE(t.enabled);
    e.call("T", "ENABLE", {});
    CHECK(t.enabled);
    CHECK(t.ticks == 0);
}
