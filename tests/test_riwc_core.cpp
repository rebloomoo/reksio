// riwc's core rows (the "core" area): CMC_Object's behaviour table, the scene, episode
// and application start-up, CCommandLine6, CXTimer, CXString::toString(double), CMElementsLoader::load. the riwc
// row is put in place for a case (engine::swapGame) and the shared row checked against it where they differ
#include <doctest.h>

#include "engine/cmdline.h"
#include "engine/dllmisc.h"
#include "engine/engine.h"
#include "engine/timers.h"
#include "script/xstring.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/scene.h"
#include "engine/sceneupdate_riwc.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;
using objects::Container;
using objects::Object;
using script::Value;

namespace {
// the riwc row for one case, the one before put back after
struct RiwcScope {
    const engine::GameProfile* was;
    RiwcScope() : was(engine::swapGame(&engine::gameRiwc)) {}
    ~RiwcScope() { engine::swapGame(was); }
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
    std::string log() { return run("LOG^GET()").s; }
};

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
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

const std::vector<std::string> kBehs = {
    "OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=V", "V:TYPE=STRING",
    "OBJECT=H1", "H1:TYPE=BEHAVIOUR", "H1:CODE={LOG^SET([LOG+\"1\"]);}",
    "OBJECT=H2", "H2:TYPE=BEHAVIOUR", "H2:CODE={LOG^SET([LOG+\"2\"]);}",
    "OBJECT=H3", "H3:TYPE=BEHAVIOUR", "H3:CODE={LOG^SET([LOG+\"3\"]);V^REMOVEBEHAVIOUR(\"ONSIGNAL$A\");}",
};
}

TEST_CASE("riwc CMC_Object::addBehaviour 0x1008ce40: one pair per signal, the last one added") {
    {
        RiwcScope r;
        Env e(kBehs);
        e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$A\",\"H1\")");
        e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$A\",\"H2\")");
        Object* v = e.scene.getObject("V");
        REQUIRE(v->handlersFor("ONSIGNAL^A"));
        CHECK(v->handlersFor("ONSIGNAL^A")->size() == 1);
        CHECK(v->onSignal("ONSIGNAL^A"));
        CHECK(e.log() == "2");
        // flags[-1] for a name outside the list, as in rikn
        CHECK(strictStops([&] { e.run("V^ADDBEHAVIOUR(\"ONNOTHING\",\"H1\")"); }));
    }
    // rikn with OVERIDESIGNALS off keeps both in the signal's vector
    Env e(kBehs);
    e.run("V^OVERIDESIGNALS(FALSE)");
    e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$A\",\"H1\")");
    e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$A\",\"H2\")");
    CHECK(e.scene.getObject("V")->onSignal("ONSIGNAL^A"));
    CHECK(e.log() == "12");
}

TEST_CASE("riwc CMC_Object::onSignal 0x1008c3b0: true for a pair, whatever its behaviour did to it") {
    {
        RiwcScope r;
        Env e(kBehs);
        e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$A\",\"H3\")");
        Object* v = e.scene.getObject("V");
        // H3 removes its own pair: the signal still answers true, and once more false
        CHECK(v->onSignal("ONSIGNAL^A"));
        CHECK(e.log() == "3");
        CHECK_FALSE(v->onSignal("ONSIGNAL^A"));
        CHECK_FALSE(v->onSignal("ONSIGNAL^B"));
    }
    // rikn: true only when the list still has entries after the loop
    Env e(kBehs);
    e.run("V^ADDBEHAVIOUR(\"ONSIGNAL$A\",\"H3\")");
    CHECK_FALSE(e.scene.getObject("V")->onSignal("ONSIGNAL^A"));
}

TEST_CASE("riwc CMC_Object::removeBehaviour 0x1008d0a0: the signal's pair, whoever attached it") {
    {
        RiwcScope r;
        Env e(kBehs);
        Object* v = e.scene.getObject("V");
        Container other{nullptr, "O", objects::TScene};
        v->addHandler("ONSIGNAL^A", dynamic_cast<objects::Behaviour*>(e.scene.getObject("H1")), {}, &other);
        e.run("V^REMOVEBEHAVIOUR(\"ONSIGNAL$A\")");
        CHECK(v->handlersFor("ONSIGNAL^A") == nullptr);
        CHECK_FALSE(v->onSignal("ONSIGNAL^A"));
    }
    // rikn: only what the runner's container attached goes
    Env e(kBehs);
    Object* v = e.scene.getObject("V");
    Container other{nullptr, "O", objects::TScene};
    v->addHandler("ONSIGNAL^A", dynamic_cast<objects::Behaviour*>(e.scene.getObject("H1")), {}, &other);
    e.run("V^REMOVEBEHAVIOUR(\"ONSIGNAL$A\")");
    REQUIRE(v->handlersFor("ONSIGNAL^A"));
    CHECK(v->handlersFor("ONSIGNAL^A")->size() == 1);
}

TEST_CASE("riwc CMC_Object::onSignal(name, params) 0x1008c480: the pair's params swapped in and back") {
    RiwcScope r;
    Env e({"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=V", "V:TYPE=STRING", "OBJECT=H", "H:TYPE=BEHAVIOUR",
           "H:CODE={LOG^SET([LOG+$1]);}"});
    Object* v = e.scene.getObject("V");
    v->addHandler("ONSIGNAL^A", dynamic_cast<objects::Behaviour*>(e.scene.getObject("H")), {"x"});
    CHECK(v->onSignal("ONSIGNAL^A", std::vector<std::string>{"y"}));
    CHECK(e.log() == "y");
    CHECK(v->handlersFor("ONSIGNAL^A")->at(0).params == std::vector<std::string>{"x"});
    CHECK_FALSE(v->onSignal("ONSIGNAL^B", std::vector<std::string>{"y"}));
}

TEST_CASE("riwc CMC_Object::initializeBehaviours 0x1008c6d0: no CLASS prefix on an inline behaviour") {
    RiwcScope r;
    Env e({"OBJECT=V", "V:TYPE=STRING"});
    Container cls{nullptr, "K", objects::TClass};
    cls.setEngine(&e.eng);
    auto f = script::parseCnvLines({"OBJECT=W", "W:TYPE=STRING", "W:ONINIT={}"});
    Object* v = e.scene.getObject("V");
    v->initHandlers(&cls, f.find("W"));
    CHECK(cls.getObject("beh_V_ONINIT") != nullptr);
    CHECK(cls.getObject("beh_K_V_ONINIT") == nullptr);
}

TEST_CASE("riwc CMC_Scene::getBehavioursList 0x1009be10: ONUPGRADED, and the application has the scene's list") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION", "OBJECT=A", "A:TYPE=SCENE"});
    engine::Scene shared(eng, def.find("A"));
    CHECK(shared.signalNames().size() == 8);
    RiwcScope r;
    engine::Scene s(eng, def.find("A"));
    auto names = s.signalNames();
    REQUIRE(names.size() == 9);
    CHECK(names[8] == "ONUPGRADED");
    engine::Application app(eng, def.find("APP"), "APP");
    CHECK(app.signalNames() == names);
}

TEST_CASE("riwc CMC_Scene ctor 0x1009af30: VERSION's three numbers; CMC_Application ctor 0x10043c80: no SCENES, no version") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines({
        "OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP", "APP:SCENES=B", "APP:BLOOMOO_VERSION=B.1.2",
        "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=A", "OBJECT=A", "A:TYPE=SCENE", "A:VERSION=3.14.159",
        "OBJECT=B", "B:TYPE=SCENE"});
    {
        RiwcScope r;
        engine::Scene s(eng, def.find("A"));
        CHECK(s.cnvVersion[0] == 3);
        CHECK(s.cnvVersion[1] == 14);
        CHECK(s.cnvVersion[2] == 159);
        auto app = engine::loadApplication(eng, def);
        REQUIRE(app);
        CHECK(app->subs.size() == 1);
        CHECK(app->getPlatformVersion() == nullptr);
    }
    engine::Scene s(eng, def.find("A"));
    CHECK(s.cnvVersion[0] == 0);
    auto app = engine::loadApplication(eng, def);
    CHECK(app->subs.size() == 2);
    CHECK(app->getPlatformVersion() != nullptr);
}

TEST_CASE("riwc CMC_Scene::_goto 0x1009dad0: NETSERVER's +0x3c becomes the new current scene") {
    RiwcScope r;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines({
        "OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP", "APP:STARTWITH=EP",
        "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=A", "EP:STARTWITH=A", "OBJECT=A", "A:TYPE=SCENE"});
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    CHECK(app->initialize(nullptr));
    // the episode's _goto(A) ran inside the application's _goto(EP): the application's comes last
    REQUIRE(app->getObject("NETSERVER"));
    CHECK(app->getObject("NETSERVER")->container() == app->subs[0]);
    engine::SceneBase* ep = app->subs[0];
    ep->switchTo(ep->subs[0]);
    CHECK(app->getObject("NETSERVER")->container() == ep->subs[0]);
}

TEST_CASE("riwc resolveObjects 0x1008fcf0 / getRunner 0x1009a630: no GRBUFFER or INTERNET, KEYBOARD made again") {
    std::vector<std::string> lines = {"OBJECT=G", "G:TYPE=GRBUFFER", "OBJECT=I", "I:TYPE=INTERNET",
                                      "OBJECT=KEYBOARD", "KEYBOARD:TYPE=KEYBOARD"};
    {
        RiwcScope r;
        Env e(lines);
        CHECK(e.scene.getObject("G") == nullptr);
        CHECK(e.scene.getObject("I") == nullptr);
        CHECK_FALSE(objects::factoryRunner(0x7ea));
        CHECK_FALSE(objects::factoryRunner(0x7eb));
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({"OBJECT=KEYBOARD", "KEYBOARD:TYPE=KEYBOARD"}));
        CHECK(e.eng.createObjects(&e.scene, f).size() == 1);
    }
    Env e(lines);
    CHECK(e.scene.getObject("G") != nullptr);
    CHECK(objects::factoryRunner(0x7ea));
    auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({"OBJECT=KEYBOARD", "KEYBOARD:TYPE=KEYBOARD"}));
    CHECK(e.eng.createObjects(&e.scene, f).empty());
}

TEST_CASE("riwc CMC_String::upper 0x100ac510: no ONCHANGED") {
    std::vector<std::string> lines = {"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=V", "V:TYPE=STRING", "V:VALUE=ab",
                                      "V:ONCHANGED={LOG^SET(\"c\");}"};
    {
        RiwcScope r;
        Env e(lines);
        e.run("V^UPPER()");
        CHECK(e.run("V^GET()").s == "AB");
        CHECK(e.log() == "");
    }
    Env e(lines);
    e.run("V^UPPER()");
    CHECK(e.log() == "c");
}

TEST_CASE("riwc CCommandLine6(char*) 0x100188b0: strtok on spaces, a repeated token ends the list, riwc's flags") {
    engine::CommandLine6 cl;
    engine::commandLineRiwc(cl, "  -hdd  -window -res 640 480 -nogfx -path dane -path -x");
    // a second "-path" is kept (it follows "dane", not itself); the list ends at strtok's null
    CHECK(cl.tokens.size() == 10);
    CHECK(cl.isHdd());
    CHECK(cl.isWindowMode());
    CHECK(cl.isGFXEnabled());  // the port's nogfx slot (rikn's +0x15, riwc's +0x14)
    CHECK(cl.isMusicEnabled());
    CHECK(cl.w == 640);
    CHECK(cl.h == 480);
    CHECK(cl.getPath() == "dane");
    engine::CommandLine6 rep;
    engine::commandLineRiwc(rep, "-a -b -b -c");
    CHECK(rep.tokens == std::vector<std::string>{"-a", "-b"});
    engine::CommandLine6 none;
    engine::commandLineRiwc(none, "");
    CHECK(none.tokens.empty());
    CHECK_FALSE(none.isHdd());
    // rikn's isHdd 0x10018f20 reads no field: 0 even with -hdd
    engine::CommandLine6 kn(std::vector<std::string>{"-hdd"});
    CHECK_FALSE(kn.isHdd());
    // riwc's class has no noframe / delay fields: their getters are not there, strict stops
    CHECK(strictStops([&] { (void)none.getDelay(); }));
}

TEST_CASE("riwc ?OnWindowCommand 0x1001aea0: the arguments stored, Invalidate and Redraw of the window passed") {
    struct W : engine::DllWindow {
        int inv = 0, red = 0;
        void invalidate() override { inv++; }
        void redraw(bool) override { red++; }
    } w;
    int inst = 0;
    engine::dllSet(nullptr, nullptr);
    engine::onWindowCommandRiwc(&w, &inst, 0x9c44);
    CHECK(w.inv == 1);
    CHECK(w.red == 1);
    CHECK(engine::dllWindow() == &w);
    CHECK(engine::dllInstance() == &inst);
    engine::onWindowCommandRiwc(&w, &inst, 5);
    CHECK(w.inv == 1);
    CHECK(strictStops([&] { engine::onWindowCommandRiwc(nullptr, nullptr, 0x9c44); }));
    engine::dllSet(nullptr, nullptr);
}

TEST_CASE("riwc CXString::toString(double) 0x100de010") {
    {
        RiwcScope r;
        CHECK(script::doubleToString(1.5) == "1.50000");
        CHECK(script::doubleToString(0.5) == "0.50000");
        CHECK(script::doubleToString(0.05) == "0.05000");
        CHECK(script::doubleToString(0.0001) == "0.00010");
        CHECK(script::doubleToString(-1.5) == "-1.50000");
        // a negative fraction: the "0." goes in front of the sign
        CHECK(script::doubleToString(-0.5) == "0.-50000");
        // 0: _fcvt's own digits, no "0" shortcut
        int dec = 0, sign = 0;
        CHECK(script::doubleToString(0.0) == engine::game().crt->fcvt(0.0, 5, &dec, &sign));
    }
    CHECK(script::doubleToString(-0.5) == "-0.50000");
    CHECK(script::doubleToString(0.0) == "0");
}

TEST_CASE("riwc CXString::FindLast(char) 0x100dc880, done_codecs 0x100d9a60, CStringHashCode(CXString) 0x100df690") {
    CHECK(script::findLastNoStart("a|b|c", '|') == 3);
    CHECK(script::findLastNoStart("abc", '|') == -1);
    CHECK(script::findLastNoStart("", '|') == -1);
    // done_codecs: no null test of the table
    engine::initCodecsRiwc();
    CHECK_FALSE(strictStops([] { engine::doneCodecsRiwc(); }));
    engine::doneCodecsRiwc();
    CHECK(strictStops([] { engine::doneCodecsRiwc(); }));
    // a 64-character signal key overruns the first 0x40 bytes by its nul; 63 and 65 do not
    RiwcScope r;
    Env e(kBehs);
    Object* v = e.scene.getObject("V");
    auto* h = dynamic_cast<objects::Behaviour*>(e.scene.getObject("H1"));
    CHECK(strictStops([&] { v->addHandler("ONSIGNAL^" + std::string(55, 'A'), h); }));
    CHECK_FALSE(strictStops([&] { v->addHandler("ONSIGNAL^" + std::string(54, 'A'), h); }));
    CHECK_FALSE(strictStops([&] { v->addHandler("ONSIGNAL^" + std::string(56, 'A'), h); }));
}

TEST_CASE("riwc CMC_Scene::createUpdates 0x1009f000 and CMC_SceneUpdate 0x100a2f00 / 0x100a2f30 / 0x100a2f50") {
    engine::UpdateVersion a, b;
    a.v[0] = 1, a.v[1] = 2, a.v[2] = 3;
    b.v[0] = 1, b.v[1] = 2, b.v[2] = 3;
    CHECK(engine::updateVersionCompareRiwc(a, b) == 0);
    b.v[0] = 0;
    CHECK(engine::updateVersionCompareRiwc(a, b) == 1);
    // the build decides last, whatever major and minor said
    b.v[0] = 5, b.v[2] = 1;
    CHECK(engine::updateVersionCompareRiwc(a, b) == 1);

    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP", "OBJECT=EP",
                                      "EP:TYPE=EPISODE", "EP:SCENES=A", "OBJECT=A", "A:TYPE=SCENE"});
    RiwcScope r;
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    // the application's +0x130 is null: the leaf's getUpdateIfc()->+8 reads through null
    CHECK(strictStops([&] { engine::createUpdatesRiwc(*app); }));
    engine::createUpdatesRiwc(*app);
    engine::SceneBase* sc = app->subs[0]->subs[0];
    CHECK(sc->updateIfc == nullptr);
    // with one on the application (nothing in the dll sets it): the leaf gets its own
    app->updateIfc = std::make_shared<engine::SceneUpdate>(app.get(), false);
    engine::createUpdatesRiwc(*app);
    REQUIRE(sc->updateIfc);
    auto* u = dynamic_cast<engine::SceneUpdate*>(sc->updateIfc.get());
    CHECK_FALSE(u->needsUpgrade());
    CHECK(u->getUpgradeProgress() == 0);
    u->upgrade();
    // what the index would bring: a newer version than the scene's VERSION
    u->hasIndexVersion = true;
    u->indexVersion.v[0] = 1;
    CHECK(u->needsUpgrade());
    u->total = 3;
    u->done = 1;
    CHECK(u->getUpgradeProgress() == 33);
    CHECK_FALSE(u->needsUpgrade());
}

TEST_CASE("riwc CXTimer 0x100e4ee0: due elapse after the start, the start rebased after each firing") {
    engine::ManualClock clk;
    int fired = 0;
    {
        RiwcScope r;
        engine::TimerList tl(clk);
        tl.add(&fired, 100, [&] {
            fired++;
            clk.t += 7;  // the call takes time: the next period starts after it
        });
        clk.t += 99;
        tl.poll();
        CHECK(fired == 0);
        clk.t += 1;
        tl.poll();
        CHECK(fired == 1);
        // the start is now 1107: 1206 is early, 1207 fires
        clk.t = 1206;
        tl.poll();
        CHECK(fired == 1);
        clk.t = 1207;
        tl.poll();
        CHECK(fired == 2);
        // pause 0x100e4ff0 / resume 0x100e5030 keep the rest of the period
        clk.t = 1264;  // start 1214, 50 in
        tl.pauseAll();
        clk.t = 5000;
        tl.resumeAll();
        clk.t = 5049;
        tl.poll();
        CHECK(fired == 2);
        clk.t = 5050;
        tl.poll();
        CHECK(fired == 3);
    }
    // rikn: due at start + (count + 1) * elapse, no rebase
    engine::TimerList tl(clk);
    fired = 0;
    clk.t = 1000;
    tl.add(&fired, 100, [&] { fired++; });
    clk.t = 1100;
    tl.poll();
    clk.t = 1200;
    tl.poll();
    CHECK(fired == 2);
}
