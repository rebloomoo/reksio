// fix batch 4 (script runners and engine): the second dll read's differences in @LOOP / @FOR / RUNLOOPED steps,
// runLine's dummy runner path, the sequence PLAY array items, risp's createSimple, risp's runners' own scene and the
// riu "[a op b]" expression's THIS
#include <doctest.h>

#include <cstdint>
#include <cstring>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/rand.h"
#include "objects/sequence.h"
#include "objects/system.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/interp_riu_risp.h"

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {

struct Scope {
    const engine::GameProfile* was;
    explicit Scope(const engine::GameProfile& g) : was(engine::swapGame(&g)) {}
    ~Scope() { engine::swapGame(was); }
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
    int geti(const std::string& n) { return scene.getObject(n)->value().toInt(); }
};

// the body counts its rounds and breaks on the third
const std::vector<std::string> kBreakOnThird = {
    "OBJECT=CNT", "CNT:TYPE=INTEGER", "CNT:VALUE=0",
    "OBJECT=STOP", "STOP:TYPE=BEHAVIOUR", "STOP:CODE={@BREAK();}",
    "OBJECT=BODY", "BODY:TYPE=BEHAVIOUR", "BODY:CODE={CNT^ADD(1);@IF(\"CNT\",\"_\",\"3\",\"STOP\",\"\");}"};

}  // namespace

TEST_CASE("fix4 @LOOP rikn 0x100556f0 / riwc 0x1006a680 / ric 0x10065400: no step test, a step of 0 runs until the body breaks") {
    objects::strictMode() = false;
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRiwc, &engine::gameRic}) {
        Scope s(*g);
        Env e(kBreakOnThird);
        e.run("@LOOP(\"BODY\",0,10,0)");
        CHECK(e.geti("CNT") == 3);
        // counting down with a step that does not count down: the same
        e.run("CNT^SET(0)");
        e.run("@LOOP(\"BODY\",10,-10,1)");
        CHECK(e.geti("CNT") == 3);
    }
}

TEST_CASE("fix4 @FOR rikn 0x10055b00: no step test, a step of 0 runs until the body breaks") {
    objects::strictMode() = false;
    Scope s(engine::gameRikn);
    std::vector<std::string> l = kBreakOnThird;
    l.insert(l.end(), {"OBJECT=I", "I:TYPE=INTEGER"});
    Env e(l);
    e.run("@FOR(I,\"BODY\",0,10,0)");
    CHECK(e.geti("CNT") == 3);
}

TEST_CASE("fix4 RUNLOOPED rikn 0x100450a0 / riwc 0x10055840 / ric 0x1004fe30 / riu 0x10040450: a step of 0 runs until a break") {
    objects::strictMode() = false;
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRiwc, &engine::gameRic}) {
        Scope s(*g);
        Env e(kBreakOnThird);
        e.run("BODY^RUNLOOPED(0,10,0)");
        CHECK(e.geti("CNT") == 3);
    }
    // riu's lines have no @BREAK (its dummy runner knows IF, WHILE, RETURN): the dll spins; guarded, a million
    // rounds that do not count up end it (the port stopped after one)
    Scope s(engine::gameRiu);
    Env e({"OBJECT=CNT", "CNT:TYPE=INTEGER", "CNT:VALUE=0", "OBJECT=BODY", "BODY:TYPE=BEHAVIOUR", "BODY:CODE={CNT^ADD(1);}"});
    e.run("BODY^RUNLOOPED(0,10,0)");
    CHECK(e.geti("CNT") == 1000001);
}

TEST_CASE("fix4 loop counters wrap as the dll's 32-bit add: a negative step past INT_MIN ends the loop") {
    CHECK(objects::addWrap(INT32_MIN, -1) == INT32_MAX);
    CHECK(objects::addWrap(5, -2) == 3);
}

TEST_CASE("fix4 CMC_Behaviour::runLine rikn 0x10041eb0 / riwc 0x10051890 / ric 0x1004bdd0: a missing object's arguments still run") {
    objects::strictMode() = false;
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRiwc, &engine::gameRic}) {
        Scope s(*g);
        Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=V", "V:TYPE=STRING"});
        // NOPE is no object: the dummy runner gets "NOPE^FOO" (no such name, null), after LOG^SET ran
        e.run("V^SET(NOPE^FOO(LOG^SET(\"ran\")))");
        CHECK(e.scene.getObject("LOG")->value().s == "ran");
    }
}

TEST_CASE("fix4 CMC_Sequence_Runner::play: an ARRAY item's value slot read raw (rikn 0x10089660, riwc 0x100a56a0, riu 0x1006a310, risp 0x1003bf90)") {
    const Value i = Value::ofInt(7), d = Value::ofDbl(1.1), s = Value::ofStr("abc"), b = Value::ofBool(true);
    uint64_t bits = 0;
    double dv = 1.1;
    std::memcpy(&bits, &dv, sizeof bits);
    const int low = (int)(uint32_t)bits;
    struct Row {
        const engine::GameProfile* g;
        uint32_t vft;
        bool dblLow;
    };
    for (const Row& r : {Row{&engine::gameRikn, 0x101917d0, true}, Row{&engine::gameRikwa, 0x101917d8, true},
                         Row{&engine::gameRiwc, 0x101122c4, true}, Row{&engine::gameRic, 0x1010725c, true},
                         Row{&engine::gameRiu, 0x100b3264, true}, Row{&engine::gameRisp, 0x100734d4, false}}) {
        Scope sc(*r.g);
        CHECK(objects::seqArrayItemRaw(i) == 7);
        // a DOUBLE: the low dword of its bits (risp keeps the double past the slot: the converted number)
        CHECK(objects::seqArrayItemRaw(d) == (r.dblLow ? low : 1));
        // a STRING: the CXString's vftable
        CHECK(objects::seqArrayItemRaw(s) == (int)r.vft);
        // a BOOL: its byte (the three heap bytes past it are not modelled)
        CHECK(objects::seqArrayItemRaw(b) == 1);
    }
}

TEST_CASE("fix4 risp CMC_Group / CMC_Rand runners 0x10032280 / 0x10037b80: names in the object's own scene") {
    objects::strictMode() = false;
    Scope s(engine::gameRisp);
    Env e({"OBJECT=X", "X:TYPE=INTEGER", "OBJECT=G", "G:TYPE=GROUP", "OBJECT=ARR", "ARR:TYPE=ARRAY"});
    e.scene.adopt(std::make_unique<objects::RandomObj>(&e.scene));
    // the calling line's scene holds none of the names
    Container other{nullptr, "OTHER", objects::TScene};
    other.setEngine(&e.eng);
    script::Ctx ctx;
    ctx.cont = &other;
    auto* g = dynamic_cast<objects::Group*>(e.scene.getObject("G"));
    REQUIRE(g);
    script::Args a{Value::ofStr("X")};
    g->call(ctx, "ADD", a);
    CHECK(g->members.size() == 1);
    auto* arr = dynamic_cast<objects::Array*>(e.scene.getObject("ARR"));
    REQUIRE(arr);
    objects::Object* rnd = e.scene.getObject("RANDOM");
    REQUIRE(rnd);
    script::Args p{Value::ofStr("ARR"), Value::ofInt(3), Value::ofInt(0), Value::ofInt(10), Value::ofBool(false)};
    rnd->call(ctx, "GETPLENTY", p);
    CHECK(arr->items.size() == 3);
}

TEST_CASE("fix4 CMC_System ctor: \"System\" in risp 0x1003dc60, \"SYSTEM\" in rikn / rikwa / riwc / ric / riu") {
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc, &engine::gameRic,
                                         &engine::gameRiu, &engine::gameRisp}) {
        Scope s(*g);
        Container c{nullptr, "S", objects::TScene};
        objects::SystemObj o(&c);
        CHECK(o.name() == (g == &engine::gameRisp ? "System" : "SYSTEM"));
    }
}

TEST_CASE("fix4 riu CMC_Expression::calculate 0x1004d330: a \"[a op b]\" operand's THIS is the temporary expression") {
    objects::strictMode() = false;
    Scope s(engine::gameRiu);
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "LOG:VALUE=\"\""});
    // THIS names the expression 0x1004cce0 made, so the line runs and its arguments (LOG^SET) are resolved; with no
    // object (the port's null before) runLine 0x1003e6d0 ends before them
    script::expressionRiu(&e.scene, "THIS^SET(LOG^SET(\"ran\"))+1");
    CHECK(e.scene.getObject("LOG")->value().toStr() == "ran");
}
