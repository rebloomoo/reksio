// riwc's runner handlers and value conversions of the runners area (engine/game_riwc.h, objects/runners_riwc.cpp,
// objects/variable_riwc.cpp), driven directly: the riwc row is not a game that runs yet. each case checks the riwc
// path against what RiWC-Patched/BlooMooDLL.dll does and that the shared (rikn / rikwa) one still does the other thing
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/scene.h"
#include "objects/canvasobserver.h"
#include "objects/button.h"
#include "objects/container.h"
#include "objects/database.h"
#include "crt/msvcrt_xp.h"
#include "objects/structure.h"
#include "objects/variable.h"
#include "objects/x87_math.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <limits>

using namespace bloomoo;
using objects::Container;
using script::Value;

namespace {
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
    // the shared handler, as rikn and rikwa run it
    Value shared(const std::string& n, const std::string& m, script::Args a) {
        return scene.getObject(n)->call(ctx, m, a);
    }
    Value run(const std::string& s) { return script::runText(s, ctx); }
};

uint64_t bitsOf(double d) {
    uint64_t u;
    std::memcpy(&u, &d, 8);
    return u;
}
}

TEST_CASE("riwc runners: the row's hooks, null in rikn's and rikwa's rows") {
    CHECK(engine::gameRiwc.doubleToInt == engine::doubleToIntRiwc);
    CHECK(engine::gameRiwc.literalIsNumber == engine::literalIsNumberRiwc);
    CHECK(engine::gameRiwc.databaseSelect == engine::databaseSelectRiwc);
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa}) {
        CHECK(g->doubleToInt == nullptr);
        CHECK(g->literalIsNumber == nullptr);
        CHECK(g->databaseSelect == nullptr);
    }
}

TEST_CASE("riwc CMC_Mouse_Runner::move 0x10083050: posX + dx and posX + dy") {
    Env e({"OBJECT=M", "M:TYPE=MOUSE"});
    auto& mo = e.obj<objects::Mouse>("M");
    mo.setPosition(10, 50);
    REQUIRE(mo.x == 10);
    REQUIRE(mo.y == 50);
    script::Args a{Value::ofInt(3), Value::ofInt(4)};
    Value r;
    REQUIRE(engine::mouseCallRiwc(mo, "MOVE", a, r));
    CHECK(r.isNull());
    CHECK(mo.x == 13);
    CHECK(mo.y == 14);
    // rikn / rikwa: posY + dy
    mo.setPosition(10, 50);
    e.shared("M", "MOVE", {Value::ofInt(3), Value::ofInt(4)});
    CHECK(mo.x == 13);
    CHECK(mo.y == 54);
    // the other methods stay the shared ones
    script::Args none;
    CHECK_FALSE(engine::mouseCallRiwc(mo, "GETPOSY", none, r));
}

TEST_CASE("riwc CMC_Button_Runner::setStd 0x10059560: drop defaults to TRUE, no alpha argument") {
    Env e({"OBJECT=B", "B:TYPE=BUTTON"});
    auto& b = e.obj<objects::Button>("B");
    // no rect: Set's empty-rect branch (Accent) runs; riwc's CHotSpot::Set 0x10033640 takes no alpha flag
    b.ignoreAlpha = true;
    script::Args a{Value::ofStr("NOSUCH"), Value::ofBool(false), Value::ofBool(false)};
    Value r;
    REQUIRE(engine::buttonCallRiwc(b, e.ctx, "SETSTD", a, r));
    CHECK(r.isNull());
    CHECK(b.ignoreAlpha);
    CHECK(b.gfxStd == nullptr);
    CHECK(b.gfx == nullptr);
    // rikn / rikwa: the third argument goes to the hotspot
    e.shared("B", "SETSTD", {Value::ofStr("NOSUCH"), Value::ofBool(false), Value::ofBool(false)});
    CHECK_FALSE(b.ignoreAlpha);
    script::Args none;
    CHECK_FALSE(engine::buttonCallRiwc(b, e.ctx, "GETSTD", none, r));
}

TEST_CASE("riwc CMC_Database::select 0x10064840: the cursor set, no bounds test") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_saves_riwc_runners";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().put("t/riwcrows.txt", "a|1\r\nb|2\r\nc|3");
    Env e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=OBJ<STRING>,ARG<STRING>", "OBJECT=DB", "DB:TYPE=DATABASE",
           "DB:MODEL=ST"});
    e.run("DB^LOAD(\"$t\\riwcrows.txt\")");
    auto& db = e.obj<objects::Database>("DB");
    REQUIRE(db.rows.size() == 3);
    engine::databaseSelectRiwc(db, 2);
    CHECK(db.cursor == 2);
    e.run("ST^SET(\"DB_CURSOR\")");
    CHECK(e.run("[ST|OBJ]").s == "c");
    // outside the rows: +0x5c is set before the unchecked read (strict stops there), nothing mapped
    engine::databaseSelectRiwc(db, 7);
    CHECK(db.cursor == 7);
    e.run("ST^SET(\"DB_CURSOR\")");
    CHECK(e.run("[ST|OBJ]").s == "c");
    engine::databaseSelectRiwc(db, -1);
    CHECK(db.cursor == -1);
    // rikn / rikwa: an index outside is ignored, the cursor stays
    db.cursor = 1;
    db.select(7);
    CHECK(db.cursor == 1);
    db.select(-1);
    CHECK(db.cursor == 1);
    // next / prev go through select, as both dlls' do (N inlined)
    db.next();
    CHECK(db.cursor == 2);
    db.next();
    CHECK(db.cursor == 0);
    db.prev();
    CHECK(db.cursor == 2);
    e.run("ST^SET(\"DB_CURSOR\")");
    CHECK(e.run("[ST|OBJ]").s == "c");
}

TEST_CASE("riwc CMC_Double::convert 0x100674c0: _ftol, truncation and xp's low dword") {
    CHECK(engine::doubleToIntRiwc(2.5) == 2);
    CHECK(engine::doubleToIntRiwc(2.7) == 2);
    CHECK(engine::doubleToIntRiwc(-2.5) == -2);
    CHECK(engine::doubleToIntRiwc(-2.7) == -2);
    CHECK(engine::doubleToIntRiwc(0.49) == 0);
    // past the int range, inside the int64 one: the low dword
    CHECK(engine::doubleToIntRiwc(3000000000.0) == (int)(uint32_t)3000000000u);
    CHECK(engine::doubleToIntRiwc(4294967301.0) == 5);
    // nan, infinities, past the int64 range: the indefinite's low dword
    CHECK(engine::doubleToIntRiwc(std::numeric_limits<double>::quiet_NaN()) == 0);
    CHECK(engine::doubleToIntRiwc(std::numeric_limits<double>::infinity()) == 0);
    CHECK(engine::doubleToIntRiwc(1e30) == 0);
    // rikn / rikwa (the running row): half away from zero
    CHECK(Value::ofDbl(2.5).toInt() == 3);
    CHECK(Value::ofDbl(2.7).toInt() == 3);
    CHECK(Value::ofDbl(-2.5).toInt() == -3);
}

TEST_CASE("riwc CMC_Variable::resolve 0x100b5f50: '-' or a digit first makes a number") {
    CHECK(engine::literalIsNumberRiwc("12"));
    CHECK(engine::literalIsNumberRiwc("1abc"));
    CHECK(engine::literalIsNumberRiwc("-x"));
    CHECK(engine::literalIsNumberRiwc("-"));
    CHECK(engine::literalIsNumberRiwc("0.5"));
    CHECK_FALSE(engine::literalIsNumberRiwc(""));
    CHECK_FALSE(engine::literalIsNumberRiwc("abc"));
    CHECK_FALSE(engine::literalIsNumberRiwc("+1"));
    CHECK_FALSE(engine::literalIsNumberRiwc(".5"));
    CHECK_FALSE(engine::literalIsNumberRiwc("TRUE"));
    // rikn / rikwa: isNumber of the whole text
    CHECK_FALSE(script::isNumberLiteral("1abc"));
    CHECK_FALSE(script::isNumberLiteral("-x"));
    CHECK(script::resolveLiteral("1abc").type == script::VType::Str);
}

TEST_CASE("riwc CMC_Variable_Runner::arcTanEX 0x100b7e40: fpatan times 57.29577950560105") {
    Env e({"OBJECT=D", "D:TYPE=DOUBLE", "D:VALUE=0"});
    auto& d = e.obj<objects::Variable>("D");
    auto call = [&](script::Args a) {
        Value r;
        REQUIRE(engine::variableCallRiwc(d, "ARCTANEX", a, r));
        CHECK(bitsOf(d.readDbl()) == bitsOf(r.d));
        return r.d;
    };
    const double k = 57.29577950560105;
    uint64_t kb;
    std::memcpy(&kb, &k, 8);
    CHECK(kb == 0x404ca5dc1a53b118ull);
    // pi/4 at 64 bits times k, rounded once to a double
    const objects::x87::DD q = objects::x87::round64({0.7853981633974483, 3.061616997868383e-17});
    const objects::x87::DD p = objects::x87::mul(q, {k, 0.0});
    CHECK(bitsOf(call({Value::ofDbl(1.0), Value::ofDbl(1.0)})) == bitsOf(p.h + p.l));
    // within an ulp of the plain double product
    for (double y : {1.0, -1.0, 0.3, 123.25, -7.5}) {
        for (double x : {1.0, -2.0, 0.001, 55.0}) {
            double want = std::atan2(y, x) * k;
            if (want < 0) want += 360.0;
            const double got = call({Value::ofDbl(y), Value::ofDbl(x)});
            CHECK(std::fabs(got - want) <= std::ldexp(1.0, std::ilogb(std::fabs(want)) - 51));
        }
    }
    // the zero keeps no sign problem: atan2(0, 1) is 0, atan2(-0, -1) is -pi: 360 added
    CHECK(call({Value::ofDbl(0.0), Value::ofDbl(1.0)}) == 0.0);
    // two infinities: fpatan gives pi/4, msvcr80's _CIatan2 (the shared path) the indefinite
    CHECK(std::fabs(call({Value::ofDbl(INFINITY), Value::ofDbl(INFINITY)}) - 45.0) < 1e-6);
    CHECK(std::fabs(call({Value::ofDbl(INFINITY), Value::ofDbl(-INFINITY)}) - 135.0) < 1e-6);
    CHECK(std::fabs(call({Value::ofDbl(-INFINITY), Value::ofDbl(INFINITY)}) - 315.0) < 1e-6);
    const Value sh = e.shared("D", "ARCTANEX", {Value::ofDbl(INFINITY), Value::ofDbl(INFINITY)});
    CHECK(std::isnan(sh.d));
    // atan2(1, 0): 90 * pi / 3.141592654, just under 90; the shared one rounds the fmul and the fdiv apart
    const double ninety = call({Value::ofDbl(1.0), Value::ofDbl(0.0)});
    CHECK(ninety < 90.0);
    CHECK(ninety > 89.9999999);
    // a third argument: _ftol(it + angle) % 360, truncated
    CHECK(call({Value::ofDbl(1.0), Value::ofDbl(0.0), Value::ofDbl(300.5)}) == 30.0);
    CHECK(call({Value::ofDbl(1.0), Value::ofDbl(1.0), Value::ofDbl(-500.0)}) == (double)((-455) % 360));
    // under two arguments: null
    Value r;
    script::Args one{Value::ofDbl(1.0)};
    REQUIRE(engine::variableCallRiwc(d, "ARCTANEX", one, r));
    CHECK(r.isNull());
}

TEST_CASE("riwc CMC_Variable_Runner::get 0x100b7080: the variable itself unless a STRING with arguments") {
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=5", "OBJECT=D", "D:TYPE=DOUBLE", "D:VALUE=1.5", "OBJECT=S",
           "S:TYPE=STRING", "S:VALUE=hello"});
    for (const char* n : {"I", "D", "S"}) {
        auto& v = e.obj<objects::Variable>(n);
        script::Args none;
        Value r;
        REQUIRE(engine::variableCallRiwc(v, "GET", none, r));
        CHECK(r.var == &v);
        CHECK(r.equals(v.value()));
        // rikn / rikwa: a copy, no object behind it
        const Value s = e.shared(n, "GET", {});
        CHECK(s.var == nullptr);
        CHECK(s.equals(v.value()));
    }
    // a STRING with arguments: the shared code, the same in both
    auto& s = e.obj<objects::Variable>("S");
    script::Args a{Value::ofInt(1), Value::ofInt(3)};
    Value r;
    CHECK_FALSE(engine::variableCallRiwc(s, "GET", a, r));
    // an INTEGER with arguments: still the object
    auto& i = e.obj<objects::Variable>("I");
    REQUIRE(engine::variableCallRiwc(i, "GET", a, r));
    CHECK(r.var == &i);
    CHECK(r.i == 5);
}

TEST_CASE("riwc CMC_Variable_Runner::clamp 0x100b7b50: a nan in the upper compare gives hi") {
    Env e({"OBJECT=D", "D:TYPE=DOUBLE", "D:VALUE=0", "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=7"});
    auto& d = e.obj<objects::Variable>("D");
    const double nan = std::numeric_limits<double>::quiet_NaN();
    auto clamp = [&](double x, double lo, double hi) {
        d.writeDbl(x);
        script::Args a{Value::ofDbl(lo), Value::ofDbl(hi)};
        Value r;
        REQUIRE(engine::variableCallRiwc(d, "CLAMP", a, r));
        CHECK(bitsOf(d.readDbl()) == bitsOf(r.d));
        return r.d;
    };
    CHECK(clamp(5.0, 1.0, 3.0) == 3.0);
    CHECK(clamp(-5.0, 1.0, 3.0) == 1.0);
    CHECK(clamp(2.0, 1.0, 3.0) == 2.0);
    CHECK(clamp(1.0, 1.0, 3.0) == 1.0);
    CHECK(clamp(3.0, 1.0, 3.0) == 3.0);
    // the object a nan: lo's compare is unordered (on to hi's), hi's too: hi
    CHECK(clamp(nan, 1.0, 3.0) == 3.0);
    // hi a nan: hi; lo a nan: hi's compare decides
    CHECK(std::isnan(clamp(2.0, 1.0, nan)));
    CHECK(clamp(2.0, nan, 3.0) == 2.0);
    CHECK(clamp(5.0, nan, 3.0) == 3.0);
    // rikn / rikwa keep the nan
    d.writeDbl(nan);
    CHECK(std::isnan(e.shared("D", "CLAMP", {Value::ofDbl(1.0), Value::ofDbl(3.0)}).d));
    // the INTEGER path is the shared one
    auto& i = e.obj<objects::Variable>("I");
    script::Args a{Value::ofInt(1), Value::ofInt(3)};
    Value r;
    CHECK_FALSE(engine::variableCallRiwc(i, "CLAMP", a, r));
}

TEST_CASE("riwc CMC_Database::select 0x10064840 on an empty table: what next 0x10064870 asks for") {
    Env e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=OBJ<STRING>", "OBJECT=DB", "DB:TYPE=DATABASE", "DB:MODEL=ST"});
    auto& db = e.obj<objects::Database>("DB");
    REQUIRE(db.rows.empty());
    // next: +0x5c 0 is not count - 1 (-1), so select(1): rows[1] read past an empty vector (strict stops)
    engine::databaseSelectRiwc(db, db.cursor + 1);
    CHECK(db.cursor == 1);
}

namespace {
struct FakeUpdate : engine::SceneUpdateRiwc {
    bool needs = false;
    int upgrades = 0, progress = 0;
    bool needsUpgrade() override { return needs; }
    int getUpgradeProgress() override { return progress; }
    void upgrade() override { upgrades++; }
};
}

TEST_CASE("riwc CMC_Application_Runner upgrade 0x10046610 / needsUpgrade 0x10046680: through +0x130") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines({
        "OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP", "APP:STARTWITH=EP",
        "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=A", "EP:STARTWITH=A",
        "OBJECT=A", "A:TYPE=SCENE",
    });
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    engine::SceneBase* a = app->subs[0]->subs[0];
    auto appIfc = std::make_shared<FakeUpdate>();
    auto aIfc = std::make_shared<FakeUpdate>();
    app->updateIfc = appIfc;
    a->updateIfc = aIfc;
    Value r;
    script::Args none;
    // no argument: the application's own interface
    appIfc->needs = true;
    REQUIRE(engine::applicationCallRiwc(*app, "NEEDSUPGRADE", none, r));
    CHECK(r.type == script::VType::Bool);
    CHECK(r.b == 1);
    REQUIRE(engine::applicationCallRiwc(*app, "UPGRADE", none, r));
    CHECK(r.isNull());
    CHECK(appIfc->upgrades == 1);
    // a scene name: getScene through the episode to A, A's interface
    script::Args na{Value::ofStr("A")};
    REQUIRE(engine::applicationCallRiwc(*app, "NEEDSUPGRADE", na, r));
    CHECK(r.b == 0);
    aIfc->needs = true;
    REQUIRE(engine::applicationCallRiwc(*app, "NEEDSUPGRADE", na, r));
    CHECK(r.b == 1);
    REQUIRE(engine::applicationCallRiwc(*app, "UPGRADE", na, r));
    CHECK(aIfc->upgrades == 1);
    CHECK(appIfc->upgrades == 1);
    // getScene is case sensitive; no scene: upgrade does nothing, needsUpgrade the unset bool
    script::Args nb{Value::ofStr("a")};
    REQUIRE(engine::applicationCallRiwc(*app, "UPGRADE", nb, r));
    CHECK(aIfc->upgrades == 1);
    REQUIRE(engine::applicationCallRiwc(*app, "NEEDSUPGRADE", nb, r));
    CHECK(r.type == script::VType::Bool);
    CHECK(r.b == 0);
    // getUpgradeProgress 0x10046710: vt 0x20, no run case
    aIfc->progress = 42;
    CHECK(engine::applicationGetUpgradeProgressRiwc(*app, na).i == 42);
    // the episode's own name finds the episode, whose +0x130 is null: a call through null (guarded: nothing)
    script::Args ne{Value::ofStr("EP")};
    REQUIRE(engine::applicationCallRiwc(*app, "UPGRADE", ne, r));
    CHECK(r.isNull());
    // other names stay the shared handler's
    CHECK_FALSE(engine::applicationCallRiwc(*app, "EXIT", none, r));
    app->updateIfc = nullptr;
    a->updateIfc = nullptr;
}

TEST_CASE("riwc getRunner 0x1009a630 / initialize 0x10099970: no GrBuffer, no Internet runner") {
    CHECK(engine::gameRiwc.noGrBufferInternet);
    CHECK_FALSE(engine::gameRikn.noGrBufferInternet);
    CHECK_FALSE(engine::gameRikwa.noGrBufferInternet);
}

TEST_CASE("CButton::Set: +0xa0 (the second argument, 0 from every caller) to the hotspot's +0x10 with a graphic") {
    Env e({"OBJECT=B", "B:TYPE=BUTTON", "OBJECT=IMG", "IMG:TYPE=IMAGE"});
    auto& b = e.obj<objects::Button>("B");
    int marker = 0;
    b.parent = &marker;
    // no graphic: +0xa0 written, the hotspot left
    b.setStd(nullptr, true, false);
    CHECK(b.setArg == nullptr);
    CHECK(b.parent == &marker);
    gfx::Drawable* g = objects::graphicsObject(&e.scene, "IMG");
    REQUIRE(g);
    e.shared("B", "SETSTD", {Value::ofStr("IMG")});
    CHECK(b.gfxStd == g);
    CHECK(b.parent == nullptr);
    // riwc's setStd takes the same Set
    b.parent = &marker;
    script::Args a{Value::ofStr("IMG"), Value::ofBool(true)};
    Value r;
    REQUIRE(engine::buttonCallRiwc(b, e.ctx, "SETSTD", a, r));
    CHECK(b.parent == nullptr);
}
