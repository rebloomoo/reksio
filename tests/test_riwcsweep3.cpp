// riwcsweep3: riwc's halves of functions no riwc script reaches (and CMC_StructureParser::load, which its parser ctor
// reaches), each against RiWC-Patched/BlooMooDLL.dll; the riwc row is put in place for a case (engine::swapGame)
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <functional>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/scene.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/editbox.h"
#include "objects/msvcr80_sincos.h"
#include "objects/x87_math.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {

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
    return WIFSIGNALED(st);
}

struct AsGame {
    const engine::GameProfile* was;
    explicit AsGame(const engine::GameProfile& g) : was(engine::swapGame(&g)) {}
    ~AsGame() { engine::swapGame(was); }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
};

}

TEST_CASE("riwcsweep3: the riwc row has the hooks, rikn and rikwa do not") {
    CHECK(engine::gameRiwc.imageSlideComps == engine::imageSlideCompsRiwc);
    CHECK(engine::gameRiwc.joystickPosition == engine::joystickPositionRiwc);
    CHECK(engine::gameRiwc.parserAfterElement == engine::parserAfterElementRiwc);
    CHECK(engine::gameRiwc.editBoxDtorKeepsBox);
    CHECK(engine::gameRiwc.multiArrayStrideSecond);
    CHECK(engine::gameRiwc.scrollInvalidateAppends);
    CHECK(engine::gameRiwc.parserNoDemoRename);
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRikwa}) {
        CHECK(g->imageSlideComps == nullptr);
        CHECK(g->joystickPosition == nullptr);
        CHECK(g->parserAfterElement == nullptr);
        CHECK_FALSE(g->editBoxDtorKeepsBox);
        CHECK_FALSE(g->multiArrayStrideSecond);
        CHECK_FALSE(g->scrollInvalidateAppends);
        CHECK_FALSE(g->parserNoDemoRename);
    }
}

TEST_CASE("riwc CMC_Joystick_Runner::getPosition 0x1007f330: v * 0.012207217517357137, xp _ftol") {
    CHECK(engine::joystickPositionRiwc(0) == 0);
    CHECK(engine::joystickPositionRiwc(32767) == 399);
    CHECK(engine::joystickPositionRiwc(-1) == 0);
    CHECK(engine::joystickPositionRiwc(65535) == 800);
    // the one multiply against rikn's divide then multiply
    CHECK(engine::joystickPositionRiwc(-2147463987) == -26214560);
    CHECK((int)((double)-2147463987 / 65535.0 * 800.0) == -26214559);
}

TEST_CASE("riwc CMC_Image_Runner::getSlideComps 0x1007a4d0: fcos / fsin, times 0.8333333333333334") {
    const double k = 0.8333333333333334;
    const double c1 = objects::msvcr80::fstDouble(engine::fsinFcos(57.29577951307855, true));
    const double s1 = objects::msvcr80::fstDouble(engine::fsinFcos(57.29577951307855, false));
    // nothing is on the image: the first turn is the answer
    double a0 = 30.0, a1 = -12.5;
    int calls = 0;
    engine::imageSlideCompsRiwc(a0, a1, 3, 4, [](void* c, int, int) { ++*static_cast<int*>(c); return false; }, &calls);
    CHECK(calls == 1);
    CHECK(a0 == (s1 * -12.5 + c1 * 30.0) * k);
    CHECK(a1 == (c1 * -12.5 - s1 * 30.0) * k);
    // the multiply is not rikn's divide for every value
    // the fcos / fsin instruction against rikn's msvcr80 _CIcos / _CIsin of the same argument
    const double m1 = objects::msvcr80::fstDouble(
        objects::msvcr80::cosEntry(57.29577951307855, objects::x87::nowMxcsr(), objects::x87::nowCw()));
    // for this argument the two agree to the bit, and x * 0.8333333333333334 matched x / 1.2 on every value tried:
    // what is left of the split is xp's _ftol out of the int range
    CHECK(c1 == m1);
    // everything on the image: 90 rounds of two tests, the first vector kept
    double b0 = 1.0, b1 = 0.0;
    calls = 0;
    engine::imageSlideCompsRiwc(b0, b1, 0, 0, [](void* c, int, int) { ++*static_cast<int*>(c); return true; }, &calls);
    CHECK(calls == 180);
    // the second vector failing hands its own back
    double d0 = 100.0, d1 = 50.0;
    int n = 0;
    engine::imageSlideCompsRiwc(d0, d1, 0, 0, [](void* c, int, int) { return ++*static_cast<int*>(c) == 1; }, &n);
    const double c2 = objects::msvcr80::fstDouble(engine::fsinFcos(-57.29577951307855, true));
    const double s2 = objects::msvcr80::fstDouble(engine::fsinFcos(-57.29577951307855, false));
    CHECK(n == 2);
    CHECK(d0 == (s2 * 50.0 + c2 * 100.0) * k);
    CHECK(d1 == (c2 * 50.0 - s2 * 100.0) * k);
}

TEST_CASE("riwc CMC_MultiArray getIndex 0x100861d0 / getCoords 0x10086190 / validateSize 0x10086020: the second size") {
    auto run = [](const engine::GameProfile& g, bool& collide, bool& kept) {
        AsGame as(g);
        Env e({"OBJECT=M", "M:TYPE=MULTIARRAY", "M:DIMENSIONS=2"});
        auto& m = *dynamic_cast<objects::MultiArray*>(e.scene.getObject("M"));
        m.set({1, 1}, script::Value::ofInt(7));
        m.set({20, 0}, script::Value::ofInt(1));  // sizes 32, 16
        m.set({0, 1}, script::Value::ofInt(2));
        const script::Value* v = m.get({16, 0});
        collide = v && v->toInt() == 2;
        const script::Value* w = m.get({1, 1});
        kept = w && w->toInt() == 7;
    };
    bool collide = false, kept = false;
    run(engine::gameRiwc, collide, kept);
    CHECK(collide);  // riwc: (16, 0) and (0, 1) are both 16
    CHECK(kept);
    run(engine::gameRikn, collide, kept);
    CHECK_FALSE(collide);  // rikn: (0, 1) is 32
    CHECK(kept);
}

TEST_CASE("riwc CMC_StructureParser::load 0x100adf80: no DEMO renamed, the null application before an APPLICATION") {
    {
        AsGame as(engine::gameRiwc);
        engine::ManualClock clk;
        engine::Engine eng{&clk};
        auto def = script::parseCnvLines({"OBJECT=DEMO", "DEMO:TYPE=APPLICATION", "DEMO:EPISODES=E1", "OBJECT=E1",
                                          "E1:TYPE=EPISODE", "E1:SCENES=A", "OBJECT=A", "A:TYPE=SCENE"});
        auto app = engine::loadApplication(eng, def);
        REQUIRE(app);
        CHECK(app->name() == "DEMO");
    }
    // a scene before the APPLICATION: vt 0x11c through +0x14, still null
    CHECK(strictStops([] {
        AsGame as(engine::gameRiwc);
        engine::ManualClock clk;
        engine::Engine eng{&clk};
        auto def = script::parseCnvLines({"OBJECT=A", "A:TYPE=SCENE", "OBJECT=GAME", "GAME:TYPE=APPLICATION",
                                          "GAME:SCENES=A"});
        engine::loadApplication(eng, def);
    }));
    CHECK_FALSE(strictStops([] {
        AsGame as(engine::gameRiwc);
        engine::ManualClock clk;
        engine::Engine eng{&clk};
        auto def = script::parseCnvLines({"OBJECT=GAME", "GAME:TYPE=APPLICATION", "GAME:EPISODES=E1", "OBJECT=E1",
                                          "E1:TYPE=EPISODE", "E1:SCENES=A", "OBJECT=A", "A:TYPE=SCENE"});
        engine::loadApplication(eng, def);
    }));
    // rikn renames and steps nothing
    CHECK_FALSE(strictStops([] {
        AsGame as(engine::gameRikn);
        engine::ManualClock clk;
        engine::Engine eng{&clk};
        auto def = script::parseCnvLines({"OBJECT=A", "A:TYPE=SCENE", "OBJECT=DEMO", "DEMO:TYPE=APPLICATION",
                                          "DEMO:SCENES=A"});
        auto app = engine::loadApplication(eng, def);
        if (!app || app->name() != "GAME") std::abort();
    }));
}

TEST_CASE("riwc ~CMC_EditBox 0x1006bb80: the box stays in the unit's list, no notifier, until flush") {
    auto run = [](const engine::GameProfile& g, size_t& listed, size_t& kept) {
        AsGame as(g);
        Env e({"OBJECT=A", "A:TYPE=EDITBOX", "A:RECT=0,0,10,10", "OBJECT=B", "B:TYPE=EDITBOX", "B:RECT=0,20,10,30"});
        auto* a = dynamic_cast<objects::EditBox*>(e.scene.getObject("A"));
        auto* b = dynamic_cast<objects::EditBox*>(e.scene.getObject("B"));
        REQUIRE(a);
        REQUIRE(b);
        objects::EditBoxUnit* u = a->box()->unit();
        objects::EditBox6* bb = b->box();
        e.scene.removeObject(b);
        listed = u->boxes.size();
        kept = u->kept.size();
        if (kept) {
            CHECK(u->kept[0].get() == bb);
            CHECK(bb->notifiers.empty());
            CHECK(bb->owner == nullptr);
            u->flush();
            CHECK(u->kept.empty());
        }
    };
    size_t listed = 0, kept = 0;
    run(engine::gameRiwc, listed, kept);
    CHECK(listed == 2);
    CHECK(kept == 1);
    run(engine::gameRikn, listed, kept);
    CHECK(listed == 1);
    CHECK(kept == 0);
}
