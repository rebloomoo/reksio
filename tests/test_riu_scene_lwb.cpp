// riu-scene-lwB: PIKLIB71's CMC_Object table,
// CANVAS_OBSERVER's names, the scene's VERSION text, the inspector's lists
#include <doctest.h>

#include "engine/debugdlg_riu.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/game_scene_riu.h"
#include "engine/scene.h"
#include "objects/behaviour.h"
#include "objects/behaviourpairs_riu_risp.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/vector.h"
#include "script/cnv.h"
#include "script/xstring.h"

#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;
using objects::Container;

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

struct Env {
    Container scene{nullptr, "S", objects::TScene};
    objects::Behaviour* a;
    objects::Behaviour* b;
    objects::Vector* v;
    Env() {
        a = dynamic_cast<objects::Behaviour*>(scene.adopt(std::make_unique<objects::Behaviour>(&scene, "BA", "{}")));
        b = dynamic_cast<objects::Behaviour*>(scene.adopt(std::make_unique<objects::Behaviour>(&scene, "BB", "{}")));
        v = dynamic_cast<objects::Vector*>(scene.adopt(std::make_unique<objects::Vector>(&scene, nullptr)));
        v->setName("V");
    }
};
}

TEST_CASE("riu CHashtable 0x10027380 / 0x100273e0: sum hash, linear probe, get stops at the first key") {
    objects::RiuPairTable t;
    // "ONDONE" sums to 451 (slot 47), "ONSIGNAL" to 603 (slot 98)
    CHECK(objects::RiuPairTable::home("ONDONE") == 47);
    CHECK(objects::RiuPairTable::home("ONSIGNAL") == 98);
    t.put("ONSIGNAL", 0);
    t.put("ONDONE", 1);
    t.put("ONDONE", 2);
    CHECK(t.count == 3);
    CHECK(t.get("ONDONE") == 1);
    CHECK(t.get("ONINIT") == -1);
    CHECK(t.slotKeys() == std::vector<std::string>{"ONDONE", "ONDONE", "ONSIGNAL"});
    CHECK(t.order == std::vector<int>{0, 1, 2});
    CHECK(t.first() == 1);
    CHECK(t.next() == 2);
    CHECK(t.next() == 0);
}

TEST_CASE("riu CMC_Object::clone 0x1005faa0: slot order keys with put order values") {
    RiuScope rs;
    Env e;
    e.v->addHandler("ONSIGNAL", e.a, {}, nullptr, 0);
    e.v->addHandler("ONDONE", e.b, {}, nullptr, 0);
    REQUIRE(e.v->handlersFor("ONSIGNAL"));
    CHECK((*e.v->handlersFor("ONSIGNAL"))[0].beh == e.a);
    e.v->makeClones(1);
    auto* c = e.scene.getObject("V_1");
    REQUIRE(c);
    // getKeys gives ONDONE (slot 47) before ONSIGNAL (98); the values are in put order: ONSIGNAL's pair first
    REQUIRE(c->handlersFor("ONDONE"));
    REQUIRE(c->handlersFor("ONSIGNAL"));
    CHECK((*c->handlersFor("ONDONE"))[0].beh == e.a);
    CHECK((*c->handlersFor("ONSIGNAL"))[0].beh == e.b);
}

TEST_CASE("riu CMC_Object::clone 0x1005faa0: ONINIT's key skips the value at its index") {
    RiuScope rs;
    Env e;
    // ONINIT sums to 465 (slot 61): slot order ONDONE, ONINIT, ONSIGNAL; put order ONSIGNAL, ONINIT, ONDONE
    e.v->addHandler("ONSIGNAL", e.a, {}, nullptr, 0);
    e.v->addHandler("ONINIT", e.b, {}, nullptr, 0);
    e.v->addHandler("ONDONE", e.b, {}, nullptr, 0);
    e.v->makeClones(1);
    auto* c = e.scene.getObject("V_1");
    REQUIRE(c);
    CHECK(!c->handlersFor("ONINIT"));
    REQUIRE(c->handlersFor("ONDONE"));
    CHECK((*c->handlersFor("ONDONE"))[0].beh == e.a);
    REQUIRE(c->handlersFor("ONSIGNAL"));
    CHECK((*c->handlersFor("ONSIGNAL"))[0].beh == e.b);
}

TEST_CASE("riu CMC_Object::addBehaviour 0x1005f2a0: a second add leaves the deleted pair first") {
    RiuScope rs;
    Env e;
    e.v->addHandler("ONDONE", e.a, {}, nullptr, 0);
    e.v->addHandler("ONDONE", e.b, {}, nullptr, 0);
    REQUIRE(e.v->handlersFor("ONDONE"));
    CHECK((*e.v->handlersFor("ONDONE"))[0].beh == e.a);
    CHECK(strictStops([&] { e.v->onSignal("ONDONE"); }));
}

TEST_CASE("riu CMC_CanvasObserver's six names 0x10044490") {
    RiuScope rs;
    Container scene{nullptr, "S", objects::TScene};
    objects::CanvasObserver o(&scene, "O");
    CHECK(o.signalNames() == std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONINITIALUPDATE", "ONUPDATE",
                                                      "ONUPDATED"});
}

TEST_CASE("riu the scene's VERSION object 0x100a18e0 / 0x100a1ae0, the inspector's list 0x100a2030") {
    RiuScope rs;
    Container scene{nullptr, "S", objects::TScene};
    auto* b = dynamic_cast<objects::Behaviour*>(scene.adopt(std::make_unique<objects::Behaviour>(&scene, "B", "{X^A();Y^B();}")));
    auto texts = engine::debugBehaviourRiu(*b);
    CHECK(texts.name == "B");
    CHECK(texts.code == "X^A()\rY^B()\r");
    CHECK(engine::debugObjectListRiu(&scene, 13) == std::vector<objects::Object*>{b});
    CHECK(engine::debugObjectListRiu(&scene, 5).empty());
}
