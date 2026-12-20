// canvas, blitters, animo state machine and input dispatch against the dll behaviour
#include <doctest.h>

#include "engine/engine.h"
#include "gfx/canvas.h"
#include "gfx/surface.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

TEST_CASE("__copy_alpha16 rounds up by one and clamps, the opacity path does not") {
    // half alpha white over black: ((0*256 + 31*128) >> 8) + 1 = 16 per 5 bit channel
    CHECK(gfx::blendAlpha16(0x0000, 0xffff, 128) == 0x8410);
    CHECK(gfx::blendAlpha16(0xffff, 0x0000, 128) == 0x8410);
    CHECK(gfx::blendAlpha16(0x1234, 0xabcd, 0) == 0x1234);
    CHECK(gfx::blendAlpha16(0x1234, 0xabcd, 255) == 0xabcd);
    // the +1 saturates at the channel maximum
    CHECK(gfx::blendAlpha16(0xffff, 0xffff, 1) == 0xffff);
    // __copy_blend16: no bias
    CHECK(gfx::blendOpacity16(0x0000, 0xffff, 128) == 0x7bef);
    CHECK(gfx::blendOpacity16(0xffff, 0xffff, 128) == 0xffff);
    CHECK(gfx::blendOpacity16(0x8410, 0x0000, 64) == ((12 << 11) | (24 << 5) | 12));
}

TEST_CASE("blit with per pixel alpha and opacity uses (a*op)>>8") {
    gfx::Surface s;
    s.resize(2, 1);
    formats::Bitmap b;
    b.w = 2;
    b.h = 1;
    b.px = {0xffff, 0xffff};
    b.alpha = {255, 0};
    gfx::blit(s, b, 0, 0, 128);
    CHECK(s.px[0] == gfx::blendOpacity16(0, 0xffff, (255 * 128) >> 8));
    CHECK(s.px[1] == 0);
    // opaque bitmap at full opacity is a copy, clipped to the target
    formats::Bitmap o;
    o.w = 3;
    o.h = 1;
    o.px = {1, 2, 3};
    gfx::blit(s, o, -1, 0, 255);
    CHECK(s.px[0] == 2);
    CHECK(s.px[1] == 3);
}

namespace {
struct Box : gfx::Drawable {
    gfx::Rect r;
    bool vis = true;
    uint16_t color = 0;
    bool isVisible() const override { return vis; }
    void setVisible(bool v) override { vis = v; }
    gfx::Rect boundingBox() const override { return r; }
    void draw(gfx::Surface& d) override {
        for (int y = std::max(0, r.y0); y < std::min(d.h, r.y1); y++)
            for (int x = std::max(0, r.x0); x < std::min(d.w, r.x1); x++) d.px[y * d.w + x] = color;
    }
    void drawAt(gfx::Surface& d, int, int) override { draw(d); }
};
}

TEST_CASE("canvas keeps insertion order among equal priorities, SetPriority re-inserts last") {
    gfx::Canvas c;
    Box a, b, lo;
    a.r = b.r = lo.r = {0, 0, 10, 10};
    c.put(&a, 5);
    c.put(&b, 5);
    c.put(&lo, 1);
    c.put(&a, 99);  // already there, ignored
    REQUIRE(c.items().size() == 3);
    CHECK(c.items()[0].d == &lo);
    CHECK(c.items()[1].d == &a);
    CHECK(c.items()[2].d == &b);
    CHECK(c.graphicsAt(1, 1, false, -1, -1, false) == &b);  // last of the equals wins
    c.setPriority(&a, 5);
    CHECK(c.items()[2].d == &a);
    CHECK(c.graphicsAt(1, 1, false, -1, -1, false) == &a);
    CHECK(c.graphicsAt(1, 1, false, -1, 4, false) == &lo);
    b.vis = a.vis = false;
    CHECK(c.graphicsAt(1, 1, true, -1, -1, false) == &lo);
    CHECK(c.priority(&lo) == 1);
    c.remove(&lo);
    CHECK(c.priority(&lo) == -1);
}

TEST_CASE("background scroll offset wraps on screen sized backgrounds") {
    gfx::Canvas c;
    c.width = 4;
    c.height = 1;
    formats::Bitmap b;
    b.w = 4;
    b.h = 1;
    b.px = {1, 2, 3, 4};
    c.setBackground(b);
    CHECK(c.scrollMode() == 1);  // same height
    c.moveBackground(1, 0);
    gfx::Surface s;
    s.resize(4, 1);
    c.render(s);
    CHECK(s.px == std::vector<uint16_t>{2, 3, 4, 1});
    c.setBackgroundPos(-1, 0);
    c.render(s);
    CHECK(s.px == std::vector<uint16_t>{4, 1, 2, 3});
}

// ---- animo ----------------------------------------------------------------

namespace {
// an ann with tiny images: events as {frames, loopStart, loopEnd, loopCount, flags}
std::shared_ptr<engine::AnnData> makeAnn(const std::vector<std::array<int, 5>>& evs, int images = 4) {
    auto d = std::make_shared<engine::AnnData>();
    for (int i = 0; i < images; i++) {
        formats::AnnImage im;
        im.w = 2;
        im.h = 2;
        im.x = 10 * i;
        im.y = 1;
        d->file.images.push_back(im);
    }
    int n = 0;
    for (auto& e : evs) {
        formats::AnnEvent ev;
        ev.name = "EV" + std::to_string(n++);
        ev.raw.assign(0x43, 0);
        auto put16 = [&](int o, int v) {
            ev.raw[o] = v & 0xff;
            ev.raw[o + 1] = (v >> 8) & 0xff;
        };
        put16(0x20, e[0]);
        put16(0x26, e[1]);
        put16(0x28, e[2]);
        put16(0x2a, e[3]);
        ev.raw[0x32] = e[4] & 0xff;
        ev.raw[0x33] = (e[4] >> 8) & 0xff;
        ev.raw[0x34] = (e[4] >> 16) & 0xff;
        ev.raw[0x36] = 0xff;
        for (int f = 0; f < e[0]; f++) {
            ev.imageIndex.push_back(f % images);
            formats::AnnFrameRef r;
            r.dx = (int16_t)f;
            r.opacity = 0xff;
            ev.frames.push_back(r);
        }
        d->file.events.push_back(ev);
    }
    return d;
}

struct AnimoEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    objects::Animo* an = nullptr;
    objects::Variable* log = nullptr;
    script::Ctx ctx;
    AnimoEnv(std::shared_ptr<engine::AnnData> d) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", script::VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
        auto a = std::make_unique<objects::Animo>(&scene, nullptr);
        a->setName("AN");
        an = static_cast<objects::Animo*>(scene.adopt(std::move(a)));
        an->attach(d);
        an->fps = 10;
        eng.anims().add(an);
    }
    void on(const std::string& sig, const std::string& text) {
        auto b = std::make_unique<objects::Behaviour>(&scene, "B_" + sig, "{LOG^SET([LOG+\"" + text + "\"]);}");
        b->init();
        an->addHandler(sig, static_cast<objects::Behaviour*>(scene.adopt(std::move(b))));
    }
    void step(int ms) {
        clk.t += ms;
        eng.anims().domodal();
    }
    std::string logged() const { return log->value().s; }
};
}

TEST_CASE("load shows the first non empty event's first frame, stopped and silent") {
    AnimoEnv e(makeAnn({{0, 0, 0, 0, 0}, {3, 0, 0, 0, 0}}));
    CHECK(e.an->ev == 1);
    CHECK(e.an->frame == 0);
    CHECK(e.an->image == 0);
    CHECK(e.an->state == 1);
}

TEST_CASE("play steps at 1000/fps, frame change fires before started, finish stops") {
    AnimoEnv e(makeAnn({{3, 0, 0, 0, 0}}));
    e.on("ONFRAMECHANGED", "f");
    e.on("ONSTARTED", "s");
    e.on("ONFINISHED", "e");
    script::runText("AN^PLAY(\"EV0\")", e.ctx);
    CHECK(e.logged() == "fs");
    e.step(99);
    CHECK(e.an->frame == 0);
    e.step(1);
    CHECK(e.an->frame == 1);
    e.step(100);
    CHECK(e.an->frame == 2);
    e.step(100);
    CHECK(e.an->frame == 2);
    CHECK(e.an->state == 1);
    CHECK(e.logged() == "fsffe");
    // STOP() always signals the finish, STOP(FALSE) never does
    script::runText("AN^STOP()", e.ctx);
    CHECK(e.logged() == "fsffee");
    script::runText("AN^STOP(FALSE)", e.ctx);
    CHECK(e.logged() == "fsffee");
}

TEST_CASE("event specific signals win over the plain one") {
    AnimoEnv e(makeAnn({{2, 0, 0, 0, 0}}));
    e.on("ONFINISHED", "plain");
    e.on("ONFINISHED^EV0", "ev");
    script::runText("AN^PLAY(\"ev0\")", e.ctx);
    e.step(100);
    e.step(100);
    CHECK(e.logged() == "ev");
}

TEST_CASE("loop count: frames past loop end jump back until the count runs out") {
    // 4 frames, loop 1..2 twice
    AnimoEnv e(makeAnn({{4, 1, 2, 2, 0}}));
    script::runText("AN^PLAY(\"EV0\")", e.ctx);
    std::vector<int> seen{e.an->frame};
    for (int i = 0; i < 6; i++) {
        e.step(100);
        seen.push_back(e.an->frame);
    }
    // 0 1 2 | 1 2 | stop at the second wrap, the frame index moves on to 3
    CHECK(seen == std::vector<int>{0, 1, 2, 1, 2, 3, 3});
    CHECK(e.an->state == 1);
}

TEST_CASE("ping pong turns around at loop end and back at loop start") {
    AnimoEnv e(makeAnn({{4, 1, 3, 0, 0x20000}}));
    script::runText("AN^PLAY(\"EV0\")", e.ctx);
    std::vector<int> seen{e.an->frame};
    for (int i = 0; i < 7; i++) {
        e.step(100);
        seen.push_back(e.an->frame);
    }
    CHECK(seen == std::vector<int>{0, 1, 2, 3, 2, 1, 2, 3});
}

TEST_CASE("positions: global offset plus image position plus frame offset") {
    AnimoEnv e(makeAnn({{3, 0, 0, 0, 0}}));
    script::runText("AN^SETPOSITION(100,50)", e.ctx);
    script::runText("AN^SETFRAME(\"EV0\",2)", e.ctx);
    // image 2 sits at x 20, frame 2 adds dx 2
    CHECK(script::runText("AN^GETPOSITIONX()", e.ctx).i == 122);
    CHECK(script::runText("AN^GETPOSITIONX(TRUE)", e.ctx).i == 100);
    CHECK(script::runText("AN^GETCURRFRAMEPOSX()", e.ctx).i == 20);
    CHECK(script::runText("AN^GETCENTERX()", e.ctx).i == 123);
    // the one argument SETFRAME picks a raw image without the frame offset
    script::runText("AN^SETFRAME(1)", e.ctx);
    CHECK(e.an->image == 1);
    CHECK(e.an->frame == 2);
    script::runText("AN^MOVE(-5,0)", e.ctx);
    CHECK(script::runText("AN^GETPOSITIONX(TRUE)", e.ctx).i == 95);
    CHECK(script::runText("AN^SETOPACITY(256)", e.ctx).isNull());
    CHECK(e.an->opacity == 0);  // 256 % 257 truncated to a byte
}

TEST_CASE("a non interruptible event ignores PLAY while it runs") {
    AnimoEnv e(makeAnn({{3, 0, 0, 0, 0x40000}, {2, 0, 0, 0, 0}}));
    script::runText("AN^PLAY(\"EV0\")", e.ctx);
    script::runText("AN^PLAY(\"EV1\")", e.ctx);
    CHECK(e.an->ev == 0);
    script::runText("AN^STOP(FALSE)", e.ctx);
    script::runText("AN^PLAY(\"EV1\")", e.ctx);
    CHECK(e.an->ev == 1);
}

// ---- input ------------------------------------------------------------------

namespace {
struct Spot : engine::HotSpot {
    std::string* log;
    std::string tag;
    Spot(std::string* l, std::string t, gfx::Rect r, int p) : log(l), tag(std::move(t)) {
        rect = r;
        prio = p;
        enabled = true;
    }
    int onFocusOn(int, int) override { return *log += tag + "+", 0; }
    int onFocusOff(int, int) override { return *log += tag + "-", 0; }
    int onLButtonDown(int, int) override { return *log += tag + "d", 1; }
    int onLButtonUp(int, int) override { return *log += tag + "u", 1; }
};
struct Listener : engine::MouseListener {
    std::string* log;
    explicit Listener(std::string* l) : log(l) {}
    bool onMouseMove(int, int) override { return *log += "m", false; }
    bool onClick(int b, int, int) override { return *log += "c" + std::to_string(b), false; }
    bool onRelease(int b, int, int) override { return *log += "r" + std::to_string(b), false; }
};
}

TEST_CASE("hotspots: highest priority gets focus, a covered one keeps its focus") {
    engine::ManualClock clk;
    engine::Input in(clk);
    gfx::Canvas cv;
    std::string log;
    Spot a(&log, "A", {0, 0, 100, 100}, 1), b(&log, "B", {50, 50, 150, 150}, 2);
    Listener l(&log);
    in.addHotSpot(&a);
    in.addHotSpot(&b);
    in.addMouseListener(&l);
    in.mouseMoved(10, 10);
    in.flush(cv);
    CHECK(log == "A+m");
    log.clear();
    in.mouseMoved(60, 60);  // both hit, B is higher; A is still hit so it stays focused
    in.flush(cv);
    CHECK(log == "B+m");
    CHECK(a.focused);
    log.clear();
    // a press on a hotspot never reaches the listeners, the release always does
    in.mouseButton(0, true);
    in.mouseButton(0, false);
    in.flush(cv);
    CHECK(log == "BdBur0");
    CHECK(!b.focused);  // the release clears the focus flag
    log.clear();
    in.mouseMoved(61, 60);  // so the next move focuses it again
    in.flush(cv);
    CHECK(log == "B+m");
    log.clear();
    in.mouseMoved(200, 200);
    in.flush(cv);
    CHECK(log == "A-B-m");
    // moves within one frame collapse into one
    log.clear();
    in.mouseMoved(300, 300);
    in.mouseMoved(10, 10);
    in.flush(cv);
    CHECK(log == "A+m");
}

TEST_CASE("hotspot priority window and disabled spots") {
    engine::ManualClock clk;
    engine::Input in(clk);
    gfx::Canvas cv;
    std::string log;
    Spot a(&log, "A", {0, 0, 10, 10}, -1), b(&log, "B", {0, 0, 10, 10}, 5);
    in.addHotSpot(&a);
    in.addHotSpot(&b);
    CHECK(in.findAt(cv, 1, 1) == &b);
    in.maxPriority = 4;
    CHECK(in.findAt(cv, 1, 1) == nullptr);  // A sits below the default minimum of 0
    in.maxPriority = 10000000;
    b.enabled = false;
    CHECK(in.findAt(cv, 1, 1) == nullptr);
}

namespace {
struct Keys : engine::KeyListener {
    std::string log;
    void onKeyDown(int c) override { log += std::string("+") + engine::keySignalName(c); }
    void onKeyUp(int c) override { log += std::string("-") + engine::keySignalName(c); }
};
}

TEST_CASE("keyboard flush: one press without auto repeat, every flush with it, 10 ms throttle") {
    engine::ManualClock clk;
    engine::Input in(clk);
    gfx::Canvas cv;
    Keys k;
    in.addKeyListener(&k);
    // on from CKeyboard(CWindow*); off as __PRZYGODA_INIT__ sets it
    CHECK(in.autoRepeat);
    in.autoRepeat = false;
    clk.t = 100;
    in.key(0xcb, true);
    in.flush(cv);
    in.key(0xcb, true);  // held, not a new press
    clk.t += 16;
    in.flush(cv);
    CHECK(k.log == "+LEFT");
    in.autoRepeat = true;
    in.key(0xcb, false);
    in.key(0x39, true);
    clk.t += 16;
    in.flush(cv);
    clk.t += 5;  // too soon
    in.flush(cv);
    clk.t += 16;
    in.flush(cv);
    CHECK(k.log == "+LEFT+SPACE-LEFT+SPACE");
    CHECK(engine::keyCodeByName("Left") == 0xcb);
    CHECK(engine::keyCodeByName("A") == 0x1e);
    CHECK(engine::keyCodeByName("shift") == -2);
    CHECK(std::string(engine::keySignalName(0x4f)) == "1");  // keypad shares the digit names
}

TEST_CASE("blit: a graphic partly past the left, top, right and bottom edges draws its visible part, nothing wraps") {
    gfx::Surface s;
    s.w = 8;
    s.h = 6;
    s.px.assign(48, 0);
    formats::Bitmap b;
    b.w = 4;
    b.h = 3;
    for (int i = 0; i < 12; i++) b.px.push_back((uint16_t)(i + 1));
    gfx::blit(s, b, -2, -1, 255);
    // what lands: source columns 2 and 3 of rows 1 and 2, at 0,0
    CHECK(s.px[0] == 7);
    CHECK(s.px[1] == 8);
    CHECK(s.px[8] == 11);
    CHECK(s.px[9] == 12);
    CHECK(s.px[2] == 0);
    CHECK(s.px[7] == 0);
    s.px.assign(48, 0);
    gfx::blit(s, b, 6, 4, 255);
    CHECK(s.px[4 * 8 + 6] == 1);
    CHECK(s.px[4 * 8 + 7] == 2);
    CHECK(s.px[5 * 8 + 6] == 5);
    CHECK(s.px[0] == 0);
    gfx::blit(s, b, -100, -100, 255);
    gfx::blit(s, b, 100, 100, 255);
    CHECK(s.px[0] == 0);
}

TEST_CASE("CDirectDrawSurface::Redraw (0x100b2fd0): 800 - x and 600 - y at the destiny's edge") {
    auto fill = [](gfx::Surface& s, int w, int h, uint16_t base) {
        s.resize(w, h);
        for (int i = 0; i < w * h; i++) s.px[(size_t)i] = (uint16_t)(base + i);
    };
    gfx::Surface dest, src;
    fill(dest, 300, 200, 0);
    fill(src, 40, 30, 1000);
    // inside: the whole source at its place
    gfx::ddsRedraw(dest, src, 10, 20);
    CHECK(dest.px[(size_t)20 * 300 + 10] == 1000);
    CHECK(dest.px[(size_t)49 * 300 + 49] == 1000 + 29 * 40 + 39);
    // reaching the right edge: x1 = 800 - 270 = 530, a rect wider than the source, which Blt
    // centres: x = (530 - 40) >> 1, y = (30 - 30) >> 1
    fill(dest, 300, 200, 0);
    gfx::ddsRedraw(dest, src, 270, 20);
    CHECK(dest.px[(size_t)0 * 300 + 245] == 1000);
    CHECK(dest.px[(size_t)20 * 300 + 270] == 1000 + 20 * 40 + 25);
    CHECK(dest.px[(size_t)0 * 300 + 244] == 244);
    CHECK(dest.px[(size_t)30 * 300 + 270] == (uint16_t)(30 * 300 + 270));
    // outside: nothing
    fill(dest, 300, 200, 0);
    gfx::ddsRedraw(dest, src, 300, 0);
    gfx::ddsRedraw(dest, src, -300, 0);
    CHECK(dest.px[0] == 0);
}
