// riu-core-lw's rows: riu's CWindow parts (engine/window_riu.h)
#include <doctest.h>

#include "engine/cmdline.h"
#include "engine/game.h"
#include "engine/input.h"
#include "engine/rvecstatics.h"
#include "engine/timers.h"
#include "engine/window_riu.h"
#include "gfx/canvas.h"
#include "objects/behaviour.h"

#include <cstdio>
#include <functional>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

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
    return !(WIFEXITED(st) && WEXITSTATUS(st) == 0);
}

struct OsLog : engine::WindowRiuOs {
    std::string log;
    uint16_t atom = 0;
    uintptr_t window = 0;
    uint32_t last = 0x57;
    int messageBox(uintptr_t h, const std::string& t, const std::string& c, uint32_t type) override {
        log += "box(" + std::to_string(h) + "," + t + "," + c + "," + std::to_string(type) + ") ";
        return 1;
    }
    uint16_t registerClass(uintptr_t inst, const std::string& cls, uint32_t icon, uint32_t cur, uintptr_t menu,
                           uintptr_t* cursor) override {
        log += "class(" + std::to_string(inst) + "," + cls + "," + std::to_string(icon) + "," + std::to_string(cur) +
               "," + std::to_string(menu) + ") ";
        *cursor = 0x77;
        return atom;
    }
    uint32_t getLastError() override { return last; }
    int getSystemMetrics(int i) override { return i; }
    uintptr_t createWindow(const std::string& cls, const std::string& t, uint32_t style, int w, int h, uintptr_t m,
                           uintptr_t inst) override {
        char b[64];
        std::snprintf(b, sizeof b, "%x", style);
        log += "create(" + cls + "," + t + "," + b + "," + std::to_string(w) + "," + std::to_string(h) + "," +
               std::to_string(m) + "," + std::to_string(inst) + ") ";
        return window;
    }
    void setMenu(uintptr_t, uintptr_t m) override { log += "menu(" + std::to_string(m) + ") "; }
    void showWindow(uintptr_t h, int c) override { log += "show(" + std::to_string(h) + "," + std::to_string(c) + ") "; }
    void updateWindow(uintptr_t) override { log += "update "; }
    void setFocus(uintptr_t) override { log += "focus "; }
    void postQuitMessage(int c) override { log += "quit(" + std::to_string(c) + ") "; }
    uintptr_t createDialog(uintptr_t, int id, uintptr_t) override {
        log += "dialog(" + std::to_string(id) + ") ";
        return 9;
    }
};

struct Target : engine::WindowRiuMessageTarget {
    std::string* log;
    int answer;
    Target(std::string* l, int a) : log(l), answer(a) {}
    int onMessage(engine::WindowRiuMessage& m) override {
        *log += "msg" + std::to_string(m.code) + " ";
        return answer;
    }
    void onAnswer(engine::WindowRiuMessage& m) override { *log += "ans" + std::to_string(m.result) + " "; }
};

struct Big : engine::WindowRiuBigFile {
    int f = 0;
    bool fileExists(const std::string& n) override { return n == "a"; }
    bool dirExists(const std::string& n) override { return n == "d"; }
    const void* file() const override { return &f; }
    int seek(int o, int) override { return 100 + o; }
    int tell() override { return 7; }
};

struct File : engine::WindowRiuFile {
    int seek(int o, int w) override { return o * 10 + w; }
    int tell() override { return 3; }
};

}  // namespace

TEST_CASE("riu CWindow: the getters, the ctor of a window handle and the clip rects") {
    engine::WindowRiu w(0x1234, 800, 600);
    CHECK(w.hwnd == 0x1234);
    CHECK(w.sizeW == 800);
    CHECK(w.getGlobalRect().x1 == 800);
    CHECK(w.getGlobalRect().y1 == 600);
    CHECK(w.getGlobalRect().x0 == 0);
    CHECK(w.mouseOn);
    CHECK(w.flagC0);
    CHECK(!w.windowMode);
    // the client rect is 0 until OnMove / SetDisplayMode / CreateSurface set it
    CHECK(w.width() == 0);
    w.client = {10, 20, 810, 620};
    CHECK(w.width() == 800);
    CHECK(w.height() == 600);
    w.setClippingIn({1, 2, 3, 4});
    CHECK(w.clipIn.x1 == 3);
    w.setClippingOut({5, 6, 7, 8});
    CHECK(w.clipOut.y0 == 6);
    int x = 0;
    w.setUnitContainer(&x);
    CHECK(w.getUnitContainer() == &x);
    w.quit();
    CHECK(w.quitting);
}

TEST_CASE("riu CWindow::ShowError, InitApplication, InitInstance") {
    OsLog os;
    engine::WindowRiu w;
    w.os = &os;
    w.title = "Reksio i Ufo";
    w.className = "Ufo";
    w.instance = 5;
    w.showError();
    CHECK(os.log.empty());
    w.error = 3000;
    w.showError();
    CHECK(os.log == "box(0,Brak płyty CD.,Reksio i Ufo,0) ");
    os.log.clear();
    w.error = 0;
    // a failed RegisterClassA: +8 the last error; the cursor kept anyway; 0 returned
    CHECK(w.initApplication(0x65, 0x66, -1) == 0);
    CHECK(os.log == "class(5,Ufo,101,102,0) ");
    CHECK(w.mainCursor == 0x77);
    CHECK(w.error == 0x57);
    os.log.clear();
    w.error = 0;
    os.atom = 1;
    w.initApplication(1, 2, 0x10067);
    CHECK(os.log == "class(5,Ufo,1,2,103) ");
    CHECK(w.error == 0);
    os.log.clear();
    // full screen: 0 x 0, WS_POPUP; a failed window -1 and the last error
    w.sizeW = 800;
    w.sizeH = 600;
    CHECK(w.initInstance(false) == -1);
    CHECK(os.log == "create(Ufo,Reksio i Ufo,80000000,0,0,0,5) ");
    CHECK(w.error == 0x57);
    os.log.clear();
    w.error = 0;
    os.window = 42;
    w.menu = 3;
    w.showCmd = 1;
    CHECK(w.initInstance(true) == 0);
    // SM_CXFRAME + width, SM_CYFRAME + SM_CYMENU + SM_CYCAPTION + height (the fake metrics are their indexes)
    CHECK(os.log == "create(Ufo,Reksio i Ufo,10ca0000,832,652,3,5) menu(3) show(42,1) update focus ");
    CHECK(w.hwnd == 42);
}

TEST_CASE("riu CWindow::OnMove, Center, OnDestroy, OnWindowCommand") {
    OsLog os;
    engine::WindowRiu w;
    w.os = &os;
    w.sizeW = 800;
    w.sizeH = 600;
    int refresh = 0;
    static std::string moved;
    moved.clear();
    auto mv = [](void*, int x, int y) { moved += std::to_string(x) + "," + std::to_string(y) + " "; };
    auto inv = [](void*) { moved += "inv "; };
    CHECK(w.onMove(5, 6, mv, inv) == 0);
    CHECK(w.client.x1 == 0);  // full screen: nothing
    w.windowMode = true;
    w.onMove(5, 6, mv, inv);
    CHECK(w.client.x0 == 5);
    CHECK(w.client.x1 == 805);
    CHECK(w.client.y1 == 606);
    CHECK(moved.empty());  // no refresh screen
    w.refresh = &refresh;
    w.onMove(1, 2, mv, inv);
    CHECK(moved == "1,2 inv ");
    moved.clear();
    w.client = {0, 0, 800, 600};
    w.global = {0, 0, 800, 600};
    w.center(640, 481, mv);
    CHECK(moved == "80,59 ");
    CHECK(w.global.x0 == 80);
    CHECK(w.global.y1 == 659);
    CHECK(w.onDestroy() == 0);
    CHECK(os.log == "quit(0) ");
    os.log.clear();
    int app = 0;
    static std::string cmds;
    cmds.clear();
    w.application = &app;
    auto ac = [](void*, int id) { cmds += std::to_string(id) + " "; };
    w.onWindowCommand(0x9c42, ac);
    CHECK(w.dialogKind == 0xd);
    CHECK(os.log == "dialog(107) show(9,5) ");
    w.onWindowCommand(0x9c43, ac);
    CHECK(w.dialogKind == 5);
    w.onWindowCommand(7, ac);
    CHECK(!w.quitting);
    w.onWindowCommand(0x9c41, ac);
    CHECK(w.quitting);
    CHECK(cmds == "40002 40003 7 40001 ");
    CHECK(strictStops([] {
        engine::WindowRiu x;
        x.center(1, 1);
    }));
}

TEST_CASE("riu CWindow: the file tests without and with a big file, FSeek / FTell") {
    engine::WindowRiu w;
    File f;
    CHECK(!w.fileExists("a"));
    CHECK(!w.dirExists("d"));
    CHECK(w.fSeek(&f, 4, 1) == 41);
    CHECK(w.fTell(&f) == 3);
    Big b;
    w.bigFile = &b;
    CHECK(w.resource() == &b);
    CHECK(w.fileExists("a"));
    CHECK(!w.fileExists("b"));
    CHECK(w.dirExists("d"));
    // the big file's own CFile goes to the big file, another one to CFile
    CHECK(w.fSeek(reinterpret_cast<engine::WindowRiuFile*>(&b.f), 4, 0) == 104);
    CHECK(w.fTell(reinterpret_cast<engine::WindowRiuFile*>(&b.f)) == 7);
    CHECK(w.fSeek(&f, 2, 0) == 20);
}

TEST_CASE("riu CWindow::QuitOnError: the box for 2000 only, with the window's title") {
    OsLog os;
    engine::WindowRiu w;
    w.os = &os;
    w.title = "Reksio i Ufo";
    w.hwnd = 3;
    w.quitOnError(5, "x");
    CHECK(os.log.empty());
    w.quitOnError(2000, "CImage::>a.img");
    CHECK(os.log == "box(3,Wystąpił błąd krytyczny, plik: CImage::>a.img nie został odnaleziony.,Reksio i Ufo,16) ");
    CHECK(engine::WindowRiu::quitOnErrorText(1, "a").empty());
}

TEST_CASE("riu CWindow::postMessage / processMessages") {
    engine::WindowRiu w;
    std::string log;
    Target rcv(&log, 7), snd(&log, 0);
    auto* a = new engine::WindowRiuMessage{&snd, &rcv, 1, 0, 0, true};
    auto* b = new engine::WindowRiuMessage{&snd, &rcv, 2, 0, 0, false};
    w.postMessage(a);
    w.postMessage(b);
    w.postMessage(nullptr);
    w.processMessages();
    CHECK(log == "msg1 ans7 msg2 ");
    CHECK(w.messages.empty());
    CHECK(strictStops([] {
        engine::WindowRiu x;
        x.postMessage(new engine::WindowRiuMessage{});
        x.processMessages();
    }));
    // the loop ends at a null it popped; with nothing queued the pop reads the empty fifo's front: strict stops
    CHECK(strictStops([] {
        engine::WindowRiu x;
        x.processMessages();
    }));
    std::deque<void*> l{(void*)1, (void*)2};
    CHECK(engine::lifoPopRiu(l) == (void*)2);
    CHECK(engine::lifoPopRiu(l) == (void*)1);
    CHECK(engine::lifoPopRiu(l) == nullptr);
    CHECK(strictStops([] {
        std::deque<void*> e;
        engine::lifoPopRiu(e);
    }));
}

TEST_CASE("riu CWindow: the log and GetCurrentUnit") {
    engine::windowDestroyLogRiu();
    CHECK(engine::windowRiuLog() == nullptr);
    engine::windowCreateLogRiu();
    engine::WindowRiuLog* l = engine::windowRiuLog();
    REQUIRE(l != nullptr);
    CHECK(l->name == "Log.log");
    engine::windowCreateLogRiu();
    CHECK(engine::windowRiuLog() == l);
    engine::windowToLogRiu("a", false);
    CHECK(l->lines.empty());
    engine::windowToLogRiu("b", true);
    REQUIRE(l->lines.size() == 1);
    CHECK(l->lines[0] == "b\n");
    engine::windowDestroyLogRiu();
    CHECK(engine::windowRiuLog() == nullptr);
    CHECK(strictStops([] { engine::windowToLogRiu("c", true); }));
    CHECK(engine::realtimeLogLineRiu("x\n") == "x");
    CHECK(engine::realtimeLogLineRiu("x") == "x");

    engine::WindowRiu w;
    static int unit = 0, container = 0;
    auto cof = [](void*) -> void* { return &container; };
    auto cur = [](void*) -> void* { return &unit; };
    CHECK(w.getCurrentUnit(cof, cur) == nullptr);
    int app = 0;
    w.application = &app;
    CHECK(w.getCurrentUnit(cof, cur) == &unit);
    CHECK(w.getCurrentUnit([](void*) -> void* { return nullptr; }, cur) == nullptr);
}

namespace {
struct Dot : gfx::Drawable {
    bool isVisible() const override { return true; }
    void setVisible(bool) override {}
    gfx::Rect boundingBox() const override { return {0, 0, 1, 1}; }
    void draw(gfx::Surface&) override {}
    void drawAt(gfx::Surface&, int, int) override {}
};
struct DragLog : engine::DragTarget {
    std::string log;
    gfx::Canvas* c = nullptr;
    gfx::Drawable* g = nullptr;
    engine::Unit* u = nullptr;
    void dragEnable(bool on) override { log += on ? "enable " : "disable "; }
    void onStartDragging(int, int) override { log += "start "; }
    void onDragging(int, int) override { log += "drag "; }
    void onEndDragging(int, int) override {
        log += "end(prio " + std::to_string(c->priority(g)) + (u->dragging ? ", dragging) " : ") ");
    }
    void moveDragged(gfx::Drawable*, int, int) override {}
};
}  // namespace

TEST_CASE("riu CUnit6::onEndDragging: the target first, the priority put back after") {
    for (bool riu : {false, true}) {
        engine::GameProfile p{.key = "t", .crt = &engine::crtMsvcr80};
        p.unitEndDragPriorityAfter = riu;
        const engine::GameProfile* was = engine::swapGame(&p);
        gfx::Canvas c;
        Dot d;
        c.put(&d, 5);
        engine::Unit u;
        DragLog t;
        t.c = &c;
        t.g = &d;
        t.u = &u;
        u.startDragging(c, &d, 1, 1, &t);
        CHECK(c.priority(&d) == 10000);
        u.endDragging(2, 2);
        CHECK(c.priority(&d) == 5);
        CHECK(!u.dragging);
        CHECK(u.dragged == nullptr);
        // the shared order (ric's 0x100df330): the priority back first; riu: the target sees the drag priority and
        // +0x2c still set
        CHECK(t.log == (riu ? "start enable end(prio 10000, dragging) " : "start enable end(prio 5) "));
        engine::swapGame(was);
    }
}

TEST_CASE("CUnit6::onMouseMove: rikn returns onDragging's answer, the ungated rows false (riu 0x1009f490)") {
    for (bool ungated : {false, true}) {
        engine::GameProfile p{.key = "t", .crt = &engine::crtMsvcr80};
        p.mouseListenersUngated = ungated;
        const engine::GameProfile* was = engine::swapGame(&p);
        gfx::Canvas c;
        Dot d;
        c.put(&d, 5);
        engine::Unit u;
        DragLog t;
        t.c = &c;
        t.g = &d;
        t.u = &u;
        CHECK_FALSE(u.onMouseMove(3, 3));
        u.startDragging(c, &d, 1, 1, &t);
        // during a drag: rikn's 0x10028580 hands back onDragging's AL; riwc / ric / riu / risp CMouseListener::onClick
        CHECK(u.onMouseMove(4, 4) == !ungated);
        u.endDragging(5, 5);
        engine::swapGame(was);
    }
}

TEST_CASE("riu CHotSpot::OnMouseMove 0x100277e0: the focus off walk has no priority window") {
    struct Spot : engine::HotSpot {
        std::string* log;
        int onFocusOff(int, int) override { return *log += "off ", 0; }
    };
    for (bool riu : {false, true}) {
        engine::GameProfile p{.key = "t", .crt = &engine::crtMsvcr80};
        p.hotspotNoPriorityWindow = riu;
        const engine::GameProfile* was = engine::swapGame(&p);
        engine::ManualClock clk;
        engine::Input in(clk);
        gfx::Canvas c;
        std::string log;
        Spot h;
        h.log = &log;
        h.enabled = true;
        h.focused = true;
        h.rect = {0, 0, 10, 10};
        // a priority below the default min (0)
        h.prio = -5;
        in.addHotSpot(&h);
        in.onMouseMove(c, 50, 50);
        CHECK(log == (riu ? "off " : ""));
        CHECK(h.focused == !riu);
        in.removeHotSpot(&h);
        engine::swapGame(was);
    }
}

TEST_CASE("riu CCommandLine6(int, char**) 0x100153b0: the tokens as given, the same defaults and parse") {
    engine::CommandLine6 cl;
    engine::commandLineRiuArgv(cl, {"-nosound", "-res", "640", "480", "-entry", "a b"});
    CHECK(cl.isMusicEnabled());
    CHECK(!cl.isSoundEnabled());
    CHECK(cl.isGFXEnabled());
    int32_t w = 0, h = 0;
    cl.getResolution(w, h);
    CHECK(w == 640);
    CHECK(h == 480);
    // a token keeps its blank (no split)
    CHECK(cl.entry == "a b");
}

// random_vector's overrun on riu's statics (rvecstatics.h kRvecSlotsRiu)
TEST_CASE("riu rvec: the window pointer, s_bLock and the frame byte in the window procedure") {
    engine::GameProfile p = engine::riuRow();
    const engine::GameProfile* was = engine::swapGame(&p);
    engine::rvec::reset();
    engine::ManualClock clk;
    engine::Input in(clk);
    gfx::Canvas c;
    struct Clicks : engine::MouseListener {
        int n = 0;
        bool onClick(int, int, int) override { return ++n, false; }
    } ml;
    in.addMouseListener(&ml, 0);
    // s_bLock written non zero: no button message is dispatched until CSound4::load writes it back
    engine::rvec::write(1029, 0x0101);
    in.riuFrameRan = true;
    in.mouseButton(0, true);
    while (in.dispatchRiu(c)) {}
    CHECK(ml.n == 0);
    engine::rvec::mouseLockWritten();
    CHECK(engine::rvec::value(1029) == 0x0100);
    // the frame byte as random_vector wrote it (1): a press goes through, then it is the dll's (0)
    in.riuFrameRan = false;
    in.mouseButton(0, false);
    in.mouseButton(0, true);
    while (in.dispatchRiu(c)) {}
    CHECK(ml.n == 1);
    CHECK(engine::rvec::value(1029) == 0);
    // the window pointer written 0: every message goes to DefWindowProcA
    engine::rvec::write(1026, 0);
    in.riuFrameRan = true;
    in.mouseButton(0, false);
    in.mouseButton(0, true);
    while (in.dispatchRiu(c)) {}
    CHECK(ml.n == 1);
    engine::rvec::reset();
    engine::swapGame(was);
    CHECK(strictStops([] {
        engine::GameProfile q = engine::riuRow();
        engine::swapGame(&q);
        engine::ManualClock k;
        engine::Input i2(k);
        gfx::Canvas cv;
        engine::rvec::write(1026, 0x1234);
        i2.mouseButton(0, true);
        while (i2.dispatchRiu(cv)) {}
    }));
}

TEST_CASE("riu rvec: exePath is a CXString of 0xc bytes, the log pointers") {
    engine::GameProfile p = engine::riuRow();
    const engine::GameProfile* was = engine::swapGame(&p);
    engine::rvec::reset();
    CHECK(engine::rvec::cxCopy(1022, "x") == engine::rvec::Cx::Original);
    engine::rvec::write(1023, 0);
    CHECK(engine::rvec::cxCopy(1022, "x") == engine::rvec::Cx::Empty);
    engine::rvec::write(1023, -1);  // malloc(0), ""
    CHECK(engine::rvec::cxCopy(1022, "x") == engine::rvec::Cx::Empty);
    engine::rvec::reset();
    engine::windowDestroyLogRiu();
    // a written pLog: createLog makes none
    engine::rvec::write(1027, 5);
    engine::windowCreateLogRiu();
    CHECK(engine::windowRiuLog() == nullptr);
    engine::rvec::write(1027, 0);
    engine::windowCreateLogRiu();
    CHECK(engine::windowRiuLog() != nullptr);
    CHECK(!engine::rvec::written(1027));
    engine::windowDestroyLogRiu();
    CHECK(!engine::rvec::realtimeLogSet("x"));
    engine::rvec::reset();
    engine::swapGame(was);
    auto riu = [] {
        static engine::GameProfile q = engine::riuRow();
        engine::swapGame(&q);
        engine::rvec::reset();
    };
    CHECK(strictStops([&] {
        riu();
        engine::rvec::write(1023, 5);
        engine::rvec::cxCopy(1022, "x");
    }));
    CHECK(strictStops([&] {
        riu();
        engine::rvec::write(1023, (int32_t)0xffffffe5);
        engine::rvec::cxCopy(1022, "x");
    }));
    CHECK(strictStops([&] {
        riu();
        engine::windowCreateLogRiu();
        engine::rvec::write(1027, 7);
        engine::windowToLogRiu("a", true);
    }));
    CHECK(strictStops([&] {
        riu();
        engine::rvec::write(1028, 9);
        engine::windowSendRiu("a");
    }));
}
