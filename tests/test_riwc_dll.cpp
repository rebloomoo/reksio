// riwc's own BlooMooDLL.dll handlers (engine/game_riwc.h), driven directly: the riwc row is not a game that runs
// yet. each case checks the riwc path against what RiWC-Patched/BlooMooDLL.dll does and, where they differ, that
// the shared (rikn / rikwa) handler still does the other thing
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/scene.h"
#include "objects/animo.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "objects/msvcr80_sincos.h"
#include "objects/variable.h"
#include "objects/x87_math.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/methodids.h"

#include <cmath>
#include <cstring>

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
};

uint64_t bitsOf(double d) {
    uint64_t u;
    std::memcpy(&u, &d, 8);
    return u;
}
}

TEST_CASE("riwc profile: the row's hooks, and no other game's row has them") {
    CHECK(std::string(engine::gameRiwc.key) == "riwc");
    CHECK(engine::gameRiwc.runnerOverride != nullptr);
    CHECK(engine::gameRiwc.runnerLacks != nullptr);
    CHECK(engine::gameRikn.runnerOverride == nullptr);
    CHECK(engine::gameRikn.runnerLacks == nullptr);
    CHECK(engine::gameRikwa.runnerOverride == nullptr);
    CHECK(engine::gameRikwa.runnerLacks == nullptr);
    // launchable: setGame knows it (the running game goes back after)
    const engine::GameProfile* was = &engine::game();
    CHECK(engine::setGame("riwc"));
    CHECK(&engine::game() == &engine::gameRiwc);
    engine::swapGame(was);
}

TEST_CASE("riwc sind 0x100b7f10 / cosd 0x100b7f70: fmul by the float constant, fsin / fcos, a double") {
    Env e({"OBJECT=D", "D:TYPE=DOUBLE", "D:VALUE=0"});
    auto& d = e.obj<objects::Variable>("D");
    for (double deg : {30.0, 45.0, 90.0, -137.25, 1234.5, 0.001}) {
        script::Args a{Value::ofDbl(deg)};
        Value r;
        REQUIRE(engine::variableCallRiwc(d, "SINUS", a, r));
        const double rad = deg * (double)0.017453292f;
        objects::x87::DD s, c;
        objects::msvcr80::x87SinCos(rad, s, c);
        CHECK(bitsOf(r.d) == bitsOf(objects::msvcr80::fstDouble(s)));
        CHECK(bitsOf(d.readDbl()) == bitsOf(r.d));
        // within an ulp of the host's sin of the same product
        CHECK(std::fabs(r.d - std::sin(rad)) <= std::ldexp(1.0, std::ilogb(std::fabs(r.d)) - 52));
        REQUIRE(engine::variableCallRiwc(d, "COSINUS", a, r));
        CHECK(bitsOf(r.d) == bitsOf(objects::msvcr80::fstDouble(c)));
    }
    // sin 30 degrees: riwc keeps a double, rikn / rikwa round through float
    script::Args a{Value::ofDbl(30.0)};
    Value r;
    REQUIRE(engine::variableCallRiwc(d, "SINUS", a, r));
    const Value s = e.shared("D", "SINUS", {Value::ofDbl(30.0)});
    CHECK(s.d == (double)(float)s.d);
    CHECK(r.d != (double)(float)r.d);
    // a product from 2^63 up: fsin leaves its operand (c2 set), there is no crt reduction around it
    script::Args big{Value::ofDbl(1e21)};
    REQUIRE(engine::variableCallRiwc(d, "SINUS", big, r));
    CHECK(r.d == 1e21 * (double)0.017453292f);
    // an infinity: the indefinite
    script::Args inf{Value::ofDbl(INFINITY)};
    REQUIRE(engine::variableCallRiwc(d, "COSINUS", inf, r));
    CHECK(bitsOf(r.d) == 0xfff8000000000000ull);
}

TEST_CASE("riwc length 0x100b7c90: y * y to a float, x * x as a double, fadd, fsqrt to a double") {
    Env e({"OBJECT=D", "D:TYPE=DOUBLE", "D:VALUE=0", "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0", "OBJECT=S",
           "S:TYPE=STRING", "S:VALUE=abcd"});
    auto& d = e.obj<objects::Variable>("D");
    script::Args a{Value::ofDbl(3.0), Value::ofDbl(4.0)};
    Value r;
    REQUIRE(engine::variableCallRiwc(d, "LENGTH", a, r));
    CHECK(r.d == 5.0);
    for (auto [x, y] : {std::pair{0.1, 0.2}, {1.7, -2.9}, {123.456, 0.001}, {1e-3, 7.25}}) {
        script::Args b{Value::ofDbl(x), Value::ofDbl(y)};
        REQUIRE(engine::variableCallRiwc(d, "LENGTH", b, r));
        const float yy = (float)(y * y);
        CHECK(bitsOf(r.d) == bitsOf(std::sqrt(x * x + (double)yy)));
        CHECK(bitsOf(d.readDbl()) == bitsOf(r.d));
    }
    // 0.1, 0.2: rikn / rikwa's float result differs from riwc's double
    script::Args b{Value::ofDbl(0.1), Value::ofDbl(0.2)};
    REQUIRE(engine::variableCallRiwc(d, "LENGTH", b, r));
    const Value s = e.shared("D", "LENGTH", {Value::ofDbl(0.1), Value::ofDbl(0.2)});
    CHECK(s.d != r.d);
    // an INTEGER takes the same path; a STRING's length stays the shared handler's
    auto& i = e.obj<objects::Variable>("I");
    REQUIRE(engine::variableCallRiwc(i, "LENGTH", a, r));
    CHECK(r.d == 5.0);
    auto& str = e.obj<objects::Variable>("S");
    CHECK_FALSE(engine::variableCallRiwc(str, "LENGTH", a, r));
    // a handler riwc shares (sqrt has its own since riwcsweep4)
    CHECK_FALSE(engine::variableCallRiwc(d, "LOG", a, r));
}

TEST_CASE("riwc array insertAt / removeAt / changeAt: no check in the handlers") {
    Env e({"OBJECT=A", "A:TYPE=ARRAY"});
    auto& arr = e.obj<objects::Array>("A");
    arr.items = {Value::ofInt(1), Value::ofInt(2)};
    Value r;
    // i == size appends (rikn / rikwa skip it)
    script::Args ins{Value::ofInt(2), Value::ofInt(9)};
    REQUIRE(engine::arrayCallRiwc(arr, "INSERTAT", ins, r));
    REQUIRE(arr.items.size() == 3);
    CHECK(arr.items[2].i == 9);
    script::Args ins0{Value::ofInt(0), Value::ofInt(7)};
    REQUIRE(engine::arrayCallRiwc(arr, "INSERTAT", ins0, r));
    CHECK(arr.items[0].i == 7);
    CHECK(arr.items.size() == 4);
    // changeAt at size or above: nothing; inside: replaced
    script::Args chg{Value::ofInt(4), Value::ofInt(5)};
    REQUIRE(engine::arrayCallRiwc(arr, "CHANGEAT", chg, r));
    CHECK(arr.items.size() == 4);
    script::Args chg1{Value::ofInt(1), Value::ofStr("x")};
    REQUIRE(engine::arrayCallRiwc(arr, "CHANGEAT", chg1, r));
    CHECK(arr.items[1].toStr() == "x");
    // removeAt inside
    script::Args rem{Value::ofInt(0)};
    REQUIRE(engine::arrayCallRiwc(arr, "REMOVEAT", rem, r));
    CHECK(arr.items.size() == 3);
    CHECK(arr.items[0].toStr() == "x");
    CHECK_FALSE(engine::arrayCallRiwc(arr, "GET", rem, r));
    // the shared handler still leaves i == size alone
    e.shared("A", "INSERTAT", {Value::ofInt(3), Value::ofInt(1)});
    CHECK(arr.items.size() == 3);
    // past size (CXArray::insertAt 0x100eb020): slot 9 stored, the count + 1, the slot [3] counted (the old last
    // pointer REMOVEAT left there)
    const engine::GameProfile* was = engine::swapGame(&engine::gameRiwc);
    script::Args insFar{Value::ofInt(9), Value::ofInt(1)};
    REQUIRE(engine::arrayCallRiwc(arr, "INSERTAT", insFar, r));
    CHECK(arr.items.size() == 4);
    CHECK(arr.items[3].i == arr.items[2].i);
    engine::swapGame(was);
}

TEST_CASE("riwc animo setOpacity 0x1003e450 / isPlaying 0x1003cdc0") {
    Env e({"OBJECT=AN", "AN:TYPE=ANIMO"});
    auto& an = e.obj<objects::Animo>("AN");
    // the handlers are the shared code's under riwc's row (animoOpacityNoMod, animoIsPlayingByName; ric's too)
    const engine::GameProfile* was = engine::swapGame(&engine::gameRiwc);
    e.shared("AN", "SETOPACITY", {Value::ofInt(300)});
    CHECK(an.opacity == (uint8_t)300);
    // not playing: false whatever the argument
    CHECK_FALSE(e.shared("AN", "ISPLAYING", {Value::ofInt(0)}).toBool());
    engine::swapGame(was);
    e.shared("AN", "SETOPACITY", {Value::ofInt(300)});
    CHECK(an.opacity == (uint8_t)(300 % 257));
}

TEST_CASE("riwc text setPosition 0x100b2a50: SetPosition(x, x), the justify rect stays") {
    Env e({"OBJECT=T", "T:TYPE=TEXT", "T:RECT=0,0,100,20"});
    auto& t = e.obj<objects::Text>("T");
    const gfx::Rect before = t.rect;
    Value r;
    script::Args a{Value::ofInt(10), Value::ofInt(20)};
    REQUIRE(engine::textCallRiwc(t, "SETPOSITION", a, r));
    CHECK(t.posX == 10);
    CHECK(t.posY == 10);
    CHECK(t.rect.x0 == before.x0);
    CHECK(t.rect.y0 == before.y0);
    e.shared("T", "SETPOSITION", {Value::ofInt(10), Value::ofInt(20)});
    CHECK(t.rect.x0 == 10);
    CHECK(t.rect.y0 == 20);
}

TEST_CASE("riwc runner tables: the names riwc's prepareMthHashSets lack") {
    using objects::TAnimo;
    CHECK(engine::runnerLacksRiwc(TAnimo, "GETFPS"));
    CHECK(engine::runnerLacksRiwc(TAnimo, "ROTATERZ"));
    CHECK_FALSE(engine::runnerLacksRiwc(TAnimo, "PLAY"));
    CHECK(engine::runnerLacksRiwc(objects::TGroup, "CONTAINS"));
    CHECK(engine::runnerLacksRiwc(objects::TImage, "GETPRIORITY"));
    CHECK_FALSE(engine::runnerLacksRiwc(TAnimo, "GETPRIORITY"));
    CHECK(engine::runnerLacksRiwc(objects::TText, "SEARCH"));
    // CMC_Runner's 0x6c and 0x6d, on every type
    CHECK(engine::runnerLacksRiwc(TAnimo, "OVERIDESIGNALS"));
    CHECK(engine::runnerLacksRiwc(objects::TArray, "REMOVEBEHAVIOURFORCE"));
    CHECK(engine::runnerLacksRiwc(1, "LOWER"));
    CHECK_FALSE(engine::runnerLacksRiwc(1, "UPPER"));
}

TEST_CASE("riwc lacking names: a group sends them to its members, other objects give null") {
    Env e({"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=1", "OBJECT=J", "J:TYPE=INTEGER", "J:VALUE=5", "OBJECT=G",
           "G:TYPE=GROUP"});
    script::runText("G^ADD(\"I\",\"J\")", e.ctx);
    auto* g = e.scene.getObject("G");
    script::Args none;
    g->callLacking(e.ctx, "INC", none);
    CHECK(e.scene.getObject("I")->value().i == 2);
    CHECK(e.scene.getObject("J")->value().i == 6);
    CHECK(e.scene.getObject("I")->callLacking(e.ctx, "INC", none).isNull());
    CHECK(e.scene.getObject("I")->value().i == 2);
}

TEST_CASE("riwc application / scene initialize: the objects each one makes") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines({
        "OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP", "APP:STARTWITH=EP",
        "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=A", "EP:STARTWITH=A",
        "OBJECT=A", "A:TYPE=SCENE",
    });
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    // CMC_Application::initialize 0x10044240: RANDOM, NETSERVER, NETCLIENT; no SYSTEM, no CNVLOADER
    CHECK(engine::applicationInitRiwc(*app));
    CHECK(app->getObject("RANDOM"));
    CHECK(app->getObject("NETSERVER"));
    CHECK(app->getObject("NETCLIENT"));
    CHECK(app->getObject("SYSTEM") == nullptr);
    CHECK(app->getObject("CNVLOADER") == nullptr);
    // CMC_Scene::initialize 0x1009d080: each scene its own RANDOM, SYSTEM and CNVLOADER, in itself
    engine::SceneBase* a = app->subs[0]->subs[0];
    engine::sceneAfterCnvRiwc(*a);
    REQUIRE(a->getObject("CNVLOADER"));
    CHECK(a->getObject("CNVLOADER")->container() == a);
    CHECK(a->getObject("SYSTEM")->container() == a);
    CHECK(a->getObject("RANDOM"));
}
