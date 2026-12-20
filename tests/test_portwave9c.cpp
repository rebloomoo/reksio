// port wave 9c: the graphics core's dead exports of CSurface, CDirectDrawSurface, CRefreshScreen,
// CColor, CPattern and CCanvas. no script of RiKN or RiKwA reaches any of them; each case from the
// decompile or the listing
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>

#include "engine/dllmisc.h"
#include "engine/engine.h"
#include "engine/window.h"
#include "gfx/canvas.h"
#include "gfx/refreshscreen.h"
#include "objects/canvasobj.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/pattern.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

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

gfx::Surface surf(int w, int h) {
    gfx::Surface s;
    s.resize(w, h);
    return s;
}
uint16_t px(const gfx::Surface& s, int x, int y) { return s.px[(size_t)y * s.w + x]; }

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
};

// a DirectDraw surface that records its calls and answers from a script
struct FakeDds : engine::DdSurface {
    std::vector<std::string> calls;
    std::vector<int32_t> lockAnswers;
    uintptr_t lockSurface = 0x1234;
    uintptr_t dcToGive = 77;
    int32_t getDC(uintptr_t* hdc) override {
        calls.push_back("getDC");
        *hdc = dcToGive;
        return 0;
    }
    int32_t isLost() override { return 0; }
    int32_t lock(const void* rect, engine::DdSurfaceDesc* d, uint32_t flags, uintptr_t ev) override {
        calls.push_back("lock");
        CHECK(rect == nullptr);
        CHECK(flags == 0);
        CHECK(ev == 0);
        CHECK(d->size == 0x7c);
        CHECK(d->flags == 1);
        CHECK(d->backBufferCount == 1);
        CHECK(d->caps == 0x200);
        int32_t a = 0;
        if (!lockAnswers.empty()) {
            a = lockAnswers.front();
            lockAnswers.erase(lockAnswers.begin());
        }
        if (a == 0) d->surface = lockSurface;
        return a;
    }
    int32_t releaseDC(uintptr_t hdc) override {
        calls.push_back("releaseDC " + std::to_string(hdc));
        return 0;
    }
    int32_t restore() override {
        calls.push_back("restore");
        return 0;
    }
    int32_t unlock(const void* rect) override {
        calls.push_back(rect ? "unlock rect" : "unlock");
        return 0;
    }
};

struct FakeOs : engine::SurfaceOs {
    int64_t counter = 0, freq = 1000;
    std::vector<std::string> texts;
    bool queryPerformanceCounter(int64_t* out) override {
        *out = counter;
        return true;
    }
    bool queryPerformanceFrequency(int64_t* out) override {
        *out = freq;
        return true;
    }
    bool textOut(uintptr_t hdc, int32_t x, int32_t y, const std::string& t) override {
        CHECK(x == 10);
        CHECK(y == 10);
        texts.push_back(std::to_string(hdc) + ":" + t);
        return true;
    }
};

}  // namespace

TEST_CASE("CSurface's getters and setters N 0x1000ecd0 .. 0x1000eda0") {
    engine::WindowSurface s;
    s.width = 800;
    s.height = 600;
    s.bpp = 16;
    s.screen = 0x5000;
    int dummy = 0;
    s.setSecondaryDisplay(&dummy);
    CHECK(s.secondary == &dummy);
    CHECK(s.getWidth() == 800);
    CHECK(s.getHeight() == 600);
    int32_t w = 0, h = 0;
    s.getScreenSize(w, h);
    CHECK(w == 800);
    CHECK(h == 600);
    CHECK(s.getBpp() == 16);
    CHECK(s.getScreenPtr() == 0x5000);
    FakeDds prim, back;
    s.primary = &prim;
    CHECK(s.getPrimaryBufferInterface() == &prim);
    CHECK_FALSE(s.isFlippingEnabled());
    s.backBuffer = &back;
    CHECK(s.getBackBufferInterface() == &back);
    CHECK(s.isFlippingEnabled());
    CHECK(s.getDirectDrawInterface() == nullptr);
    // Blt forwards to the present; no hook: nothing
    s.blt(nullptr, 1, 2, nullptr);
    static int hooked = 0;
    s.bltHook = [](engine::WindowSurface&, void*, int32_t x, int32_t y, const void*) { hooked = x * 10 + y; };
    s.blt(nullptr, 3, 4, nullptr);
    CHECK(hooked == 34);
    s.enumDisplayModes();
}

TEST_CASE("CSurface::Lock N 0x100cfb00: lost restores and locks again, still drawing locks again") {
    engine::WindowSurface s;
    FakeDds p;
    s.primary = &p;
    s.lock();
    CHECK(s.screen == 0x1234);
    CHECK(p.calls == std::vector<std::string>{"lock"});
    p.calls.clear();
    s.screen = 0;
    p.lockAnswers = {engine::kDdErrSurfaceLost, engine::kDdErrWasStillDrawing, engine::kDdErrWasStillDrawing, 0};
    s.lock();
    CHECK(p.calls == std::vector<std::string>{"lock", "restore", "lock", "lock", "lock"});
    CHECK(s.screen == 0x1234);
    p.calls.clear();
    p.lockAnswers = {engine::kDdErrWasStillDrawing, 0};
    s.lock();
    CHECK(p.calls == std::vector<std::string>{"lock", "lock"});
    // any other answer: +0x1c the desc's lpSurface, 0 when Lock did not write it
    p.calls.clear();
    s.screen = 9;
    p.lockAnswers = {engine::kEFail};
    s.lock();
    CHECK(s.screen == 0);
    // after a lost surface the loop takes whatever the next Lock says
    p.calls.clear();
    p.lockAnswers = {engine::kDdErrSurfaceLost, engine::kEFail};
    s.screen = 9;
    s.lock();
    CHECK(p.calls == std::vector<std::string>{"lock", "restore", "lock"});
    CHECK(s.screen == 0);
    s.unlock();
    CHECK(p.calls.back() == "unlock");
    // the port makes no DirectDraw object: null pointers are strict stops
    CHECK(strictStops([] {
        engine::WindowSurface t;
        t.lock();
    }));
    CHECK(strictStops([] {
        engine::WindowSurface t;
        t.waitForVB();
    }));
    // the refused interfaces stop as well; the guard answers E_FAIL
    CHECK(strictStops([] {
        engine::WindowSurface t;
        t.primary = &engine::refusedDdSurface();
        t.lock();
    }));
    engine::WindowSurface g;
    g.primary = &engine::refusedDdSurface();
    g.screen = 5;
    g.lock();
    CHECK(g.screen == 0);
}

TEST_CASE("CSurface::ShowFPS N 0x100cfbf0 and 0x100cfda0") {
    engine::WindowSurface s;
    FakeDds p;
    s.primary = &p;
    FakeOs os;
    auto& st = engine::fpsStatics();
    st = {};
    os.counter = 100;
    s.showFps(0, 0, nullptr, os);  // frames 0: the start taken
    CHECK(st.start == 100);
    CHECK(st.frames == 1);
    CHECK(os.texts.back() == "77:FPS: 0   ");
    CHECK(p.calls == std::vector<std::string>{"getDC", "releaseDC 77"});
    os.counter = 500;
    s.showFps(0, 0, nullptr, os);  // not a second yet
    CHECK(st.frames == 2);
    os.counter = 1100;
    s.showFps(0, 0, nullptr, os);  // a second: shown = 2, the count -1 then + 1
    CHECK(st.shown == 2);
    CHECK(st.frames == 0);
    CHECK(os.texts.back() == "77:FPS: 2   ");
    s.showFps(0, 0, nullptr, os);  // count 0 again: a new start
    CHECK(st.start == 1100);
    CHECK(st.frames == 1);

    os.texts.clear();
    s.showFps(42u, os);
    CHECK(os.texts.back() == "77:FPS: 42   ");
    // %d of the ulong
    s.showFps(0xffffffffu, os);
    CHECK(os.texts.back() == "77:FPS: -1   ");
    // 8 digits: 17 bytes into 16, the cookie check ends the process
    CHECK(strictStops([&] {
        engine::WindowSurface t;
        FakeDds q;
        t.primary = &q;
        FakeOs o;
        t.showFps(12345678u, o);
    }));
    CHECK_FALSE(strictStops([&] {
        engine::WindowSurface t;
        FakeDds q;
        t.primary = &q;
        FakeOs o;
        t.showFps(1234567u, o);
    }));
    CHECK(strictStops([] {
        engine::WindowSurface t;
        t.showFps(1u);
    }));
    st = {};
}

TEST_CASE("CDirectDrawSurface's exports N 0x100b2970 .. 0x100b2ce0 and Blt N 0x100265d0") {
    engine::DdSurfaceParts d;
    FakeDds f;
    d.setDirectDrawSurfaceInterface(&f);
    CHECK(d.dds == &f);
    CHECK(d.getApplied() == nullptr);
    d.release();
    CHECK(f.calls.back() == "unlock");
    CHECK(d.getDC() == 77);
    f.dcToGive = 5;
    CHECK(d.getDC() == 77);  // kept: no second GetDC
    CHECK(f.calls.size() == 2);
    d.releaseDC();
    CHECK(f.calls.back() == "releaseDC 77");
    CHECK(d.dc == 0);
    CHECK(d.getDC() == 5);
    CHECK(strictStops([] {
        engine::DdSurfaceParts e;
        e.releaseDC();
    }));

    gfx::Surface dst = surf(4, 4), src = surf(2, 2);
    std::fill(src.px.begin(), src.px.end(), (uint16_t)9);
    gfx::ddsBltExport(dst, src, 1, 1, nullptr);
    CHECK(px(dst, 1, 1) == 9);
    CHECK(px(dst, 2, 2) == 9);
    CHECK(px(dst, 3, 3) == 0);
    gfx::Rect r{0, 0, 1, 1};
    gfx::Surface d2 = surf(4, 4);
    gfx::ddsBltExport(d2, src, 0, 0, &r);
    CHECK(px(d2, 0, 0) == 9);
    CHECK(px(d2, 1, 0) == 0);
}

TEST_CASE("CRefreshScreen's dead exports over the Canvas") {
    Env e({"OBJECT=CV", "CV:TYPE=CANVAS", "CV:WIDTH=4", "CV:HEIGHT=4", "CV:PRIORITY=3", "OBJECT=CV2",
           "CV2:TYPE=CANVAS", "CV2:WIDTH=4", "CV2:HEIGHT=4", "CV2:PRIORITY=1"});
    auto& c = e.eng.canvas();
    gfx::Drawable* a = objects::graphicsObject(&e.scene, "CV");
    gfx::Drawable* b = objects::graphicsObject(&e.scene, "CV2");
    REQUIRE(a);
    REQUIRE(b);
    // getIndex: the queue order (priority), -1 when absent; GetFlags 0 from add
    CHECK(gfx::refreshGetIndex(c, b) == 0);
    CHECK(gfx::refreshGetIndex(c, a) == 1);
    CHECK(gfx::refreshGetIndex(c, nullptr) == -1);
    CHECK(gfx::refreshGetFlags(c, a) == 0);
    CHECK(c.setElementFlags(a, 1));
    CHECK(gfx::refreshGetFlags(c, a) == 1);
    CHECK_FALSE(c.setElementFlags(nullptr, 1));
    CHECK(gfx::refreshGetFlags(c, nullptr) == 0);
    // SetPriority adds a new element: its flags 0 again
    c.setPriority(a, 0);
    CHECK(gfx::refreshGetFlags(c, a) == 0);
    // the counter counts the redraws
    int32_t n = gfx::refreshGetCounter(c);
    gfx::Surface scr = surf(c.width, c.height);
    c.render(scr);
    CHECK(gfx::refreshGetCounter(c) == n + 1);
    CHECK(gfx::refreshGetDestiny(c) == &scr);
    CHECK(gfx::refreshGetLocalDestiny(c) == nullptr);
    // the region list: the ctor's null rect and flag 1, validate empties it
    auto* rl = gfx::refreshGetList(c);
    CHECK(rl->rects.size() == 1);
    CHECK_FALSE(rl->rects[0]);
    CHECK(rl->flag == 1);
    gfx::refreshValidate(c);
    CHECK(rl->rects.empty());
    CHECK(rl->flag == 0);
    // _catch with +0x174 0 returns +0x170, 0; _release on 0 nothing
    CHECK(gfx::refreshCatch(c) == nullptr);
    gfx::refreshRelease(c);
    gfx::Surface srcS = surf(2, 2);
    std::fill(srcS.px.begin(), srcS.px.end(), (uint16_t)3);
    struct Maker : gfx::DdsMaker {
        std::unique_ptr<gfx::Surface> make() override { return std::make_unique<gfx::Surface>(surf(4, 4)); }
    } mk;
    c.catchSource = &srcS;
    gfx::Surface* got = gfx::refreshCatch(c, mk);
    REQUIRE(got);
    CHECK(px(*got, 1, 1) == 3);
    CHECK(gfx::refreshCatch(c, mk) == got);  // kept
    gfx::refreshRelease(c);
    CHECK(c.catchSurface == nullptr);
    CHECK(strictStops([&] { gfx::refreshCatch(c); }));
    c.catchSource = nullptr;
    // setBackground(CDirectDrawSurface*): the manager's, mode 0 and checkScrollMode
    gfx::Surface big = surf(c.width * 2, c.height * 2);
    gfx::refreshSetBackground(c, &big, 0, 0);
    REQUIRE(c.background());
    CHECK(c.scrollMode() == 3);
    CHECK(strictStops([&] { gfx::refreshSetBackground(c, c.background(), 0, 0); }));
    // Empty: every element gone, the objects themselves left
    gfx::refreshEmpty(c);
    CHECK(c.items().empty());
    CHECK(gfx::refreshGetIndex(c, a) == -1);
}

TEST_CASE("CColor's ctors and setters N 0x100b1eb0 .. 0x100b20a0, getPixel N 0x10012e80") {
    engine::DllColor a((int16_t)-2, 7);
    CHECK(a.pixel == 0xfffffffeu);
    CHECK(a.model == 7);
    engine::DllColor b(0x11, 0x22, 0x33, 0x44);
    CHECK(b.pixel == 0x33221144u);
    CHECK(b.model == 5);
    engine::DllColor c(0x1234);
    CHECK(c.pixel == 0x1234u);
    CHECK(c.model == 5);
    auto d = engine::DllColor::fromPixel(0xabcdu);
    CHECK(d.pixel == 0xabcdu);
    CHECK(d.model == 5);
    a.set(3);
    CHECK(a.pixel == 3u);
    CHECK(a.model == 5);
    a.model = 6;
    a.Set(1, 2, 3, 4);
    CHECK(a.pixel == 0x03020104u);
    CHECK(a.model == 5);
    uint32_t px = 0;
    b.getPixel(&px);
    CHECK(px == 0x33221144u);
}

TEST_CASE("CPattern's getGrid, getLayers, get, getEntryAtCell, _switch and CCanvas::getBackground") {
    const std::vector<std::string> l = {"OBJECT=PT",     "PT:TYPE=PATTERN", "PT:WIDTH=30",       "PT:HEIGHT=20",
                                        "PT:GRIDX=10",   "PT:GRIDY=10",     "PT:LAYERS=2",       "OBJECT=CV",
                                        "CV:TYPE=CANVAS", "CV:WIDTH=4",     "CV:HEIGHT=4",       "CV:BACKGROUND=TRUE",
                                        "OBJECT=CW",     "CW:TYPE=CANVAS",  "CW:WIDTH=4",        "CW:HEIGHT=4"};
    Env e(l);
    auto* pt = dynamic_cast<objects::PatternObject*>(e.scene.getLocal("PT"));
    REQUIRE(pt);
    int gx = 0, gy = 0;
    pt->getGrid(gx, gy);
    CHECK(gx == 10);
    CHECK(gy == 10);
    CHECK(pt->getLayers() == 2);
    gfx::Drawable* cv = objects::graphicsObject(&e.scene, "CV");
    gfx::Drawable* cw = objects::graphicsObject(&e.scene, "CW");
    pt->add("A", 0, 0, 0, cv, "CV", 0, "");
    pt->add("B", 2, 1, 0, cw, "CW", 0, "");
    pt->add("C", 1, 1, 1, cv, "CV", 0, "");
    CHECK(pt->get(0, 0, 0)->alias == "A");
    CHECK(pt->get(1, 1, 1)->alias == "C");
    CHECK(pt->get(1, 0, 0) == nullptr);
    CHECK(pt->getEntryAtCell(1, 1, 1)->alias == "C");
    CHECK(pt->getEntryAtCell(0, 2, 1)->alias == "B");
    CHECK(strictStops([&] { pt->get(3, 0, 0); }));
    CHECK(strictStops([&] { pt->getEntryAtCell(2, 0, 0); }));
    pt->switchCells(0, 0, 2, 1);
    CHECK(pt->get(0, 0, 0)->alias == "B");
    CHECK(pt->get(2, 1, 0)->alias == "A");
    // the layer list keeps its order
    CHECK(pt->lists[0][0]->alias == "A");
    // an empty cell is a write through null; the guard moves the filled one first when it is the
    // second cell that is empty
    CHECK(strictStops([&] { pt->switchCells(1, 0, 0, 0); }));
    CHECK(strictStops([&] { pt->switchCells(0, 0, 1, 0); }));
    CHECK(strictStops([&] { pt->switchCells(0, 0, 0, 5); }));
    pt->switchCells(1, 0, 0, 0);
    CHECK(pt->get(1, 0, 0)->alias == "B");
    CHECK(pt->get(0, 0, 0) == nullptr);

    auto* c1 = dynamic_cast<objects::CanvasObject*>(e.scene.getLocal("CV"));
    auto* c2 = dynamic_cast<objects::CanvasObject*>(e.scene.getLocal("CW"));
    REQUIRE(c1);
    REQUIRE(c2);
    CHECK(c1->getBackground() == c1->bkg.get());
    CHECK(c1->getBackground() != nullptr);
    CHECK(c2->getBackground() == nullptr);
}
