// riu-core's rows: ReksioUfo.exe's start-up, PIKLIB71's CCommandLine6,
// CWindow::Tick and the window procedure, the keyboard poll, CXTimer, CAnimationManager, CCollisionInspector and
// CXRandom. riu's row is put in place for a case (engine::swapGame), and a row with the fields at their defaults (what
// rikn / rikwa / riwc / ric have) is checked to keep its behaviour where riu's splits
#include <doctest.h>

#include "engine/anim.h"
#include "engine/cmdline.h"
#include "engine/collision.h"
#include "engine/game.h"
#include "engine/game_core_riu.h"
#include "engine/input.h"
#include "engine/random.h"
#include "engine/timers.h"
#include "objects/behaviour.h"

#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;

namespace {

struct RiuScope {
    const engine::GameProfile* was;
    RiuScope() : was(engine::swapGame(&engine::gameRiu)) {}
    ~RiuScope() { engine::swapGame(was); }
};

const engine::GameProfile kPlain{.key = "plain", .crt = &engine::crtMsvcr80};
struct PlainScope {
    const engine::GameProfile* was;
    PlainScope() : was(engine::swapGame(&kPlain)) {}
    ~PlainScope() { engine::swapGame(was); }
};

bool strictStopsRiu(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        engine::swapGame(&engine::gameRiu);
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return !(WIFEXITED(st) && WEXITSTATUS(st) == 0);
}

struct Box : gfx::Drawable {
    gfx::Rect r;
    std::vector<uint8_t> alpha;
    Box(int x0, int y0, int x1, int y1) : r{x0, y0, x1, y1} {}
    bool isVisible() const override { return true; }
    void setVisible(bool) override {}
    gfx::Rect boundingBox() const override { return r; }
    void draw(gfx::Surface&) override {}
    void drawAt(gfx::Surface&, int, int) override {}
    int gfxWidth() const override { return r.x1 - r.x0; }
    const uint8_t* gfxAlpha() const override { return alpha.empty() ? nullptr : alpha.data(); }
    void moveTo(int x, int y) { r = {x, y, x + r.x1 - r.x0, y + r.y1 - r.y0}; }
};

struct Recorder : engine::CollisionObserver {
    std::string log;
    gfx::Drawable* a = nullptr;
    void onCollision(gfx::Drawable* x, gfx::Drawable* y) override { log += x == a ? "1a " : "1? "; (void)y; }
    void onCollisionFinished(gfx::Drawable* x, gfx::Drawable*) override { log += x == a ? "2a " : "2? "; }
};

struct KeyLog : engine::KeyListener {
    std::string log;
    void onKeyDown(int code) override { log += "d" + std::to_string(code) + " "; }
    void onKeyUp(int code) override { log += "u" + std::to_string(code) + " "; }
    void onChar(unsigned char c) override { log += std::string("c") + (char)c + " "; }
};

struct Anim : engine::Playable {
    std::string name;
    std::string* log;
    std::function<void()> onStep;
    bool isPlaying() const override { return true; }
    int playableFps() const override { return 1000; }
    void step() override {
        *log += name + " ";
        if (onStep) onStep();
    }
};

}

TEST_CASE("riu's row: the core fields") {
    const engine::GameProfile& g = engine::gameRiu;
    CHECK(std::string(g.key) == "riu");
    CHECK(std::string(g.exeIni) == "Ufo.ini");
    CHECK(g.exeStartup == engine::exeStartupRiu);
    CHECK(g.commandLine == engine::commandLineRiu);
    CHECK(g.tickRiu);
    CHECK(g.wndProcRiu);
    CHECK(g.keyboardPoll == engine::keyboardTickRic);
    CHECK(g.collisionOnMove == engine::collisionOnMoveRiu);
    CHECK(g.animLinkedList);
    CHECK(g.randomTickCount);
    CHECK(g.timerRebase);
    CHECK(g.timerRemoveErases);
    CHECK(g.timersNoPause);
    CHECK(g.noPublicTrash);
    CHECK(!g.findCdAlways);
    // the default row has none of them
    CHECK(!kPlain.tickRiu);
    CHECK(!kPlain.wndProcRiu);
    CHECK(kPlain.collisionOnMove == nullptr);
    CHECK(!kPlain.animLinkedList);
    CHECK(!kPlain.randomTickCount);
}

TEST_CASE("riu's CCommandLine6 0x100152a0 / parse 0x100154c0: defaults, flags, res, entry") {
    engine::CommandLine6 cl;
    engine::commandLineRiu(cl, "");
    CHECK(cl.isMusicEnabled());
    CHECK(cl.isSoundEnabled());
    CHECK(!cl.isWindowMode());
    CHECK(cl.isGFXEnabled());
    CHECK(!cl.isHdd());
    int32_t w = 0, h = 0;
    cl.getResolution(w, h);
    CHECK(w == 800);
    CHECK(h == 600);
    engine::CommandLine6 c2;
    engine::commandLineRiu(c2, "-nomusic /window -nogfx -hdd -res 640 480 -entry S12 -cheat -pf");
    CHECK(!c2.isMusicEnabled());
    CHECK(c2.isSoundEnabled());
    CHECK(c2.isWindowMode());
    CHECK(!c2.isGFXEnabled());
    CHECK(c2.isHdd());
    c2.getResolution(w, h);
    CHECK(w == 640);
    CHECK(h == 480);
    CHECK(c2.entry == "S12");
    CHECK(c2.isCheatMode());
    CHECK(c2.isPageFlippingEnabled());
    CHECK(!c2.isToCode());
}

TEST_CASE("riu's start-up: FindCD 0x1000be90 always passes, the data folder is the cd (an intended exception)") {
    CHECK(!strictStopsRiu([] { (void)engine::exeStartupRiu(); }));
    std::fflush(nullptr);
    CHECK(engine::exeStartupRiu() == "dane/application.def");
}

TEST_CASE("riu's onPositionChanged 0x10014320: at once, the other entry's flag, an end tells 2") {
    RiuScope riu;
    engine::CollisionInspector ci;
    Recorder rec;
    Box a(0, 0, 10, 10), b(100, 0, 110, 10), c(200, 0, 210, 10);
    rec.a = &a;
    ci.addNotifier(&rec);
    ci.addMonitoredObject(&a, false);
    ci.addMonitoredObject(&b, false);
    ci.addMonitoredObject(&c, false);
    a.moveTo(105, 0);
    ci.onPositionChanged(&a);
    CHECK(rec.log == "1a ");
    // b's flag is set: no second contact
    ci.onPositionChanged(&a);
    CHECK(rec.log == "1a ");
    a.moveTo(50, 0);
    ci.onPositionChanged(&a);
    CHECK(rec.log == "1a 2a ");
    // an object not monitored: nothing
    Box d(0, 0, 300, 300);
    ci.onPositionChanged(&d);
    CHECK(rec.log == "1a 2a ");
    // removeMonitoredObject 0x100142c0 deletes the entry
    ci.removeMonitoredObject(&c);
    CHECK(ci.find(&c) == nullptr);
    CHECK(ci.monitored().size() == 2);
}

TEST_CASE("riu's onPositionChanged: the alpha walk takes bytes 1 .. 0x7f, and returns at the first hit") {
    RiuScope riu;
    engine::CollisionInspector ci;
    Recorder rec;
    Box a(0, 0, 2, 2), b(0, 0, 2, 2), c(0, 0, 2, 2);
    rec.a = &a;
    a.alpha.assign(4, 0x80);
    b.alpha.assign(4, 0x80);
    c.alpha.assign(4, 0);
    ci.addNotifier(&rec);
    ci.addMonitoredObject(&a, true);
    ci.addMonitoredObject(&b, true);
    ci.addMonitoredObject(&c, false);
    ci.onPositionChanged(&a);
    // b: 0x80 is not > 0 as a signed char, no hit; c: no alpha test, a contact
    CHECK(rec.log == "1a ");
    a.alpha.assign(4, 0x7f);
    b.alpha.assign(4, 1);
    ci.onPositionChanged(&a);
    CHECK(rec.log == "1a 1a ");
}

TEST_CASE("the default row's onPositionChanged only queues (the tick checks)") {
    PlainScope plain;
    engine::CollisionInspector ci;
    Recorder rec;
    Box a(0, 0, 10, 10), b(0, 0, 10, 10);
    ci.addNotifier(&rec);
    ci.addMonitoredObject(&a, false);
    ci.addMonitoredObject(&b, false);
    ci.onPositionChanged(&a);
    CHECK(rec.log.empty());
    CHECK(ci.queue().size() == 1);
    ci.removeMonitoredObject(&b);
    CHECK(ci.find(&b) != nullptr);
}

TEST_CASE("riu's CAnimationManager::domodal 0x10001140: the live list, an entry added in the walk is reached") {
    RiuScope riu;
    engine::ManualClock clk;
    engine::AnimationManager am(clk);
    std::string log;
    Anim a, b, c;
    a.name = "a", b.name = "b", c.name = "c";
    a.log = b.log = c.log = &log;
    am.add(&a);
    am.add(&b);
    // a's step removes b (unlinked, not stepped) and adds c (reached, its due byte 0: no step)
    a.onStep = [&] {
        am.remove(&b);
        am.add(&c);
    };
    clk.t += 50;
    am.domodal();
    CHECK(log == "a ");
    a.onStep = nullptr;
    clk.t += 50;
    am.domodal();
    CHECK(log == "a a c ");
}

TEST_CASE("riu's CAnimationManager: a step that removes its own entry goes on at its old next") {
    RiuScope riu;
    engine::ManualClock clk;
    engine::AnimationManager am(clk);
    std::string log;
    Anim a, b;
    a.name = "a", b.name = "b";
    a.log = b.log = &log;
    am.add(&a);
    am.add(&b);
    a.onStep = [&] { am.remove(&a); };
    clk.t += 50;
    am.domodal();
    CHECK(log == "a b ");
}

TEST_CASE("riu's CXTimer: remove 0x1009ce20 deletes, a pass's copy still holds it") {
    RiuScope riu;
    engine::ManualClock clk;
    engine::TimerList tl(clk);
    int id = 0;
    tl.add(&id, 10, [] {});
    tl.remove(&id);
    CHECK(tl.find(&id) == nullptr);
}

TEST_CASE("riu's ISKEYDOWN table changes at the poll's GetDeviceState (0x1002a200 +0x20, read by 0x1002a5a0)") {
    // S53_0_PLAT1: the original's ONKEYDOWN and ISKEYDOWN change in the same pass; the key state ISKEYDOWN reads is
    // what the poll's GetDeviceState took, not the device's table between two polls
    RiuScope riu;
    engine::ManualClock clk;
    engine::Input in(clk);
    KeyLog kl;
    in.addKeyListener(&kl);
    in.key(0x1e, true);
    CHECK_FALSE(in.keyDown(0x1e));
    CHECK_FALSE(in.anyKeyDown());
    clk.t = 1000;
    engine::keyboardTickRic(in, clk.t);
    CHECK(in.keyDown(0x1e));
    CHECK(kl.log == "d30 ca ");
    in.key(0x1e, false);
    CHECK(in.keyDown(0x1e));
    engine::keyboardTickRic(in, 1100);
    CHECK_FALSE(in.keyDown(0x1e));
}

TEST_CASE("riu's keyboard poll 0x1002a200 at the end of Tick: press, 200 ms repeat, then 10 ms, release (GetTickCount steps)") {
    RiuScope riu;
    engine::ManualClock clk;
    engine::Input in(clk);
    KeyLog kl;
    in.addKeyListener(&kl);
    in.key(0x1e, true);
    // the state table only: nothing until the poll
    CHECK(kl.log.empty());
    clk.t = 1000;
    engine::keyboardTickRic(in, clk.t);
    CHECK(kl.log == "d30 ca ");
    kl.log.clear();
    in.autoRepeat = true;
    // GetTickCount's 15.625 ms steps: 1203 ms is still the tick of 1187.5, 1204 that of 1203.125
    engine::keyboardTickRic(in, 1203);
    CHECK(kl.log.empty());
    engine::keyboardTickRic(in, 1204);
    CHECK(kl.log == "d30 ca ");
    kl.log.clear();
    // 1218 ms is the same tick (1203); 1219 the next (1218.75)
    engine::keyboardTickRic(in, 1218);
    CHECK(kl.log.empty());
    engine::keyboardTickRic(in, 1219);
    CHECK(kl.log == "d30 ca ");
    kl.log.clear();
    in.key(0x1e, false);
    engine::keyboardTickRic(in, 1300);
    CHECK(kl.log == "u30 ");
}

TEST_CASE("riu's window procedure 0x100a23d0: one left press a frame, the others at once") {
    RiuScope riu;
    engine::ManualClock clk;
    engine::Input in(clk);
    gfx::Canvas c;
    struct MouseLog : engine::MouseListener {
        std::string log;
        bool onMouseMove(int x, int y) override { return log += "m" + std::to_string(x) + "," + std::to_string(y) + " ", false; }
        bool onClick(int b, int, int) override { return log += "c" + std::to_string(b) + " ", false; }
        bool onRelease(int b, int, int) override { return log += "r" + std::to_string(b) + " ", false; }
        bool onDblClick(int, int) override { return log += "dbl ", false; }
    } ml;
    in.addMouseListener(&ml, 0);
    in.mouseMoved(10, 20);
    in.mouseMoved(11, 21);
    // one WM_MOUSEMOVE waiting, at the latest place
    CHECK(in.waitingMessages() == 1);
    in.mouseButton(0, true);
    in.mouseButton(0, false);
    in.mouseButton(0, true);
    while (in.dispatchRiu(c)) {}
    // no frame ran yet: both presses dropped, the release heard
    CHECK(ml.log == "m11,21 r0 ");
    ml.log.clear();
    in.riuFrameRan = true;
    in.mouseButton(0, false);
    in.mouseButton(0, true);
    in.mouseButton(0, false);
    in.mouseButton(0, true);
    while (in.dispatchRiu(c)) {}
    CHECK(ml.log == "r0 c0 r0 ");
    CHECK(!in.riuFrameRan);
}

TEST_CASE("riu's CXRandom: GetTickCount, no zero test in random(int)") {
    {
        RiuScope riu;
        CHECK(strictStopsRiu([] { (void)engine::random(0); }));
    }
    PlainScope plain;
    CHECK(engine::random(0) == 0);
}

TEST_CASE("riu's CHotSpot::TestHit 0x10028070: the right and bottom edges are inside") {
    engine::HotSpot h;
    h.enabled = true;
    h.rect = {10, 10, 20, 20};
    {
        RiuScope riu;
        CHECK(h.testHit(20, 20));
        CHECK(!h.testHit(21, 20));
    }
    PlainScope plain;
    CHECK(!h.testHit(20, 20));
    CHECK(h.testHit(19, 19));
}
