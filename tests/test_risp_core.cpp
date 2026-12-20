// risp-core's rows: ReksioPiraci.exe's start-up, PIKLib61's
// CCommandLine6, CWindow::Tick (the FPS counter, processMessages) and its mouse handlers, the keyboard poll, CXTimer's
// live walk. risp's row is put in place for a case (engine::swapGame); the default row keeps its behaviour
#include <doctest.h>

#include "engine/cmdline.h"
#include "engine/collision.h"
#include "engine/game.h"
#include "engine/game_core_riu.h"
#include "engine/game_core_risp.h"
#include "engine/input.h"
#include "engine/timers.h"
#include "gfx/canvas.h"
#include "objects/behaviour.h"

#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;

namespace {

struct RispScope {
    const engine::GameProfile* was;
    RispScope() : was(engine::swapGame(&engine::rispRow())) {}
    ~RispScope() { engine::swapGame(was); }
};

bool strictStopsRisp(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        engine::swapGame(&engine::rispRow());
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

// a clock that moves on by one each time it is read
struct StepClock : engine::Clock {
    mutable uint32_t t = 1000;
    uint32_t now() const override { return t++; }
};

}

TEST_CASE("risp's row: the key, the start-up and core's fields") {
    const engine::GameProfile& g = engine::rispRow();
    CHECK(std::string(g.key) == "risp");
    CHECK(std::string(g.exeIni) == "Template.ini");
    CHECK(g.exeStartup == engine::exeStartupRisp);
    CHECK(g.commandLine == engine::commandLineRisp);
    CHECK(g.tickRiu);
    CHECK(g.tickFpsCount == engine::tickFpsCountRisp);
    CHECK(g.tickProcessMessages == engine::tickProcessMessagesRisp);
    CHECK(g.keyboardPoll == engine::keyboardTickRisp);
    CHECK(g.wndProcRiu);
    CHECK(g.collisionOnMove == engine::collisionOnMoveRiu);
    CHECK(g.animLinkedList);
    CHECK(g.randomTickCount);
    CHECK(g.timerLiveWalk);
    CHECK(g.timerRemoveErases);
    CHECK(g.mouseRisp);
    CHECK(g.noPublicTrash);
    // riu's row has none of risp's own
    CHECK(!engine::gameRiu.timerLiveWalk);
    CHECK(!engine::gameRiu.mouseRisp);
    CHECK(engine::gameRiu.tickFpsCount == nullptr);
}

TEST_CASE("risp's CCommandLine6 0x10014250 / parse 0x10014390: riu's flags without pf, vmem, cheat") {
    engine::CommandLine6 cl;
    engine::commandLineRisp(cl, "");
    CHECK(cl.isMusicEnabled());
    CHECK(cl.isSoundEnabled());
    CHECK(!cl.isWindowMode());
    CHECK(cl.isGFXEnabled());
    CHECK(!cl.isHdd());
    CHECK(!cl.isToRemove());
    int32_t w = 0, h = 0;
    cl.getResolution(w, h);
    CHECK(w == 800);
    CHECK(h == 600);
    engine::CommandLine6 c2;
    engine::commandLineRisp(c2, "-nosound /window -hdd -res 640 480 -entry S12 -remove");
    CHECK(c2.isMusicEnabled());
    CHECK(!c2.isSoundEnabled());
    CHECK(c2.isWindowMode());
    CHECK(c2.isHdd());
    c2.getResolution(w, h);
    CHECK(w == 640);
    CHECK(h == 480);
    CHECK(c2.entry == "S12");
    CHECK(c2.isToRemove());
    // 6.1 has no pf / vmem / cheat getter: the port leaves the bytes unwritten (strict stops on a read)
    CHECK(strictStopsRisp([] {
        engine::CommandLine6 c;
        engine::commandLineRisp(c, "-cheat");
        (void)c.isCheatMode();
    }));
}

TEST_CASE("risp's start-up: FindCD 0x1000b620 passes, no r*.dll in the data") {
    CHECK(!strictStopsRisp([] { (void)engine::exeStartupRisp(); }));
    std::fflush(nullptr);
    CHECK(engine::exeStartupRisp() == "dane/application.def");
}

TEST_CASE("risp's keyboard poll FUN_10024d60: repeat with no flag, a clock read per key, no digits") {
    RispScope risp;
    engine::ManualClock clk;
    engine::Input in(clk);
    KeyLog kl;
    in.addKeyListener(&kl);
    in.key(0x1e, true);
    CHECK(kl.log.empty());
    clk.t = 1000;
    engine::keyboardTickRisp(in, 0);
    CHECK(kl.log == "d30 ca ");
    kl.log.clear();
    // autoRepeat off: risp repeats all the same
    in.autoRepeat = false;
    clk.t = 1199;
    engine::keyboardTickRisp(in, 0);
    CHECK(kl.log.empty());
    clk.t = 1200;
    engine::keyboardTickRisp(in, 0);
    CHECK(kl.log == "d30 ca ");
    kl.log.clear();
    clk.t = 1210;
    engine::keyboardTickRisp(in, 0);
    CHECK(kl.log == "d30 ca ");
    kl.log.clear();
    in.key(0x1e, false);
    engine::keyboardTickRisp(in, 0);
    CHECK(kl.log == "u30 ");
    kl.log.clear();
    // the digit row: OnKeyDown, no character; space is ' '
    in.key(0x02, true);
    in.key(0x39, true);
    clk.t = 2000;
    engine::keyboardTickRisp(in, 0);
    CHECK(kl.log == "d2 d57 c  ");
    CHECK(engine::keyCharRisp(0x0b, false, false) == -1);
    CHECK(engine::keyCharRisp(0x10, true, false) == 'Q');
    CHECK(engine::keyCharRisp(0x10, false, false) == 'q');
}

TEST_CASE("risp's keyboard poll: GetTickCount per key") {
    RispScope risp;
    StepClock clk;
    engine::Input in(clk);
    KeyLog kl;
    in.addKeyListener(&kl);
    in.key(0x10, true);
    in.key(0x11, true);
    engine::keyboardTickRisp(in, 0);
    CHECK(kl.log == "d16 cq d17 cw ");
}

TEST_CASE("risp's CXTimer::domodal 0x1005b9b0: the live list, a removal moves the next one down") {
    RispScope risp;
    engine::ManualClock clk;
    engine::TimerList tl(clk);
    std::string log;
    int a = 0, b = 0, c = 0, d = 0;
    tl.add(&a, 10, [&] {
        log += "a ";
        tl.remove(&a);
    });
    tl.add(&b, 10, [&] { log += "b "; });
    tl.add(&c, 10, [&] {
        log += "c ";
        // an entry added in the walk with elapse 0 fires in the same pass
        tl.add(&d, 0, [&] { log += "d "; });
    });
    clk.t = 1010;
    tl.poll();
    // a removed itself: b moved to index 0 and is not looked at in this pass
    CHECK(log == "a c d ");
    log.clear();
    clk.t = 1020;
    tl.poll();
    CHECK(log == "b c d d ");
}

TEST_CASE("risp's CWindow mouse handlers: every listener hears a press, no window flag, appended listeners") {
    RispScope risp;
    engine::ManualClock clk;
    engine::Input in(clk);
    gfx::Canvas c;
    struct MouseLog : engine::MouseListener {
        std::string name;
        std::string* log;
        bool onMouseMove(int, int) override { return *log += "m" + name + " ", true; }
        bool onClick(int b, int, int) override { return *log += "c" + name + std::to_string(b) + " ", true; }
        bool onRelease(int b, int, int) override { return *log += "r" + name + std::to_string(b) + " ", true; }
        bool onDblClick(int, int) override { return *log += "d" + name + " ", true; }
    };
    std::string log;
    MouseLog a, b;
    a.name = "a";
    b.name = "b";
    a.log = b.log = &log;
    // registerMouseListener 0x10063880: no priority, appended
    in.addMouseListener(&a, 5);
    in.addMouseListener(&b, 0);
    in.mouseEnabled = false;
    in.onLButtonDown(c, 1, 1);
    in.onLButtonUp(c, 1, 1);
    in.onLButtonDblClk(1, 1);
    in.onRButtonDown(1, 1);
    // OnMouseMove stops at the first true
    in.onMouseMove(c, 1, 1);
    CHECK(log == "cb0 ca0 rb0 ra0 db da cb2 ca2 mb ");
    // the same listener twice is two entries; removal takes the first
    in.addMouseListener(&a, 0);
    in.removeMouseListener(&a);
    log.clear();
    in.onLButtonDown(c, 1, 1);
    CHECK(log == "ca0 cb0 ");
}

TEST_CASE("risp's Tick FPS counter 0x10062160: a mark, a second, the count") {
    engine::tickFpsResetRisp();
    engine::tickFpsCountRisp(5000);
    engine::tickProcessMessagesRisp();
    engine::tickProcessMessagesRisp();
    CHECK(engine::tickFpsFramesRisp() == 2);
    engine::tickFpsCountRisp(6000);
    CHECK(engine::tickFpsFramesRisp() == 2);
    engine::tickFpsCountRisp(6001);
    CHECK(engine::tickFpsFramesRisp() == 0);
    engine::tickFpsResetRisp();
}
