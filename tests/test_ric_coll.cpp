// ric's coll group (engine/game_coll_ric.cpp, objects/*_ric.cpp, the shared *_riwc_ric.cpp): ric is not a game that runs
// yet, so a ric row is made here from riwc's with applyRicColl on it and put in place for a case (engine::swapGame).
// each case checks the ric path against RiC-Patched/PIKLIB8.dll and that rikn / rikwa / riwc still do their own
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_coll_ric.h"
#include "engine/game_riwc.h"
#include "engine/runners_riwc_ric.h"
#include "objects/archive_riwc.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/sequence.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/methodids.h"

#include <cstring>

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
engine::GameProfile ricRow() {
    engine::GameProfile g = engine::gameRiwc;
    g.key = "ric";
    engine::applyRicColl(g);
    return g;
}

struct RicGame {
    engine::GameProfile row = ricRow();
    const engine::GameProfile* was = engine::swapGame(&row);
    ~RicGame() { engine::swapGame(was); }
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

uint64_t bitsOf(double d) {
    uint64_t u;
    std::memcpy(&u, &d, 8);
    return u;
}
}

TEST_CASE("ric coll: applyRicColl's values, the other rows keep theirs") {
    const engine::GameProfile g = ricRow();
    CHECK(g.runnerOverrideColl == engine::runnerOverrideRicColl);
    CHECK(g.varNetNotifyOnly);
    CHECK(g.variableNetNotify == engine::variableNetNotifyRic);
    CHECK(g.multiArraySafeGet == engine::multiArraySafeGetRic);
    CHECK(g.seqPanDivisor == 400);
    CHECK(g.seqSpeakingStopNoUnstarted);
    CHECK(g.databaseSelect == engine::databaseSelectRiwcRic);
    CHECK(g.doubleToInt == engine::doubleToIntRiwcRic);
    CHECK(g.literalIsNumber == engine::literalIsNumberRiwcRic);
    CHECK(g.archiveDoubleIn == objects::archiveDoubleInRiwcRic);
    CHECK(g.archiveDoubleOut == objects::archiveDoubleOutRiwcRic);
    CHECK(g.xarrayInsertAt == engine::xarrayInsertAtRiwcRic);
    CHECK(g.multiArrayStrideSecond);
    CHECK(g.seqCreatorFlagUnset);
    CHECK_FALSE(g.timerSetClearsTicks);
    CHECK_FALSE(g.copyFileMakesDirs);
    CHECK(g.folderLocation == nullptr);
    CHECK(g.databaseAddName != nullptr);
    // riwc's row: the moved code under its old names, the coll fields unset
    CHECK(engine::gameRiwc.databaseSelect == engine::databaseSelectRiwc);
    CHECK(engine::databaseSelectRiwc == engine::databaseSelectRiwcRic);
    CHECK(engine::gameRiwc.archiveDoubleIn == objects::archiveDoubleInRiwc);
    for (const engine::GameProfile* p : {&engine::gameRiwc}) {
        CHECK(p->runnerOverrideColl == nullptr);
        CHECK_FALSE(p->varNetNotifyOnly);
        CHECK(p->variableNetNotify == nullptr);
        CHECK(p->multiArraySafeGet == nullptr);
        CHECK(p->seqPanDivisor == 0);
        CHECK_FALSE(p->seqSpeakingStopNoUnstarted);
    }
}

TEST_CASE("ric coll: CMC_Array::changeAt 0x10041f10 without the size test, get 0x100455e0 without the lower bound") {
    Env e({"OBJECT=A", "A:TYPE=ARRAY"});
    auto& arr = e.obj<objects::Array>("A");
    arr.items = {Value::ofInt(1), Value::ofInt(2)};
    Value r;
    // inside: replaced
    script::Args chg{Value::ofInt(1), Value::ofStr("x")};
    REQUIRE(engine::arrayCallRic(arr, "CHANGEAT", chg, r));
    CHECK(arr.items[1].toStr() == "x");
    // at size: riwc does nothing; ric reads and deletes the slot, under the guard nothing is stored either
    script::Args at{Value::ofInt(2), Value::ofInt(5)};
    REQUIRE(engine::arrayCallRic(arr, "CHANGEAT", at, r));
    CHECK(arr.items.size() == 2);
    // get: inside the value, at size "NULL", below 0 the guard's "NULL"
    script::Args g0{Value::ofInt(0)};
    REQUIRE(engine::arrayCallRic(arr, "GET", g0, r));
    CHECK(r.i == 1);
    script::Args g2{Value::ofInt(2)};
    REQUIRE(engine::arrayCallRic(arr, "GET", g2, r));
    CHECK(r.toStr() == "NULL");
    script::Args gm{Value::ofInt(-1)};
    REQUIRE(engine::arrayCallRic(arr, "GET", gm, r));
    CHECK(r.toStr() == "NULL");
    // insertAt at size appends: riwc's (collections_riwc_ric.cpp)
    script::Args ins{Value::ofInt(2), Value::ofInt(9)};
    REQUIRE(engine::arrayCallRic(arr, "INSERTAT", ins, r));
    CHECK(arr.items.size() == 3);
    CHECK(arr.items[2].i == 9);
    // the rest goes to the shared code
    script::Args none;
    CHECK_FALSE(engine::arrayCallRic(arr, "GETSIZE", none, r));
}

TEST_CASE("ric coll: the array and variable runners go through runnerOverrideColl in ric only") {
    Env e({"OBJECT=A", "A:TYPE=ARRAY", "OBJECT=D", "D:TYPE=DOUBLE", "D:VALUE=4.0"});
    auto& arr = e.obj<objects::Array>("A");
    arr.items = {Value::ofInt(1), Value::ofInt(2)};
    {
        RicGame ric;
        e.call("A", "INSERTAT", {Value::ofInt(2), Value::ofInt(3)});
        CHECK(arr.items.size() == 3);
        // SQRT: riwc's fsqrt handler, the object written too
        Value r = e.call("D", "SQRT", {});
        CHECK(r.d == 2.0);
    }
    // rikn's shared insertAt leaves i == size alone
    const engine::GameProfile* was = engine::swapGame(&engine::gameRikn);
    e.call("A", "INSERTAT", {Value::ofInt(3), Value::ofInt(4)});
    CHECK(arr.items.size() == 3);
    engine::swapGame(was);
}

TEST_CASE("ric coll: the runner names ric's coll tables lack") {
    const int tArray = objects::TArray, tSystem = objects::TSystem;
    CHECK(engine::runnerLacksRicColl(tArray, "COPYTO"));
    CHECK_FALSE(engine::runnerLacksRiwc(tArray, "COPYTO"));
    CHECK(engine::runnerLacksRicColl(tArray, "FILL"));
    CHECK_FALSE(engine::runnerLacksRicColl(tArray, "ADD"));
    CHECK(engine::runnerLacksRicColl(tSystem, "GETUSERNAME"));
    CHECK_FALSE(engine::runnerLacksRicColl(tSystem, "GETMHZ"));
}

TEST_CASE("ric coll: CMC_Variable +0x4d is NETNOTIFY alone (0x100adda0), onChange's net part 0x100ae510") {
    const std::vector<std::string> lines{"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=1", "I:TOINI=TRUE", "OBJECT=N",
                                         "N:TYPE=INTEGER", "N:VALUE=1", "N:NETNOTIFY=TRUE"};
    {
        RicGame ric;
        Env e(lines);
        CHECK_FALSE(e.obj<objects::Variable>("I").netNotify);
        CHECK(e.obj<objects::Variable>("N").netNotify);
        // no NETSERVER: a read through null in the dll, nothing under the guard
        e.call("N", "SET", {Value::ofInt(2)});
        CHECK(e.obj<objects::Variable>("N").value().i == 2);
    }
    const engine::GameProfile* was = engine::swapGame(&engine::gameRikn);
    {
        Env e(lines);
        CHECK(e.obj<objects::Variable>("I").netNotify);
    }
    engine::swapGame(was);
}

TEST_CASE("ric coll: CMC_MultiArray_Runner::safeGet 0x1007f9b0 reads the cell as a double") {
    CHECK(engine::multiArraySafeGetRic(Value::ofDbl(2.5)).d == 2.5);
    CHECK(bitsOf(engine::multiArraySafeGetRic(Value::ofInt(5)).d) == 5u);
    CHECK(bitsOf(engine::multiArraySafeGetRic(Value::ofInt(-1)).d) == 0xffffffffu);
    CHECK(bitsOf(engine::multiArraySafeGetRic(Value::ofStr("abc")).d) == (3ull << 32 | 0x1010725cull));
    CHECK(engine::multiArraySafeGetRic(Value::ofDbl(1.0)).type == script::VType::Dbl);
}

TEST_CASE("ric coll: CMC_Sequence_Runner::setPanning 0x1009ce80 over 400, the others over 1600") {
    {
        RicGame ric;
        CHECK(objects::seqPanCb(400) == 0);
        CHECK(objects::seqPanCb(500) == 800);
        CHECK(objects::seqPanCb(401) == 8);
        CHECK(objects::seqPanCb(399) == -8);
        CHECK(objects::seqPanCb(788) == 10000);  // 3104 > 3099
        CHECK(objects::seqPanCb(787) == 3096);
        CHECK(objects::seqPanCb(12) == -10000);
        CHECK(objects::seqPanCb(13) == -3096);
    }
    const engine::GameProfile* was = engine::swapGame(&engine::gameRiwc);
    CHECK(objects::seqPanCb(500) == 200);
    CHECK(objects::seqPanCb(401) == 2);
    CHECK(objects::seqPanCb(0) == -800);
    engine::swapGame(was);
}

TEST_CASE("ric coll: CXArchive double conversions moved to shared, riwc's and ric's 3 decimals") {
    CHECK(objects::archiveDoubleInRiwcRic(1500) == 1.5);
    CHECK(objects::archiveDoubleOutRiwcRic(1.5) == 1500);
    CHECK(objects::archiveDoubleOutRiwc(2.25) == 2250);
}

// CSpeakingAnimation::stop: riwc 0x100daea0 reads +0x99 first and, when the wav has not started, stops the sound
// (vt 0x48(0)), notifies 3 when asked and stops the animation's CPlayable; ric's 0x100d1a50 has no +0x99 read
TEST_CASE("ricleft: CSpeakingAnimation::stop 0x100d1a50 has no unstarted block (seqSpeakingStopNoUnstarted)") {
    const bool was = objects::strictMode();
    objects::strictMode() = false;
    for (bool ric : {false, true}) {
        std::unique_ptr<RicGame> row;
        if (ric) row = std::make_unique<RicGame>();
        engine::ManualClock clk;
        engine::Engine eng{&clk};
        Container scene{nullptr, "S", objects::TScene};
        scene.setEngine(&eng);
        objects::SeqSpeaking s(eng, &scene, nullptr);
        std::vector<int> codes;
        s.observer = [&](objects::SeqNode*, int c) { codes.push_back(c); };
        s.playingFlag = true;
        s.stop(true);
        CHECK_FALSE(s.playingFlag);
        if (ric) CHECK(codes.empty());
        else CHECK(codes == std::vector<int>{3});
        codes.clear();
        // without the notify neither game tells the observer
        s.stop(false);
        CHECK(codes.empty());
    }
    objects::strictMode() = was;
}
