// engine core: behaviour taken from the decompile where the rewrite used to differ
#include <doctest.h>

#include "engine/anim.h"
#include "engine/crt.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/random.h"
#include "engine/timers.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/canvasobserver.h"
#include "objects/collections.h"
#include "objects/misc.h"
#include "objects/sequence.h"
#include "platform/vfs.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include <csignal>
#include <cstdio>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;
using objects::Container;
using objects::Object;

namespace {

struct CountingPlayable : engine::Playable {
    bool playing = true;
    int fps = 10;
    int steps = 0;
    bool isPlaying() const override { return playing; }
    int playableFps() const override { return fps; }
    void step() override { steps++; }
};

// an object that logs its done() and its destruction
struct Probe : Object {
    std::vector<std::string>* log;
    std::function<void()> onDone;
    Probe(Container* c, std::string n, std::vector<std::string>* l, int type = objects::TInteger)
        : Object(c, std::move(n), type), log(l) {}
    ~Probe() override { log->push_back("~" + name()); }
    void done() override {
        log->push_back("done " + name());
        if (onDone) onDone();
    }
};

}

// ---- CAnimationManager --------------------------------------------------------------------

TEST_CASE("anim manager: every add is an entry of its own, remove takes the first (0x10003418, 0x1000259f)") {
    engine::ManualClock clk;
    engine::AnimationManager am(clk);
    CountingPlayable p;
    am.add(&p);
    am.add(&p);
    clk.t += 100;
    am.domodal();
    // both entries are due and both step
    CHECK(p.steps == 2);
    am.remove(&p);
    CHECK(am.contains(&p));
    clk.t += 100;
    am.domodal();
    CHECK(p.steps == 3);
    am.remove(&p);
    CHECK_FALSE(am.contains(&p));
}

TEST_CASE("anim manager: an entry removed and added again during the step pass waits for its tick (0x10001f46)") {
    engine::ManualClock clk;
    engine::AnimationManager am(clk);
    CountingPlayable a, b;
    struct Readder : engine::Playable {
        engine::AnimationManager* am;
        engine::Playable* other;
        int steps = 0;
        bool isPlaying() const override { return true; }
        int playableFps() const override { return 10; }
        void step() override {
            steps++;
            am->remove(other);
            am->add(other);
        }
    } r;
    r.am = &am;
    r.other = &b;
    am.add(&r);
    am.add(&b);
    clk.t += 100;
    am.domodal();
    CHECK(r.steps == 1);
    // b was due, but its old entry is gone and the new one is not due
    CHECK(b.steps == 0);
}

TEST_CASE("anim manager: pause and resume go to the playables (0x10003ac6, 0x1000265d)") {
    engine::ManualClock clk;
    engine::AnimationManager am(clk);
    struct P : CountingPlayable {
        int state = 0;  // 0 playing, 2 paused
        bool isPlaying() const override { return state == 0; }
        void pausePlayable() override { state = 2; }
        void resumePlayable() override { state = 0; }
        bool isPausedPlayable() const override { return state == 2; }
    } x, y;
    am.add(&x);
    am.add(&y);
    am.pause();
    CHECK(x.state == 2);
    CHECK(y.state == 2);
    std::vector<engine::Playable*> group{&y};
    am.resume(&group);
    CHECK(x.state == 2);
    CHECK(y.state == 0);
    am.resume(nullptr);
    CHECK(x.state == 0);
}

// ---- CXTimer ------------------------------------------------------------------------------

TEST_CASE("timers: remove and find take the first entry with the id, flagged or not (0x10001b54, 0x10004354)") {
    engine::ManualClock clk;
    engine::TimerList tl(clk);
    int id = 0;
    int first = 0, second = 0;
    tl.add(&id, 10, [&] { first++; });
    tl.remove(&id);
    tl.add(&id, 10, [&] { second++; });
    // find answers with the flagged first entry
    REQUIRE(tl.find(&id));
    CHECK(tl.find(&id)->removed);
    // and a second remove flags it again, the new entry stays
    tl.remove(&id);
    clk.t += 10;
    tl.poll();
    CHECK(first == 0);
    CHECK(second == 1);
    // the pass dropped the flagged entry; now remove reaches the new one
    tl.remove(&id);
    clk.t += 10;
    tl.poll();
    CHECK(second == 1);
}

TEST_CASE("timers: the CUnit6 and CWindow forms of CXTimer (N 0x101002a0, 0x10100350, domodal 0x101005b0)") {
    engine::ManualClock clk;
    engine::TimerList tl(clk);
    int a = 0, b = 0, c = 0;
    bool active = false, visible = true;
    std::vector<const void*> unitIds, windowIds;
    auto unit = std::make_shared<engine::TimerUnit>();
    unit->vt4c = [&] { a++; return active; };
    unit->vt34 = [&] { b++; return visible; };
    unit->onTimer = [&](const void* i) { unitIds.push_back(i); };
    tl.addUnit(&a, 10, unit, true);
    tl.addUnit(&b, 10, unit, false);
    tl.addWindow(&c, 10, [&](const void* i) { windowIds.push_back(i); return 0; });
    clk.t += 10;
    tl.poll();
    // the check: vt 0x4c first, vt 0x34 only when it answers 1; failed, nothing is called
    CHECK(a == 1);
    CHECK(b == 0);
    // no check: vt 0x64 with the entry's id; the window: its OnTimer with the id
    CHECK(unitIds == std::vector<const void*>{&b});
    CHECK(windowIds == std::vector<const void*>{&c});
    active = true;
    clk.t += 10;
    tl.poll();
    CHECK(b == 1);
    CHECK(unitIds == std::vector<const void*>{&b, &a, &b});
    // the counts went on for the check that failed as well
    CHECK(tl.find(&a)->count == 2u);
    // CWindow::OnCreate's id 0, 1 ms entry answers 0 and does nothing
    engine::Engine eng(&clk);
    eng.onCreate();
    REQUIRE(eng.timers().find(nullptr));
    CHECK(eng.timers().find(nullptr)->elapse == 1u);
    CHECK(eng.onWindowTimer(nullptr) == 0);
    clk.t += 5;
    eng.timers().poll();
    CHECK(eng.timers().find(nullptr)->count == 1u);
    // SetTimer / KillTimer
    int u = 0;
    eng.setTimer(&u, 20, unit, false);
    REQUIRE(eng.timers().find(&u));
    CHECK(eng.timers().find(&u)->unit == unit);
    eng.killTimer(&u);
    CHECK(eng.timers().find(&u)->removed);
}

// ---- CXRandom -----------------------------------------------------------------------------

TEST_CASE("random_vector: more than 10000 leaves the static buffer as the last call filled it (0x100027ac)") {
    engine::seedRandom(7);
    auto v = engine::randomVector(0, 1000000, 5, false);
    REQUIRE(v.size() == 5);
    auto w = engine::randomVector(0, 1000000, 20000, false);
    REQUIRE(w.size() == 10000);
    for (int i = 0; i < 5; i++) CHECK(w[i] == v[i]);
}

TEST_CASE("crt: msvcr80 rand 0x7816d2e0 / srand 0x7816d2d3, the game's row, 1 before any srand on a thread") {
    CHECK(engine::game().crt == &engine::crtMsvcr80);
    // _holdrand * 0x343fd + 0x269ec3, bits 16..30
    objects::seedCrtRand(1);
    CHECK(objects::crtRand() == 41);
    CHECK(objects::crtRand() == 18467);
    CHECK(objects::crtRand() == 6334);
    objects::seedCrtRand(0x12345678);
    CHECK(objects::crtSeed() == 0x12345678u);
    uint32_t h = 0x12345678u * 0x343fdu + 0x269ec3u;
    CHECK(objects::crtRand() == (int)(h >> 16 & 0x7fff));
    // _initptd 0x78132c58 gives every thread its own _holdrand of 1
    int other = -1;
    uint32_t otherSeed = 0;
    std::thread([&] {
        otherSeed = objects::crtSeed();
        other = objects::crtRand();
    }).join();
    CHECK(otherSeed == 1u);
    CHECK(other == 41);
    CHECK(objects::crtSeed() == h);
}

TEST_CASE("random: rand() first or the counter first, the sum of 15 + 31 bits read as int (N 0x100fb4f0, 0x100fb530)") {
    // random(n): the counter (RDTSC 0x100fb4f6) is read before the n == 0 test, rand() after it
    for (int n : {7, 1000, -3, 0x7fffffff}) {
        engine::seedRandom(99);
        uint32_t c = (uint32_t)engine::hiresCounter();
        uint32_t r = (uint32_t)objects::crtRand();
        int want = (int)(r + (c >> 1)) % n;
        engine::seedRandom(99);
        CHECK(engine::random(n) == want);
    }
    // n == 0: 0 and no rand() drawn, the counter read all the same
    engine::seedRandom(5);
    CHECK(engine::random(0) == 0);
    CHECK(objects::crtSeed() == 5u);
    CHECK(engine::peekRandom() != 5u);
    // random(min, n): % n + min
    engine::seedRandom(11);
    uint32_t c = (uint32_t)engine::hiresCounter();
    uint32_t r = (uint32_t)objects::crtRand();
    int want = (int)(r + (c >> 1)) % 9 + 40;
    engine::seedRandom(11);
    CHECK(engine::random(40, 9) == want);
}

namespace {
// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool abortsInStrictMode(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::fclose(stderr);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
}

TEST_CASE("random: IDIV by -1 of 0x80000000 faults in the dll (N 0x100fb514, 0x100fb546, 0x100fb5b7)") {
    // srand(1): the first rand() is 41; a counter whose low dword >> 1 is 0x80000000 - 41 makes the
    // sum 0x80000000
    auto at = [] {
        objects::seedCrtRand(1);
        engine::fixCounter((uint64_t)(0x80000000u - 41u) << 1);
    };
    CHECK(abortsInStrictMode([&] { at(); engine::random(-1); }));
    CHECK(abortsInStrictMode([&] { at(); engine::random(5, -1); }));
    CHECK(abortsInStrictMode([&] { at(); engine::randomVector(0, -1, 1, false); }));
    // one less: no fault, the remainder 0
    CHECK_FALSE(abortsInStrictMode([&] {
        objects::seedCrtRand(1);
        engine::fixCounter((uint64_t)(0x80000000u - 42u) << 1);
        engine::random(-1);
    }));
    // the guard: the remainder the division would have, 0
    at();
    CHECK(engine::random(-1) == 0);
    at();
    CHECK(engine::random(5, -1) == 5);
    at();
    CHECK(engine::randomVector(0, -1, 1, false) == std::vector<int>{0});
    // -2 divides it: -0x80000000 % -2 is 0, no fault
    at();
    CHECK(engine::random(-2) == 0);
    engine::platformCounter();
}

TEST_CASE("random: the platform counter in rdtsc's place runs on") {
    engine::platformCounter();
    CHECK(engine::peekRandom() == 0u);
    uint64_t a = engine::hiresCounter();
    uint64_t b = a;
    for (int i = 0; i < 1000000 && b == a; i++) b = engine::hiresCounter();
    CHECK(b > a);
}

TEST_CASE("random: rand() + (rdtsc >> 1) is read as int and can come out negative (0x10006b22)") {
    engine::seedRandom(1);
    int negative = 0;
    for (int i = 0; i < 2000000; i++)
        if (engine::random(1000) < 0) negative++;
    CHECK(negative > 0);
}

// ---- CPath --------------------------------------------------------------------------------

TEST_CASE("paths: a?b is dir\\a\\b, tokens past the second are dropped (CPath::resolveFileName 0x10006573)") {
    CHECK(engine::resolveFile("SUB?X.IMG", "dane/game/s") == "dane/game/s/sub/x.img");
    CHECK(engine::resolveFile("A?B?C.IMG", "dane/s") == "dane/s/a/b");
    CHECK(engine::resolveFile("?X.IMG", "dane/s") == "dane/s/x.img");
    CHECK(engine::resolveFile("$COMMON\\X.IMG", "dane/s") == "common/x.img");
    CHECK(engine::resolveFile("X.IMG", "dane/s") == "dane/s/x.img");
}

TEST_CASE("paths: music is rootPath + name only, sound fx the wavs folder only (0x10006ee2, 0x10004322)") {
    CHECK(engine::resolveMusic("NO_SUCH_MUSIC.WAV") == "no_such_music.wav");
    CHECK(engine::resolveMusic("$X.WAV") == "$x.wav");
    CHECK(engine::resolveSoundFX("A.WAV") == "wavs/a.wav");
    CHECK(engine::resolveSoundFX("$WAVS\\A.WAV") == "wavs/$wavs/a.wav");
}

// ---- CMC_ObjectsContainer -----------------------------------------------------------------

TEST_CASE("container: unload deletes in vector order (0x100074eb)") {
    std::vector<std::string> log;
    {
        Container c(nullptr, "S", objects::TScene);
        for (int i = 0; i < 24; i++) c.adopt(std::make_unique<Probe>(&c, "O" + std::to_string(i), &log));
        log.clear();
        c.unloadObjects();
    }
    std::vector<std::string> dtors;
    for (auto& s : log)
        if (s[0] == '~') dtors.push_back(s);
    REQUIRE(dtors.size() == 24);
    for (int i = 0; i < 24; i++) CHECK(dtors[i] == "~O" + std::to_string(i));
}

TEST_CASE("container: the done passes walk the live vector (0x100074eb)") {
    std::vector<std::string> log;
    Container c(nullptr, "S", objects::TScene);
    auto* a = static_cast<Probe*>(c.adopt(std::make_unique<Probe>(&c, "A", &log)));
    auto* b = static_cast<Probe*>(c.adopt(std::make_unique<Probe>(&c, "B", &log)));
    std::unique_ptr<Object> taken;
    a->onDone = [&] { taken = c.removeObject(b); };
    c.unloadObjects();
    CHECK(std::find(log.begin(), log.end(), "done B") == log.end());
    taken.reset();
}

TEST_CASE("container: scenes, episodes and the application survive an unload but leave the lookup (0x100074eb)") {
    std::vector<std::string> log;
    Container c(nullptr, "EP", objects::TEpisode);
    auto* s = c.adopt(std::make_unique<Probe>(&c, "SC", &log, objects::TScene));
    c.adopt(std::make_unique<Probe>(&c, "V", &log));
    c.unloadObjects();
    CHECK(c.getLocal("SC") == nullptr);
    CHECK(c.objects().empty());
    CHECK(std::find(log.begin(), log.end(), "~V") != log.end());
    CHECK(std::find(log.begin(), log.end(), "~SC") == log.end());
    CHECK(s->name() == "SC");
}

TEST_CASE("container: adding an object that is already there does not list it twice (0x100054c5)") {
    std::vector<std::string> log;
    Container c(nullptr, "S", objects::TScene);
    Object* o = c.adopt(std::make_unique<Probe>(&c, "A", &log));
    c.addObject(o);
    CHECK(c.objects().size() == 1);
    CHECK(c.getLocal("A") == o);
}

TEST_CASE("container: removeObject goes by value, a renamed object leaves its old name (0x10001a00)") {
    std::vector<std::string> log;
    Container c(nullptr, "S", objects::TScene);
    Object* o = c.adopt(std::make_unique<Probe>(&c, "A", &log));
    o->setName("B");
    auto own = c.removeObject(o);
    CHECK(own);
    CHECK(c.getLocal("A") == nullptr);
    CHECK(c.elements().empty());
}

TEST_CASE("class container: an old name is renamed SUPER_ and keeps answering to the name (CMC_Class::addObject 0x1000376a)") {
    std::vector<std::string> log;
    Container cls(nullptr, "C", objects::TClass);
    Object* x1 = cls.adopt(std::make_unique<Probe>(&cls, "X", &log));
    Object* x2 = cls.adopt(std::make_unique<Probe>(&cls, "X", &log));
    CHECK(x1->name() == "SUPER_X");
    // the dll removes the new object instead of the old one, so the old stays first under X
    CHECK(cls.getLocal("X") == x1);
    CHECK(cls.getLocal("SUPER_X") == x1);
    REQUIRE(cls.objects().size() == 3);
    CHECK(cls.objects()[0] == x1);
    CHECK(cls.objects()[1] == x1);
    CHECK(cls.objects()[2] == x2);
    // nothing deleted
    CHECK(log.empty());
}

TEST_CASE("container: getObject(int) is the vector slot (0x100028a1)") {
    std::vector<std::string> log;
    Container c(nullptr, "S", objects::TScene);
    Object* a = c.adopt(std::make_unique<Probe>(&c, "A", &log));
    Object* b = c.adopt(std::make_unique<Probe>(&c, "B", &log));
    CHECK(c.getObjectAt(0) == a);
    CHECK(c.getObjectAt(1) == b);
    CHECK(c.getObjectAt(2) == nullptr);
}

// ---- follow ups: the shared helpers, the singleton reuse, done, pause hooks -----------------

namespace {

std::shared_ptr<script::CnvFile> cnvOf(const std::vector<std::string>& lines) {
    return std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
}

int intOf(Container& c, const std::string& n) { return c.getObject(n)->value().toInt(); }

}

TEST_CASE("graphicsObject goes through CMC_ObjectsContainer::getGraphicsObject: NAME!X is NAME's image (0x10001785)") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container c(nullptr, "S", objects::TScene);
    c.setEngine(&eng);
    Object* img = c.adopt(std::make_unique<objects::Image>(&c, nullptr));
    img->setName("IMG");
    c.removeObject(img).release();
    c.adopt(std::unique_ptr<Object>(img));
    auto* d = dynamic_cast<gfx::Drawable*>(img);
    CHECK(objects::graphicsObject(&c, "IMG") == d);
    // the '!' part only matters for an ANIMO
    CHECK(objects::graphicsObject(&c, "IMG!WHATEVER") == d);
    CHECK(objects::graphicsObject(&c, "") == nullptr);
    CHECK(objects::graphicsObjectName(&c, d, false) == "IMG");
}

TEST_CASE("resolveObjects: MOUSE / KEYBOARD / CANVAS_OBSERVER found up the chain take the handlers, nothing made (0x10004e21)") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container app(nullptr, "APP", objects::TApplication);
    app.setEngine(&eng);
    eng.initObjects(eng.createObjects(&app, cnvOf({"OBJECT=A", "A:TYPE=INTEGER", "OBJECT=MOUSE", "MOUSE:TYPE=MOUSE",
                                                   "MOUSE:ONMOVE={A^ADD(1);}", "OBJECT=KEYBOARD", "KEYBOARD:TYPE=KEYBOARD",
                                                   "OBJECT=CANVASOBSERVER", "CANVASOBSERVER:TYPE=CANVAS_OBSERVER"})));
    Object* mouse = app.getLocal("MOUSE");
    REQUIRE(mouse);
    Container scene(&app, "SC", objects::TScene);
    eng.initObjects(eng.createObjects(&scene, cnvOf({"OBJECT=B", "B:TYPE=INTEGER", "OBJECT=MOUSE", "MOUSE:TYPE=MOUSE",
                                                     "MOUSE:ONMOVE={B^ADD(1);}", "OBJECT=KB", "KB:TYPE=KEYBOARD",
                                                     "OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER", "OBJECT=M2",
                                                     "M2:TYPE=MOUSE"})));
    CHECK(scene.getLocal("MOUSE") == nullptr);
    // KEYBOARD and the observer whatever the element's name
    CHECK(scene.getLocal("KB") == nullptr);
    CHECK(scene.getLocal("CO") == nullptr);
    // a MOUSE element of another name is made
    CHECK(scene.getLocal("M2") != nullptr);
    // +0x26 is clear for MOUSE: the scene's handler is added after the application's
    mouse->onSignal("ONMOVE");
    CHECK(intOf(app, "A") == 1);
    CHECK(intOf(scene, "B") == 1);
    // the scene attached it (owner = the defining container), so its unload drops it
    mouse->onSceneDone(&scene);
    mouse->onSignal("ONMOVE");
    CHECK(intOf(app, "A") == 2);
    CHECK(intOf(scene, "B") == 1);
}

TEST_CASE("resolveObjects: a type outside the switch (CNVLOADER) makes nothing; resolveEx has no modules (0x100060c8)") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    scene.setEngine(&eng);
    eng.createObjects(&scene, cnvOf({"OBJECT=CNVLOADER", "CNVLOADER:TYPE=CNVLOADER", "OBJECT=MUSIC", "MUSIC:TYPE=MUSIC"}));
    CHECK(scene.getLocal("CNVLOADER") == nullptr);
    CHECK(scene.objects().empty());
}

TEST_CASE("CMC_Object::done raises ONDONE when the flag is set (0x100066cc)") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    scene.setEngine(&eng);
    eng.initObjects(eng.createObjects(&scene, cnvOf({"OBJECT=N", "N:TYPE=INTEGER", "OBJECT=V", "V:TYPE=INTEGER",
                                                     "V:ONDONE={N^ADD(1);}"})));
    scene.getLocal("V")->done();
    CHECK(intOf(scene, "N") == 1);
}

TEST_CASE("ANIMO is a Playable the manager pauses and resumes (vtable 0x4c / 0x50 / 0x68)") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    scene.setEngine(&eng);
    objects::Animo an(&scene, nullptr);
    an.state = 0;
    eng.anims().add(&an);
    eng.anims().pause();
    CHECK(an.state == 2);
    eng.anims().resume(nullptr);
    CHECK(an.state == 0);
    eng.anims().remove(&an);
}

TEST_CASE("initializeBehaviours replaces the +0x30 list; its behaviours stay in the container (0x100019ce, ~CXVector 0x100075fe)") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    scene.setEngine(&eng);
    auto f1 = cnvOf({"OBJECT=V", "V:TYPE=INTEGER", "V:ONCHANGED={V^GET();}", "V:ONINIT={V^GET();}"});
    eng.initObjects(eng.createObjects(&scene, f1));
    Object* v = scene.getLocal("V");
    REQUIRE(v);
    CHECK(v->tmpBehList().size() == 2);
    Object* first = v->tmpBehList()[0].p;
    auto f2 = cnvOf({"OBJECT=V", "V:TYPE=INTEGER", "V:ONDONE={V^GET();}"});
    v->initHandlers(&scene, f2->find("V"));
    REQUIRE(v->tmpBehList().size() == 1);
    CHECK(v->tmpBehList()[0].p->name() == "beh_V_ONDONE");
    // the old list's behaviours are not deleted
    CHECK(scene.contains(first));
}

TEST_CASE("removeAllBehaviours drops +0x28 and +0x30; initializeBehaviours fetches the names again (0x10002cd9, 0x100019ce)") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    scene.setEngine(&eng);
    auto f = cnvOf({"OBJECT=V", "V:TYPE=INTEGER", "V:ONCHANGED={V^GET();}"});
    eng.initObjects(eng.createObjects(&scene, f));
    Object* v = scene.getLocal("V");
    script::Ctx ctx;
    ctx.cont = &scene;
    script::runText("V^REMOVEALLBEHAVIOURS()", ctx);
    CHECK(v->tmpBehList().empty());
    CHECK_FALSE(v->signalFlag("ONCHANGED"));
    v->initHandlers(&scene, f->find("V"));
    CHECK(v->signalFlag("ONCHANGED"));
    CHECK(v->tmpBehList().size() == 1);
}

TEST_CASE("MOUSE: after REMOVEALLBEHAVIOURS initializeBehaviours fetches the names again, clones too (0x10002cd9, 0x100019ce)") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    scene.setEngine(&eng);
    auto f = cnvOf({"OBJECT=MOUSE", "MOUSE:TYPE=MOUSE", "MOUSE:ONMOVE={MOUSE^GETPOSX();}"});
    eng.initObjects(eng.createObjects(&scene, f));
    auto* m = dynamic_cast<objects::InputObject*>(scene.getLocal("MOUSE"));
    REQUIRE(m);
    CHECK(m->signalFlag("ONMOVE"));
    script::Ctx ctx;
    ctx.cont = &scene;
    script::runText("MOUSE^REMOVEALLBEHAVIOURS()", ctx);
    CHECK_FALSE(m->signalFlag("ONMOVE"));
    m->initHandlers(&scene, f->find("MOUSE"));
    CHECK(m->signalFlag("ONMOVE"));
    // +0x28 is zeroed for a clone as well (only the strings are not deleted)
    m->isClone = true;
    script::runText("MOUSE^REMOVEALLBEHAVIOURS()", ctx);
    m->addHandler("ONMOVE", nullptr);
    CHECK_FALSE(m->signalFlag("ONMOVE"));
}

TEST_CASE("MOUSE: a scene's handler gone with the scene leaves the ONCLICK flag (onSceneDone 0x10002527, onClick 0x1000360c)") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container app(nullptr, "A", objects::TApplication);
    app.setEngine(&eng);
    auto f = cnvOf({"OBJECT=MOUSE", "MOUSE:TYPE=MOUSE"});
    eng.initObjects(eng.createObjects(&app, f));
    auto* m = dynamic_cast<objects::InputObject*>(app.getLocal("MOUSE"));
    REQUIRE(m);
    CHECK_FALSE(m->signalFlag("ONCLICK"));
    Container scene(&app, "CUTSCENKI", objects::TScene);
    scene.setEngine(&eng);
    m->addHandler("ONCLICK^LEFT", nullptr, {}, &scene);
    CHECK(m->signalFlag("ONCLICK"));
    m->onSceneDone(&scene);
    CHECK_FALSE(m->hasHandler("ONCLICK^LEFT"));
    CHECK(m->signalFlag("ONCLICK"));  // the next scene still gets ONCLICK^LEFT / ONCLICK raised
}

TEST_CASE("CNVLOADER LOAD: elements in file order, each object's beh_ handlers and +0x30 list in the group (0x100065dc)") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_prov_cnvloader";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().put("t/order.cnv", "OBJECT=V\nV:TYPE=INTEGER\nV:ONCHANGED={V^GET();}\n"
                                         "OBJECT=B\nB:TYPE=BEHAVIOUR\nB:CODE={V^SET(1);}\n");
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    Container scene(nullptr, "S", objects::TScene);
    scene.setEngine(&eng);
    scene.adopt(std::make_unique<objects::CnvLoader>(&scene, nullptr));
    script::Ctx ctx;
    ctx.cont = &scene;
    script::runText("CNVLOADER^LOAD(\"$t\\order.cnv\")", ctx);
    auto* g = dynamic_cast<objects::Group*>(scene.getLocal("$t\\order.cnv"));
    REQUIRE(g);
    std::vector<std::string> names = g->names();
    // not the phase order (behaviours first): resolve adds V's beh_ handler, then V, then B
    REQUIRE(names.size() == 3);
    CHECK(names[0] == "beh_V_ONCHANGED");
    CHECK(names[1] == "V");
    CHECK(names[2] == "B");
}
