// ric-core's rows: Czarodzieje.exe's start-up, loop, mouse poll and
// keyboard, ric's CCommandLine6, CXTimer, CCollisionInspector, CXRandom::random_vector. ric's row is put in place for a
// case (engine::swapGame), and the other games' rows are checked to keep their own behaviour where ric's splits
#include <doctest.h>

#include "engine/anim.h"
#include "engine/cmdline.h"
#include "engine/collision.h"
#include "engine/game.h"
#include "engine/game_core_ric.h"
#include "engine/input.h"
#include "engine/random.h"
#include "engine/rvecstatics.h"
#include "engine/timers.h"
#include "objects/behaviour.h"
#include "objects/savescale_riwc_ric.h"
#include "objects/joystick.h"
#include "objects/container.h"
#include "engine/engine.h"
#include "script/interp.h"
#include "script/cnv.h"
#include "objects/variable.h"
#include "platform/mousekeep.h"
#include "platform/pointers.h"

#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;

namespace {

struct RicScope {
    const engine::GameProfile* was;
    RicScope() : was(engine::swapGame(&engine::gameRic)) {}
    ~RicScope() { engine::swapGame(was); }
};

// a row with the new fields at their defaults, what rikn / rikwa / riwc have (the tests name no other game, so they
// stay in a build of ric alone)
const engine::GameProfile kPlain{.key = "plain", .crt = &engine::crtMsvcr80};
struct PlainScope {
    const engine::GameProfile* was;
    PlainScope() : was(engine::swapGame(&kPlain)) {}
    ~PlainScope() { engine::swapGame(was); }
};

bool strictStopsRic(const std::function<void()>& fn) {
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

struct KeyLog : engine::KeyListener {
    std::string log;
    void onKeyDown(int code) override { log += "d" + std::to_string(code) + " "; }
    void onKeyUp(int code) override { log += "u" + std::to_string(code) + " "; }
    void onChar(unsigned char c) override { log += std::string("c") + (char)c + " "; }
};

struct MouseLog : engine::MouseListener {
    std::string log;
    bool onMouseMove(int x, int y) override { return log += "m" + std::to_string(x) + "," + std::to_string(y) + " ", false; }
    bool onClick(int b, int, int) override { return log += "c" + std::to_string(b) + " ", false; }
    bool onRelease(int b, int, int) override { return log += "r" + std::to_string(b) + " ", false; }
    bool onDblClick(int, int) override { return log += "dbl ", false; }
};

}

TEST_CASE("ric's row: the core fields, and the other games' rows keep theirs") {
    const engine::GameProfile& r = engine::gameRic;
    CHECK(std::string(r.key) == "ric");
    CHECK(std::string(r.exeIni) == "Czarodzieje.ini");
    CHECK(r.crt == &engine::crtMsvcrtXp);
    CHECK(r.windowDomodal);
    CHECK(r.mouseDirect);
    CHECK(r.keyMessage == engine::keyboardTickRic);
    CHECK(r.timerRebase);
    CHECK(r.timerRemoveErases);
    CHECK(r.collisionAlphaAlways);
    CHECK(r.randomVectorBuffer == 1000);
    CHECK(r.randomVectorFaultAt == 1750);
    CHECK(!r.findCdAlways);
    CHECK(r.languageCount == 7);
    CHECK(r.languageFolderCount == 8);
    CHECK(std::string(r.languageFolders[7]) == "SLO");
    // CMC_Canvas_Runner::save 0x100570f0 / CMC_CanvasObserver_Runner::save 0x10059850: riwc's; no getFolderLocation
    CHECK(r.canvasSaveScaleDbl == objects::canvasSaveScaleRiwc);
    CHECK(r.observerSaveScaleDbl == objects::observerSaveScaleRiwc);
    CHECK(r.folderLocation == nullptr);
    // the fields are new: their defaults keep the other games as they were
    const engine::GameProfile& now = kPlain;
    CHECK(now.exeIni == nullptr);
    CHECK(!now.windowDomodal);
    CHECK(!now.mouseDirect);
    CHECK(now.keyMessage == nullptr);
    CHECK(!now.timerRemoveErases);
    CHECK(!now.collisionAlphaAlways);
    CHECK(now.randomVectorBuffer == 0);
    CHECK(!now.activateAppAlways);
    CHECK(!now.hotspotDownEndsCursor);
}

TEST_CASE("ric's CCommandLine6(char*) 0x100189e0 / parse 0x10018dc0: riwc's flags, no path") {
    engine::CommandLine6 cl;
    engine::commandLineRiwcRic(cl, "-window -hdd -path X -res 640 480");
    CHECK(cl.isWindowMode());
    CHECK(cl.isHdd());
    CHECK(cl.isMusicEnabled());
    CHECK(cl.w == 640);
    CHECK(cl.h == 480);
    CHECK(cl.path.empty());
    engine::CommandLine6 none;
    engine::commandLineRiwcRic(none, "");
    CHECK(!none.isWindowMode());
    CHECK(!none.isHdd());
    CHECK(none.w == 800);
    CHECK(none.h == 600);
}

TEST_CASE("ric's CKeyboard::onChar 0x100310a0: the letters by caps lock and shift, the digit row, space") {
    CHECK(engine::keyCharRic(0x1e, false, false) == 'a');
    CHECK(engine::keyCharRic(0x1e, true, false) == 'A');
    CHECK(engine::keyCharRic(0x1e, false, true) == 'A');
    CHECK(engine::keyCharRic(0x1e, true, true) == 'a');
    CHECK(engine::keyCharRic(0x02, true, false) == '1');
    CHECK(engine::keyCharRic(0x0b, false, false) == '0');
    CHECK(engine::keyCharRic(0x39, false, false) == ' ');
    // no keypad, no punctuation, no local table
    CHECK(engine::keyCharRic(0x4f, false, false) == -1);
    CHECK(engine::keyCharRic(0x0c, false, false) == -1);
}

TEST_CASE("ric's CKeyboard::tick 0x10030f70: the state table on each key message, auto repeat at 199 / 9 ms") {
    RicScope ric;
    engine::ManualClock clk;
    engine::Input in(clk);
    gfx::Canvas cv;
    KeyLog kl;
    in.addKeyListener(&kl);
    auto drain = [&] {
        while (in.pumpMessage(cv)) {}
    };
    clk.t = 1000;
    in.key(0x1e, true);
    CHECK(kl.log.empty());  // nothing before the message is pumped
    CHECK(in.pumpMessage(cv));
    CHECK(kl.log == "d30 ca ");
    // TranslateMessage's WM_CHAR is the next message, and nothing comes of it
    CHECK(in.waitingMessages() == 1);
    CHECK(in.pumpMessage(cv));
    CHECK(kl.log == "d30 ca ");
    // the system's repeat: held, not 200 ms of GetTickCount yet (its 15.625 ms steps: 1203 ms is the tick of 1187.5)
    kl.log.clear();
    clk.t = 1203;
    in.keyRepeat(0x1e);
    drain();
    CHECK(kl.log.empty());
    clk.t = 1204;  // the tick of 1203.125
    in.keyRepeat(0x1e);
    drain();
    CHECK(kl.log == "d30 ca ");
    // repeating: more than 9 ms since (1218 ms is still the tick 1203, 1219 the tick 1218.75)
    kl.log.clear();
    clk.t = 1218;
    in.keyRepeat(0x1e);
    drain();
    CHECK(kl.log.empty());
    clk.t = 1219;
    in.keyRepeat(0x1e);
    drain();
    CHECK(kl.log == "d30 ca ");
    // two keys before one message: one tick sees both, in code order; the later messages find nothing new
    kl.log.clear();
    in.key(0x1e, false);
    in.key(0x2a, true);
    in.key(0x11, true);
    in.pumpMessage(cv);
    CHECK(kl.log == "d17 cW u30 d42 ");
    kl.log.clear();
    drain();
    CHECK(kl.log.empty());
    // auto repeat off: a held key is told once
    in.autoRepeat = false;
    clk.t += 1000;
    in.keyRepeat(0x11);
    drain();
    CHECK(kl.log.empty());
}

TEST_CASE("ric's window messages: WM_SYSKEYDOWN with alt does not tick the keyboard, WM_CHAR only for a character key") {
    RicScope ric;
    engine::ManualClock clk;
    engine::Input in(clk);
    gfx::Canvas cv;
    KeyLog kl;
    in.addKeyListener(&kl);
    // alt down: WM_SYSKEYDOWN, no tick
    in.key(0x38, true);
    in.pumpMessage(cv);
    CHECK(kl.log.empty());
    // a with alt held: WM_SYSKEYDOWN and WM_SYSCHAR, no tick either
    in.key(0x1e, true);
    in.pumpMessage(cv);
    CHECK(kl.log.empty());
    CHECK(in.waitingMessages() == 1);
    in.pumpMessage(cv);
    // alt up while a is down: WM_SYSKEYUP; a up: WM_KEYUP, whose tick sees a up and alt up, both held before
    in.key(0x38, false);
    in.key(0x1e, false);
    in.pumpMessage(cv);
    CHECK(kl.log.empty());
    in.pumpMessage(cv);
    CHECK(kl.log.empty());  // neither was ever told down, so neither is told up
    // F1 gives no character: no WM_CHAR after it
    in.key(0x3b, true);
    in.pumpMessage(cv);
    CHECK(kl.log == "d59 ");
    CHECK(in.waitingMessages() == 0);
}

TEST_CASE("Czarodzieje.exe 0x4072c0: a move only when lX + lY != 0, the buttons against the exe's bytes") {
    RicScope ric;
    engine::ManualClock clk;
    engine::Input in(clk);
    gfx::Canvas cv;
    MouseLog ml;
    in.addMouseListener(&ml, 5);
    in.mouseMoved(10, 10);
    in.pollMouseDirect(cv);
    CHECK(ml.log == "m10,10 ");
    // lX + lY == 0: no move told, the cursor moved all the same
    ml.log.clear();
    in.mouseMoved(15, 5);
    in.pollMouseDirect(cv);
    CHECK(ml.log.empty());
    CHECK(in.mouseX() == 15);
    // a press and its release between two polls are never seen
    in.mouseButton(0, true);
    in.mouseButton(0, false);
    in.pollMouseDirect(cv);
    CHECK(ml.log.empty());
    in.mouseButton(0, true);
    in.pollMouseDirect(cv);
    in.pollMouseDirect(cv);
    CHECK(ml.log == "c0 ");
    in.mouseButton(0, false);
    in.pollMouseDirect(cv);
    CHECK(ml.log == "c0 r0 ");
    // inactive window: nothing
    ml.log.clear();
    in.windowActive = false;
    in.mouseMoved(30, 40);
    in.mouseButton(0, true);
    in.pollMouseDirect(cv);
    CHECK(ml.log.empty());
    in.windowActive = true;
    // a double click message reaches OnLButtonDblClk when pumped, with the window active
    in.postLButtonDblClk(30, 40);
    while (in.pumpMessage(cv)) {}
    CHECK(ml.log == "dbl ");
}

TEST_CASE("ric's CXTimer::remove 0x100dc720 deletes: a second remove takes the next entry, a pass skips a freed one") {
    RicScope ric;
    engine::ManualClock clk;
    engine::TimerList tl(clk);
    int a = 0, b = 0, id = 0;
    tl.add(&id, 10, [&] { a++; });
    tl.add(&id, 10, [&] { b++; });
    tl.remove(&id);
    CHECK(tl.find(&id) != nullptr);
    tl.remove(&id);
    CHECK(tl.find(&id) == nullptr);
    // removed by a firing earlier in the pass: guarded (strict stops)
    int x = 0, y = 0, idx = 0, idy = 0;
    tl.add(&idx, 10, [&] { x++, tl.remove(&idy); });
    tl.add(&idy, 10, [&] { y++; });
    clk.t += 20;
    tl.poll();
    CHECK(x == 1);
    CHECK(y == 0);
    CHECK(strictStopsRic([&] {
        engine::TimerList t2(clk);
        int p = 0, q = 0;
        t2.add(&p, 10, [&] { t2.remove(&q); });
        t2.add(&q, 10, [] {});
        clk.t += 20;
        t2.poll();
    }));
}

TEST_CASE("the other games' CXTimer::remove only flags (rikn 0x10001b54)") {
    PlainScope plain;
    engine::ManualClock clk;
    engine::TimerList tl(clk);
    int id = 0;
    tl.add(&id, 10, [] {});
    tl.remove(&id);
    tl.remove(&id);
    REQUIRE(tl.find(&id) != nullptr);
    CHECK(tl.find(&id)->removed);
}

TEST_CASE("ric's addMonitoredObject 0x100179d0: the alpha flag always set") {
    struct D : gfx::Drawable {
        bool isVisible() const override { return true; }
        void setVisible(bool) override {}
        gfx::Rect boundingBox() const override { return {0, 0, 1, 1}; }
        void draw(gfx::Surface&) override {}
        void drawAt(gfx::Surface&, int, int) override {}
    };
    D d1, d2;
    {
        RicScope ric;
        engine::CollisionInspector ci;
        ci.addMonitoredObject(&d1, false);
        CHECK(ci.find(&d1)->alpha);
    }
    PlainScope plain;
    engine::CollisionInspector ci;
    ci.addMonitoredObject(&d2, false);
    CHECK(!ci.find(&d2)->alpha);
}

TEST_CASE("ric's CXRandom::random_vector 0x100c60c0: no 10000 test, its buffer of 1000") {
    engine::seedRandom(7);
    {
        RicScope ric;
        CHECK(engine::randomVector(0, 5000, 1000, false).size() == 1000);
        // past the buffer the statics are emulated (test_rvecemu.cpp); the .rsrc write of slot 1750 stops
        CHECK(!strictStopsRic([] { (void)engine::randomVector(0, 5000, 1750, false); }));
        CHECK(strictStopsRic([] { (void)engine::randomVector(0, 5000, 1751, false); }));
        // with the guard the values come all the same
        CHECK(engine::randomVector(0, 5000, 1500, false).size() == 1500);
        engine::rvec::reset();
    }
    // rikn / rikwa: "Arguments error" past 10000
    PlainScope plain;
    CHECK(engine::randomVector(0, 50000, 20000, false).size() == 10000);
    engine::platformCounter();
}

TEST_CASE("ric's CMC_Keyboard::getKeySignal 0x1007a890: no digit names") {
    {
        RicScope ric;
        CHECK(std::string(engine::keySignalName(0x02)) == "");
        CHECK(std::string(engine::keySignalName(0x4f)) == "");
        CHECK(std::string(engine::keySignalName(0x1e)) == "A");
        CHECK(std::string(engine::keySignalName(0x01)) == "ESC");
    }
    PlainScope plain;
    CHECK(std::string(engine::keySignalName(0x02)) == "1");
    CHECK(std::string(engine::keySignalName(0x4f)) == "1");
}

TEST_CASE("ric's CMC_Joystick::tick 0x100794e0: signals at once, moves of 1024 or more, no poller") {
    RicScope ric;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    scene.setEngine(&eng);
    objects::Joystick j(&scene, nullptr);
    CHECK(j.name() == "JOYSTICK");
    CHECK(objects::Joystick::singletonRiwc == &j);
    j.attachTestDevice(2);
    objects::Joystick::State s;
    s.x = 30000;
    s.y = 30000;
    s.z = 30000;
    j.applyDirect(s);  // the first read only takes the values (-1 before)
    CHECK(j.x == 30000);
    s.x = 31023;  // 1023: no move
    s.y = 31024;  // 1024: a move
    s.buttons[1] = 0x80;
    j.applyDirect(s);
    CHECK(j.buttonState(1));
    CHECK(j.x == 31023);
    CHECK(j.y == 31024);
    script::Ctx ctx;
    script::Args none;
    CHECK(j.call(ctx, "ISLEFT", none).isNull());
}

TEST_CASE("ric's CWindow::QuitOnError 0x100e1b30: a box for 2000 only, and nothing stops") {
    CHECK(engine::quitOnErrorTextRic(2000, "x.img") == "Wystąpił błąd krytyczny, plik: x.img nie został odnaleziony.");
    CHECK(engine::quitOnErrorTextRic(0, "x.img").empty());
    CHECK(engine::quitOnErrorTextRic(2001, "x.img").empty());
    CHECK(!strictStopsRic([] { engine::quitOnErrorRic(2000, "x.img"); }));
}

TEST_CASE("todosweep: a finger's tap shorter than one poll is still seen under mouseDirect (touchButton)") {
    RicScope ric;
    engine::ManualClock clk;
    engine::Input in(clk);
    gfx::Canvas cv;
    MouseLog ml;
    in.addMouseListener(&ml, 5);
    in.mouseMoved(10, 10);
    in.pollMouseDirect(cv);
    ml.log.clear();
    // the tap's down and up before one poll: the poll sees it down, the next one up
    in.touchButton(0, true);
    in.touchButton(0, false);
    in.pollMouseDirect(cv);
    CHECK(ml.log == "c0 ");
    in.pollMouseDirect(cv);
    CHECK(ml.log == "c0 r0 ");
    // a longer touch: as the mouse
    ml.log.clear();
    in.touchButton(0, true);
    in.pollMouseDirect(cv);
    in.touchButton(0, false);
    in.pollMouseDirect(cv);
    CHECK(ml.log == "c0 r0 ");
}

// magic's duel recentres the pointer in its MOUSE:ONMOVE (Magic.cnv:1305, the parts that move the wand): a finger is
// told as the warp's point plus the way from the wand to the finger, times the speed factor the script divides it by,
// and the wand lands under it (GameProfile::recentredCursor / recentredDivisor, app_main.cpp touchUnderCursor)
TEST_CASE("ric magic: a finger puts the wand under it in one move, a slowing spell's speed factor too") {
    for (int speed : {1, 2}) {
        RicScope ric;
        engine::ManualClock clk;
        engine::Engine eng{&clk};
        objects::Container scene{nullptr, "MAGIC", objects::TScene};
        scene.setEngine(&eng);
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({
            "OBJECT=VARICURSORX", "VARICURSORX:TYPE=INTEGER", "VARICURSORX:VALUE=400",
            "OBJECT=VARICURSORY", "VARICURSORY:TYPE=INTEGER", "VARICURSORY:VALUE=300",
            "OBJECT=VARDTEMP0", "VARDTEMP0:TYPE=DOUBLE", "OBJECT=VARDTEMP1", "VARDTEMP1:TYPE=DOUBLE",
            "OBJECT=ARRSPEEDFACTOR", "ARRSPEEDFACTOR:TYPE=ARRAY",
            "OBJECT=MOUSE", "MOUSE:TYPE=MOUSE",
            "MOUSE:ONMOVE={VARDTEMP0^SET([MOUSE^GETPOSX()-400]);VARDTEMP1^SET([MOUSE^GETPOSY()-300]);"
            "VARDTEMP0^DIV(ARRSPEEDFACTOR^GET(0));VARDTEMP1^DIV(ARRSPEEDFACTOR^GET(0));VARICURSORX^ADD(VARDTEMP0);"
            "VARICURSORY^ADD(VARDTEMP1);VARICURSORX^CLAMP(0,800);VARICURSORY^CLAMP(0,600);MOUSE^SETPOSITION(400,300);}",
        }));
        eng.initObjects(eng.createObjects(&scene, f));
        script::Ctx ctx;
        ctx.cont = &scene;
        script::Args a{script::Value::ofInt(speed), script::Value::ofInt(speed)};
        scene.getObject("ARRSPEEDFACTOR")->call(ctx, "ADD", a);
        auto& in = eng.input();
        in.unitInitialize();
        in.unit().updated = true;
        in.unit().active = true;
        // __INIT__'s MOUSE^SETPOSITION(400,300): the exe's GetCursorPos is there at once
        script::Args c{script::Value::ofInt(400), script::Value::ofInt(300)};
        scene.getObject("MOUSE")->call(ctx, "SETPOSITION", c);
        CHECK(in.mouseX() == 400);
        CHECK(in.mouseY() == 300);
        auto wand = [&] {
            int x = 0, y = 0;
            REQUIRE(engine::game().recentredCursor(scene, x, y));
            return std::pair{x, y};
        };
        auto finger = [&](int fx, int fy) {
            int wx = 0, wy = 0;
            REQUIRE(in.lastWarp(wx, wy));
            auto [cx, cy] = wand();
            platform::Pointers::underDrawnCursor(wx, wy, cx, cy, fx, fy, engine::game().recentredDivisor(scene));
            in.mouseMoved(fx, fy);
            in.pollMouseDirect(eng.canvas());
        };
        // (not 600,100: lX + lY == 0 is no move to the exe's poll)
        // a slowing spell's speed factor 2 too (the wand gliding half way each time kept spells
        // from being cast): the way is told twice as long, the wand lands under the finger in one move
        finger(600, 150);
        CHECK(wand() == std::pair{600, 150});
        finger(620, 175);
        CHECK(wand() == std::pair{620, 175});
        // the script's own warp left the pointer at the centre again
        CHECK(in.mouseX() == 400);
        CHECK(in.mouseY() == 300);
    }
}

// an intended exception: SetCursorPos makes no device motion, so the polls tell no move
// after a script's warp; the guard tells one at the warp's point at the next poll. BLOOMOO_STRICT=1 keeps the dll's
// way: nothing until the hand moves
TEST_CASE("a warp with no move after it: told at the next poll by default, not in strict mode") {
    struct Strict {
        bool was = objects::strictMode();
        explicit Strict(bool on) { objects::strictMode() = on; }
        ~Strict() { objects::strictMode() = was; }
    };
    for (bool strict : {false, true}) {
        Strict s(strict);
        {
            // ric: Czarodzieje.exe 0x4072c0 tells OnMouseMove only for lX + lY != 0
            RicScope ric;
            engine::ManualClock clk;
            engine::Input in(clk);
            gfx::Canvas cv;
            MouseLog ml;
            in.addMouseListener(&ml, 5);
            in.mouseMoved(10, 10);
            in.passBegins();
            in.pollMouseDirect(cv);
            ml.log.clear();
            // a pass with no move: the script warps (magic's __INIT__)
            in.passBegins();
            in.setCursorPos(400, 300);
            CHECK(in.mouseX() == 400);
            in.passBegins();
            in.pollMouseDirect(cv);
            CHECK(ml.log == (strict ? "" : "m400,300 "));
            // a pass whose move made the script warp (magic's ONMOVE): no second move of it
            ml.log.clear();
            in.passBegins();
            in.mouseMoved(410, 300);
            in.pollMouseDirect(cv);
            in.setCursorPos(400, 300);
            in.passBegins();
            in.pollMouseDirect(cv);
            CHECK(ml.log == "m410,300 ");
        }
        {
            // rikn / rikwa / riwc: CDXMouse::tick (rikn 0x100d42b0) queues a move only for an X or Y record
            PlainScope plain;
            engine::ManualClock clk;
            engine::Input in(clk);
            gfx::Canvas cv;
            in.mouseMoved(10, 20);
            in.passBegins();
            in.tick();
            in.flush(cv);
            REQUIRE(in.dxPointX() == 10);
            in.passBegins();
            in.setCursorPos(50, 550);
            in.passBegins();
            in.tick();
            CHECK(in.dxPointX() == (strict ? 10 : 50));
            CHECK(in.dxPointY() == (strict ? 20 : 550));
        }
    }
}

// an intended exception: magic recentred the pointer at 400,300 and drew its wand elsewhere; when it ends,
// the pointer goes to where the wand was left and the game hears it there, so the next scene's cursor does not jump
// to 400,300 at the first move. BLOOMOO_STRICT=1: the dll's way, the pointer stays at the last warp
TEST_CASE("leaving magic: the pointer to the wand's place, told at the next poll; strict: left at the warp") {
    for (bool strict : {false, true}) {
        bool was = objects::strictMode();
        objects::strictMode() = strict;
        RicScope ric;
        engine::ManualClock clk;
        engine::Input in(clk);
        gfx::Canvas cv;
        MouseLog ml;
        in.addMouseListener(&ml, 5);
        int warped = -1;
        in.warpCursor = [&](int x, int) { warped = x; };
        in.passBegins();
        in.mouseMoved(420, 310);
        in.pollMouseDirect(cv);
        in.setCursorPos(400, 300);  // magic's ONMOVE
        ml.log.clear();
        warped = -1;
        in.leaveRecentred(613, 77);
        in.passBegins();
        in.pollMouseDirect(cv);
        if (strict) {
            CHECK(warped == -1);
            CHECK(in.mouseX() == 400);
            CHECK(ml.log.empty());
        } else {
            CHECK(warped == 613);
            CHECK(in.mouseX() == 613);
            CHECK(in.mouseY() == 77);
            CHECK(ml.log == "m613,77 ");
        }
        objects::strictMode() = was;
    }
}

// magic on the desktop with the system's pointer locked (the warps back to 400,300 at each move made
// a fast move a shake that macos enlarged the pointer for): the moves come relative (MouseKeep::Relative) from where
// the game's mouse is, the script sees what it sees with a warping pointer, and its SETPOSITION leaves the hidden
// pointer alone (Input::hostWarpOff)
TEST_CASE("ric magic, the pointer locked: the wand as with a warping pointer, no warp of the system's pointer") {
    const std::vector<std::pair<int, int>> moves = {{5, 0}, {40, -12}, {-3, 7}, {120, 33}, {-80, -60}, {1, 1}, {-2, 2}, {300, 0}, {-350, 250}};  // moves the screen holds (a locked one stops at its edges, as a fullscreen game's pointer)
    auto run = [&](bool locked, int& warps) {
        RicScope ric;
        engine::ManualClock clk;
        engine::Engine eng{&clk};
        objects::Container scene{nullptr, "MAGIC", objects::TScene};
        scene.setEngine(&eng);
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({
            "OBJECT=VARICURSORX", "VARICURSORX:TYPE=INTEGER", "VARICURSORX:VALUE=400",
            "OBJECT=VARICURSORY", "VARICURSORY:TYPE=INTEGER", "VARICURSORY:VALUE=300",
            "OBJECT=VARDTEMP0", "VARDTEMP0:TYPE=DOUBLE", "OBJECT=VARDTEMP1", "VARDTEMP1:TYPE=DOUBLE",
            "OBJECT=MOUSE", "MOUSE:TYPE=MOUSE",
            "MOUSE:ONMOVE={VARDTEMP0^SET([MOUSE^GETPOSX()-400]);VARDTEMP1^SET([MOUSE^GETPOSY()-300]);"
            "VARICURSORX^ADD(VARDTEMP0);VARICURSORY^ADD(VARDTEMP1);VARICURSORX^CLAMP(0,800);VARICURSORY^CLAMP(0,600);"
            "MOUSE^SETPOSITION(400,300);}",
        }));
        eng.initObjects(eng.createObjects(&scene, f));
        script::Ctx ctx;
        ctx.cont = &scene;
        auto& in = eng.input();
        in.unitInitialize();
        in.unit().updated = true;
        in.unit().active = true;
        // the system's pointer as the warp path has it (where SetCursorPos left it)
        int hostX = 400, hostY = 300;
        in.warpCursor = [&](int x, int y) {
            warps++;
            hostX = x, hostY = y;
        };
        in.hostWarpOff = locked;
        script::Args c{script::Value::ofInt(400), script::Value::ofInt(300)};
        scene.getObject("MOUSE")->call(ctx, "SETPOSITION", c);
        warps = 0;
        platform::MouseKeep::Relative rel;
        std::vector<std::pair<int, int>> wand;
        for (auto [dx, dy] : moves) {
            int x = 0, y = 0;
            if (locked) {
                REQUIRE(rel.step((float)dx, (float)dy, in.mouseX(), in.mouseY(), 800, 600, x, y));
            } else {
                // the warping pointer: from where it is (the last warp's point, or where a move the exe did not
                // tell left it: lX + lY == 0)
                x = hostX + dx, y = hostY + dy;
                hostX = x, hostY = y;
            }
            in.passBegins();
            in.mouseMoved(x, y);
            in.pollMouseDirect(eng.canvas());
            auto* vx = dynamic_cast<objects::Variable*>(scene.getVariable("VARICURSORX"));
            auto* vy = dynamic_cast<objects::Variable*>(scene.getVariable("VARICURSORY"));
            wand.push_back({vx->value().toInt(), vy->value().toInt()});
        }
        return wand;
    };
    int warpsWarping = 0, warpsLocked = 0;
    auto warping = run(false, warpsWarping);
    auto locked = run(true, warpsLocked);
    CHECK(locked == warping);
    CHECK(warpsWarping == (int)moves.size() - 1);  // (-2, 2): lX + lY == 0, no ONMOVE, no warp
    CHECK(warpsLocked == 0);
}
