// riu's coll group (engine/game_coll_riu.cpp, objects/*_riu.cpp, engine/xvalues_riu_risp.cpp): riu is not a game that runs
// yet, so a riu row is made here from riwc's with applyRiuColl on it and put in place for a case (engine::swapGame).
// each case checks the riu path against RiU-piklib71/PIKLIB71.dll and that rikn / rikwa / riwc / ric keep their own
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_coll_riu.h"
#include "engine/game_riwc.h"
#include "engine/xvalues.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/timer.h"
#include "objects/variable.h"
#include "objects/sequence.h"
#include "objects/vector.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/methodids.h"

#include <cstring>

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
engine::GameProfile riuRow() {
    engine::GameProfile g = engine::gameRiwc;
    g.key = "riu";
    engine::applyRiuColl(g);
    return g;
}

struct RiuGame {
    engine::GameProfile row = riuRow();
    const engine::GameProfile* was = engine::swapGame(&row);
    ~RiuGame() { engine::swapGame(was); }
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
};
}

TEST_CASE("riu coll: applyRiuColl's values, the other rows keep theirs") {
    const engine::GameProfile g = riuRow();
    CHECK(g.runnerOverrideColl == engine::runnerOverrideRiuColl);
    CHECK(g.timerNoEnabledProp);
    CHECK(g.timerEnableAlways);
    CHECK(g.timerSetWritesTicks);
    CHECK(g.arrayNoOnChanged);
    CHECK(g.archiveDoubleRaw);
    CHECK(g.buttonSetAccentNeedsGfx);
    CHECK(g.xarrayInsertAt == engine::xarrayInsertAtRiu);
    CHECK(g.varNetNotifyOnly);
    for (const engine::GameProfile* p : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc, &engine::ricRow()}) {
        CHECK_FALSE(p->timerNoEnabledProp);
        CHECK_FALSE(p->timerEnableAlways);
        // riwc and ric write the ticks too (main's timerset, the same field)
        CHECK(p->timerSetWritesTicks == (p == &engine::gameRiwc || p == &engine::ricRow()));
        CHECK_FALSE(p->arrayNoOnChanged);
        CHECK_FALSE(p->archiveDoubleRaw);
        CHECK_FALSE(p->buttonSetAccentNeedsGfx);
        CHECK(p->runnerOverrideColl != engine::runnerOverrideRiuColl);
    }
}

TEST_CASE("riu coll: CMC_Timer reads no ENABLED (0x10076900), enable resets always (0x10076f20), SET sets the ticks") {
    const std::vector<std::string> lines{"OBJECT=T", "T:TYPE=TIMER", "T:ELAPSE=100", "T:TICKS=5", "T:ENABLED=FALSE"};
    {
        RiuGame riu;
        Env e(lines);
        auto& t = e.obj<objects::Timer>("T");
        CHECK(t.enabled);
        t.ticks = 3;
        e.call("T", "ENABLE", {});
        CHECK(t.ticks == 0);
        e.call("T", "SET", {Value::ofInt(4)});
        CHECK(t.ticks == 4);
        CHECK(t.tickLimit == 5);
        // PAUSE / RESUME are no names of riu's timer runner
        CHECK(engine::runnerLacksRiuColl(objects::TTimer, "PAUSE"));
        CHECK_FALSE(engine::runnerLacksRiuColl(objects::TTimer, "ENABLE"));
    }
    const engine::GameProfile* was = engine::swapGame(&engine::gameRikn);
    {
        Env e(lines);
        auto& t = e.obj<objects::Timer>("T");
        CHECK_FALSE(t.enabled);
        e.call("T", "ENABLE", {});
        t.ticks = 3;
        e.call("T", "ENABLE", {});
        CHECK(t.ticks == 3);
        e.call("T", "SET", {Value::ofInt(4)});
        CHECK(t.tickLimit == 4);
    }
    engine::swapGame(was);
}

TEST_CASE("riu coll: CMC_Array without SENDONCHANGE or ONCHANGED, get 0x10037200 unchecked, PREF and ADDCOLNES") {
    const std::vector<std::string> lines{"OBJECT=A", "A:TYPE=ARRAY", "A:SENDONCHANGE=TRUE"};
    RiuGame riu;
    Env e(lines);
    auto& arr = e.obj<objects::Array>("A");
    CHECK_FALSE(arr.sendOnChange);
    CHECK(arr.signalNames().size() == 3);
    e.call("A", "ADD", {Value::ofInt(7), Value::ofInt(8)});
    CHECK(e.call("A", "GET", {Value::ofInt(1)}).i == 8);
    // past the elements: the slot read unchecked, null under the guard (no "NULL" text)
    CHECK(e.call("A", "GET", {Value::ofInt(2)}).isNull());
    // PREF is prev: the marker from -1 by 1, wrapped by the size
    CHECK(e.call("A", "PREF", {}).i == 7);
    CHECK(arr.marker == 0);
    CHECK(engine::runnerLacksRiuColl(objects::TArray, "PREV"));
    CHECK(engine::runnerLacksRiuColl(objects::TArray, "SWAP"));
    CHECK_FALSE(engine::runnerLacksRiuColl(objects::TArray, "CLAMPAT"));
    // CMC_Vector_Runner::prepareMthHashSet 0x1007c340: ADD .. ASSIGN only
    CHECK(engine::runnerLacksRiuColl(objects::TVector, "SUB"));
    CHECK(engine::runnerLacksRiuColl(objects::TVector, "NEG"));
    CHECK_FALSE(engine::runnerLacksRiuColl(objects::TVector, "ADD"));
    CHECK_FALSE(engine::runnerLacksRiuColl(objects::TVector, "NORMALIZE"));
}

TEST_CASE("riu coll: the variable runner's own handlers (0x10078690 ..)") {
    RiuGame riu;
    Env e({"OBJECT=S", "S:TYPE=STRING", "S:VALUE=ABCD", "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=17", "OBJECT=J",
           "J:TYPE=INTEGER", "J:VALUE=9"});
    // GET: the object itself, no substring
    CHECK(e.call("S", "GET", {Value::ofInt(1)}).toStr() == "ABCD");
    // SUB on a STRING: calculate's copy, the text kept
    e.call("S", "SUB", {Value::ofInt(1), Value::ofInt(2)});
    CHECK(e.obj<objects::Variable>("S").value().toStr() == "ABCD");
    // SQRT: an integer root, truncated
    CHECK(e.call("I", "SQRT", {}).i == 4);
    CHECK(e.obj<objects::Variable>("I").value().i == 4);
    // CLAMP as integers
    CHECK(e.call("J", "CLAMP", {Value::ofInt(0), Value::ofInt(5)}).i == 5);
    // NOT: ~ as an integer
    CHECK(e.call("J", "NOT", {}).i == ~5);
    CHECK(engine::runnerLacksRiuColl(objects::TString, "UPPER"));
    CHECK(engine::runnerLacksRiuColl(objects::TInteger, "CLEAR"));
    CHECK_FALSE(engine::runnerLacksRiuColl(objects::TInteger, "MAXA"));
}

TEST_CASE("riu coll: CMC_Double::store / restore keep the double's 8 bytes") {
    std::string d;
    {
        RiuGame riu;
        objects::storeValue(d, Value::ofDbl(0.1));
        CHECK(d.size() == 12);
        size_t off = 4;
        Value v;
        objects::restoreValue(d, off, script::VType::Dbl, v);
        CHECK(v.d == 0.1);
        CHECK(off == 12);
    }
    d.clear();
    objects::storeValue(d, Value::ofDbl(0.1));
    CHECK(d.size() == 8);
}

TEST_CASE("riu coll: CXArray::insertAt 0x100a5ef0 grows for the count and shifts from it") {
    engine::XArraySlots a(4, 0.75f);
    int x[6];
    for (int k = 0; k < 4; k++) {
        a.slots[(size_t)k] = &x[k];
        a.count++;
    }
    // count 4 > 4 * 0.75: grown first, then x[5] at 1, the rest moved up from the count
    engine::xarrayInsertAtRiu(a, 1, &x[5]);
    CHECK(a.capacity() == 8);
    CHECK(a.count == 5);
    CHECK(a.slots[0] == &x[0]);
    CHECK(a.slots[1] == &x[5]);
    CHECK(a.slots[2] == &x[1]);
    CHECK(a.slots[3] == &x[2]);
    CHECK(a.slots[4] == &x[3]);
}

TEST_CASE("riu coll: CXRect::sub 0x10089d60 and IsInRect 0x10089ae0 with the right and bottom edges inside") {
    const engine::XRect s(0, 0, 10, 10);
    CHECK(engine::xrectIsInRectRiu(s, 10, 10));
    CHECK_FALSE(engine::xrectIsInRectRiu(s, 11, 10));
    // the top half cut away: the bottom half is left
    auto v = engine::xrectSubRiu(s, engine::XRect(0, 0, 10, 5));
    REQUIRE(v.size() == 1);
    CHECK((v[0].l == 0 && v[0].t == 5 && v[0].r == 10 && v[0].b == 10));
    // no overlap: nothing (Common is empty)
    CHECK(engine::xrectSubRiu(s, engine::XRect(20, 20, 30, 30)).empty());
    // the row goes through GameProfile::xrectSub in riu only
    {
        RiuGame riu;
        CHECK(s.sub(engine::XRect(0, 0, 10, 5)).size() == 1);
    }
    CHECK(engine::gameRikn.xrectSub == nullptr);
}

// ---- riu-coll-lw (the last of the collections) ----------------------------------------------------

TEST_CASE("riu coll: the VECTOR runner takes vectors by name (CMC_Vector_Runner::run 0x1007c1c0)") {
    RiuGame riu;
    Env e({"OBJECT=V1", "V1:TYPE=VECTOR", "V1:SIZE=2", "V1:VALUE=1,2", "OBJECT=V2", "V2:TYPE=VECTOR", "V2:SIZE=2",
           "V2:VALUE=3,4", "OBJECT=N", "N:TYPE=INTEGER", "N:VALUE=0"});
    auto& v1 = e.obj<objects::Vector>("V1");
    // ADD("V2") 0x1007bdd0: the name looked up in the scene
    e.call("V1", "ADD", {Value::ofStr("V2")});
    CHECK(v1.v == std::vector<double>{4.0, 6.0});
    // SMUL 0x1007beb0, LEN 0x1007bfa0
    CHECK(e.call("V2", "SMUL", {Value::ofStr("V2")}).d == 25.0);
    CHECK(e.call("V2", "LEN", {}).d == 5.0);
    // SET with one argument 0x1007c080: a name of no object fills every double
    e.call("V1", "SET", {Value::ofStr("7")});
    CHECK(v1.v == std::vector<double>{7.0, 7.0});
    // ... a vector's name assigns it
    e.call("V1", "SET", {Value::ofStr("V2")});
    CHECK(v1.v == std::vector<double>{3.0, 4.0});
    // ASSIGN 0x1007c150, GET 0x1007be30
    e.call("V1", "ASSIGN", {Value::ofDbl(0.5), Value::ofInt(9)});
    CHECK(e.call("V1", "GET", {Value::ofInt(1)}).d == 9.0);
    // GETSIZE 0x1007be80 writes the count into the INTEGER
    auto& ni = e.obj<objects::Variable>("N");
    Value arg = ni.value();
    arg.var = &ni;
    CHECK(e.call("V1", "GETSIZE", {arg}).i == 2);
    CHECK(ni.value().i == 2);
    // REFLECT("V2", "V1") 0x1007bfe0: out = (d + d) * n - this
    e.call("V2", "REFLECT", {Value::ofStr("V2"), Value::ofStr("V1")});
    CHECK(v1.v == std::vector<double>{147.0, 196.0});
}

TEST_CASE("riu coll: CResourcesManager::insertAt 0x1008ca70 puts a named resource at the index") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto& ur = objects::unitResources(eng);
    auto p = std::make_shared<int>(1), q = std::make_shared<int>(2);
    ur.add("a.wav", 'S', p);
    ur.insertAt("b.wav", 'S', q, 0);
    ur.insertAt("", 'S', q, 0);
    CHECK(ur.size() == 2);
    CHECK(ur.get("B.WAV", 'S') == q);
    ur.insertAt("c.wav", 'S', q, 5);
    CHECK(ur.size() == 2);
}

TEST_CASE("riu coll: the other games' VECTOR runner takes the objects (ADD of a name adds nothing)") {
    Env e({"OBJECT=V1", "V1:TYPE=VECTOR", "V1:SIZE=2", "V1:VALUE=1,2", "OBJECT=V2", "V2:TYPE=VECTOR", "V2:SIZE=2",
           "V2:VALUE=3,4"});
    auto& v1 = e.obj<objects::Vector>("V1");
    e.call("V1", "ADD", {Value::ofStr("V2")});
    CHECK(v1.v == std::vector<double>{1.0, 2.0});
}
