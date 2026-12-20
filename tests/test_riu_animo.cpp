// riu's animo group (PIKLIB71.dll of RiU-piklib71): each ported
// difference under a row with applyRiuAnimo, and the other games' rows unchanged
#include <doctest.h>

#include <csignal>
#include <cstdio>
#include <functional>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_animo_riu_risp.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "formats/image.h"
#include "gfx/surface.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

namespace bloomoo::gfx {
void blitRiu(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip);
void blitRiwc(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip);
}

namespace {

// the running row with riu's animo values on top, for as long as it lives
struct RiuAnimo {
    engine::GameProfile g;
    const engine::GameProfile* was;
    RiuAnimo() : g(engine::game()) {
        engine::applyRiuAnimo(g);
        was = engine::swapGame(&g);
    }
    ~RiuAnimo() { engine::swapGame(was); }
};

#ifndef _WIN32
bool abortsStrict(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
#endif

// images 10x7 at (2,5), 20x9 at (-3,4), 4x3 at (0,0); events WALK 0,1,2 (frame 1 named "42") and B_REVERSE 1
std::shared_ptr<engine::AnnData> ann() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    auto img = [&](int w, int h, int x, int y) {
        formats::AnnImage im;
        im.w = w;
        im.h = h;
        im.x = x;
        im.y = y;
        d->file.images.push_back(im);
    };
    img(10, 7, 2, 5);
    img(20, 9, -3, 4);
    img(4, 3, 0, 0);
    auto ev = [&](const char* name, std::vector<int> imgs) {
        formats::AnnEvent e;
        e.name = name;
        e.raw.assign(0x43, 0);
        e.raw[0x20] = (uint8_t)imgs.size();
        e.raw[0x36] = 0xff;
        e.imageIndex = imgs;
        e.frames.resize(imgs.size());
        d->file.events.push_back(e);
    };
    ev("WALK", {0, 1, 2});
    ev("B_REVERSE", {1});
    return d;
}

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Variable* log;
    objects::Animo* an;
    std::vector<std::shared_ptr<engine::AnnData>> keep;
    explicit Env(bool withData = true, std::vector<std::string> extra = {},
                 std::function<void(Env&)> before = nullptr) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", script::VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
        if (before) before(*this);
        std::vector<std::string> lines = {"OBJECT=AN", "AN:TYPE=ANIMO"};
        lines.insert(lines.end(), extra.begin(), extra.end());
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
        an = static_cast<objects::Animo*>(scene.getObject("AN"));
        REQUIRE(an);
        if (withData) an->attach(ann());
        clear();
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    int i(const std::string& s) { return run(s).i; }
    std::string logged() const { return log->value().s; }
    void clear() { run("LOG^SET(\"\")"); }
    void provide(const std::string& file, std::shared_ptr<engine::AnnData> d) {
        engine::Resources::Prepared p;
        p.anns.push_back({engine::resolveFile(file, scene.fileDir()), d});
        eng.resources().adopt(p);
        keep.push_back(d);
    }
};

}  // namespace

TEST_CASE("riu animo: applyRiuAnimo sets the group's fields, the other games' rows have none of riu's own") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRiuAnimo(g);
    CHECK(g.blendAlpha16 == engine::gameRiwc.blendAlpha16);
    CHECK(g.blit != engine::gameRiwc.blit);
    CHECK(g.blit != nullptr);
    CHECK(g.colorConvert == engine::gameRiwc.colorConvert);
    CHECK(g.annLoadExtra == engine::gameRiwc.annLoadExtra);
    CHECK(g.frameOffset == engine::gameRiwc.frameOffset);
    CHECK(g.frameExtra == nullptr);
    CHECK(g.rotozoom == nullptr);
    CHECK(g.turnFrame == nullptr);
    CHECK(g.animoRotateRZ == nullptr);
    CHECK_FALSE(g.pixelSizeAlways2);
    CHECK(g.animoPanBy400);
    CHECK(g.animoPlayNoNotifier);
    CHECK(g.deCompressNoJpeg);
    CHECK(g.animoRunner != nullptr);
    CHECK(g.animoDone != nullptr);
    for (const engine::GameProfile* o : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc, &engine::ricRow()}) {
        CHECK(o->animoRunner == nullptr);
        CHECK(o->animoDone == nullptr);
        CHECK_FALSE(o->animoNoSignalEvent);
        CHECK_FALSE(o->animoCollisionNoArgs);
        CHECK_FALSE(o->animoNoFpsProperty);
        CHECK_FALSE(o->animoSetEventFrameRaw);
    }
    CHECK(engine::animoLacksRiu("SETANCHOR"));
    CHECK(engine::animoLacksRiu("FLIPH"));
    CHECK(engine::animoLacksRiu("GETOPACITY"));
    CHECK_FALSE(engine::animoLacksRiu("SETFPS"));
    CHECK_FALSE(engine::animoLacksRiu("GETNOFINEVENT"));
    CHECK_FALSE(engine::animoLacksRiu("PLAY"));
}

TEST_CASE("riu CMC_Animo_Runner getPositionX / Y 0x1002f580 / 0x1002f5c0: GetPosition with an argument too") {
    Env e;
    e.run("AN^SETPOSITION(100, 50)");
    e.run("AN^SETFRAME(0)");
    const int drawnX = e.i("AN^GETPOSITIONX()");
    const int globalX = e.i("AN^GETPOSITIONX(1)");
    REQUIRE(drawnX != globalX);
    RiuAnimo r;
    CHECK(e.i("AN^GETPOSITIONX(1)") == drawnX);
    CHECK(e.i("AN^GETPOSITIONY(1)") == e.i("AN^GETPOSITIONY()"));
}

TEST_CASE("riu CMC_Animo_Runner::setFPS 0x10030270: the value as it is") {
    Env e;
    e.run("AN^SETFPS(0)");
    CHECK(e.an->fps == 1);
    RiuAnimo r;
    e.run("AN^SETFPS(0)");
    CHECK(e.an->fps == 0);
    e.run("AN^SETFPS(-3)");
    CHECK(e.an->fps == -3);
}

TEST_CASE("riu CMC_Animo_Runner::getNOFInEvent 0x10030550: an integer indexes the events itself") {
    Env e;
    RiuAnimo r;
    CHECK(e.i("AN^GETNOFINEVENT(0)") == 3);
    CHECK(e.i("AN^GETNOFINEVENT(1)") == 1);
    CHECK(e.i("AN^GETNOFINEVENT(\"B_REVERSE\")") == 1);
    CHECK(e.i("AN^GETNOFINEVENT()") == 0);
    // -1 is no current event here: past the table, 0 in the guard
    CHECK(e.i("AN^GETNOFINEVENT(-1)") == 0);
#ifndef _WIN32
    CHECK(abortsStrict([&] { e.run("AN^GETNOFINEVENT(-1)"); }));
#endif
}

TEST_CASE("riu CMC_Animo_Runner::setFrame 0x1002f300: the second argument is always an integer") {
    Env e;
    RiuAnimo r;
    e.run("AN^SETFRAME(0, 2)");
    CHECK(e.an->frame == 2);
    // a string second goes through getParameterInteger too: no frame by name
    e.run("AN^SETFRAME(0, \"1\")");
    // (the named lookup of PIKLIB8 finds no frame and leaves 2)
    CHECK(e.an->ev == 0);
    CHECK(e.an->frame != 2);
    e.run("AN^SETFRAME(\"B_REVERSE\", 0)");
    CHECK(e.an->ev == 1);
    CHECK(e.an->image == 1);
}

TEST_CASE("riu CMC_Animo_Runner::getFrameNo 0x1002f900: no argument is the current frame's name as a number") {
    Env e;
    RiuAnimo r;
    e.run("AN^SETFRAME(0, 1)");
    // no frame names in the test file: the name is "" and atoi gives 0
    CHECK(e.i("AN^GETFRAMENO()") == 0);
    CHECK(e.i("AN^GETFRAMENO(0, -3)") == 2);
    CHECK(e.i("AN^GETFRAMENO(0, -2)") == 0);
    CHECK(e.i("AN^GETFRAMENO(0, -1)") == 1);
    CHECK(e.i("AN^GETFRAMENO(0, 7)") == 7);
}

#ifndef _WIN32
TEST_CASE("riu CAnimo::SetEventFrame 0x10006490: -1 is no current event or first frame") {
    Env e;
    CHECK_FALSE(abortsStrict([&] { e.run("AN^SETFRAME(-1, -1)"); }));
    RiuAnimo r;
    e.run("AN^SETFRAME(0, 1)");
    CHECK(abortsStrict([&] { e.run("AN^SETFRAME(-1, 0)"); }));
    CHECK(abortsStrict([&] { e.run("AN^SETFRAME(0, -1)"); }));
    // the guard leaves the frame
    REQUIRE(e.an->frame == 1);
    e.run("AN^SETFRAME(0, -1)");
    CHECK(e.an->frame == 1);
}
#endif

TEST_CASE("riu: no getSignalEvent, a _REVERSE event keeps its name in the signal") {
    auto run = [&](bool riu) {
        std::unique_ptr<RiuAnimo> r;
        if (riu) r = std::make_unique<RiuAnimo>();
        Env e(true, {"AN:ONSTARTED^B_REVERSE={LOG^SET(\"REV\");}", "AN:ONSTARTED^B={LOG^SET(\"B\");}"});
        e.run("AN^PLAY(\"B_REVERSE\")");
        return e.logged();
    };
    CHECK(run(false) == "B");
    CHECK(run(true) == "REV");
}

TEST_CASE("riu CMC_Animo ctor 0x1002bfe0: no FPS property") {
    auto run = [&](bool riu) {
        std::unique_ptr<RiuAnimo> r;
        if (riu) r = std::make_unique<RiuAnimo>();
        std::shared_ptr<engine::AnnData> t = ann();
        t->file.fps = 12;
        Env e(false, {"AN:FILENAME=T.ANN", "AN:FPS=30"}, [&](Env& x) { x.provide("T.ANN", t); });
        return e.an->player()->fps;
    };
    CHECK(run(false) == 30);
    CHECK(run(true) != 30);
}

TEST_CASE("riu CMC_Animo::done 0x1002e530: ONDONE first, then the player goes") {
    std::shared_ptr<engine::AnnData> t = ann();
    RiuAnimo r;
    Env e(false, {"AN:FILENAME=T.ANN", "AN:ONDONE={LOG^SET(AN^GETNOF());}"}, [&](Env& x) { x.provide("T.ANN", t); });
    REQUIRE(e.an->hasPlayer());
    e.an->done();
    // the handler ran with the player still there
    CHECK(e.logged() == "3");
    CHECK_FALSE(e.an->hasPlayer());
}

TEST_CASE("riu blit (CGraphicsObject::Redraw 0x10025220): no copyToCanvas, a target's alpha stays") {
    formats::Bitmap src;
    src.w = 2;
    src.h = 1;
    src.px = {0xffff, 0x1234};
    src.alpha = {0xff, 0x80};
    gfx::Surface a, b;
    a.resize(2, 1);
    a.px = {0, 0};
    a.alpha = {0, 0};
    b = a;
    gfx::blitRiu(a, src, 0, 0, 0xff, nullptr);
    gfx::blitRiwc(b, src, 0, 0, 0xff, nullptr);
    CHECK(a.alpha[0] == 0);
    CHECK(a.alpha[1] == 0);
    CHECK(b.alpha[0] == 0xff);
    CHECK(a.px[0] == 0xffff);
    // the half alpha pixel: __copy_alpha16's step
    CHECK(a.px[1] == engine::gameRiwc.blendAlpha16(0, 0x1234, 0x80));
    // an opacity below 0xff: the same blends as riwc's
    gfx::Surface c = a, d = a;
    c.alpha.clear();
    d.alpha.clear();
    gfx::blitRiu(c, src, 0, 0, 0x40, nullptr);
    gfx::blitRiwc(d, src, 0, 0, 0x40, nullptr);
    CHECK(c.px == d.px);
}

TEST_CASE("riu wave 2: GETEVENTNAME 0x1002fa10, Pause / Resume 0x10007770 / 0x100077c0, SetFPS 0x100038c0") {
    Env e;
    RiuAnimo r;
    e.run("AN^SETFRAME(1, 0)");
    CHECK(e.run("AN^GETEVENTNAME()").s == "B_REVERSE");
    CHECK(e.run("AN^GETEVENTNAME(0)").s == "WALK");
#ifndef _WIN32
    CHECK(abortsStrict([&] { e.run("AN^GETEVENTNAME(-1)"); }));
    CHECK(abortsStrict([&] { (void)e.an->GetEventInfo(-1); }));
#endif
    CHECK(e.an->GetEventInfo(0) != nullptr);
    // no CPlayable status: a paused animo does not read as paused to CPlayable::isPaused
    e.run("AN^PLAY(\"WALK\")");
    e.run("AN^PAUSE()");
    CHECK(e.an->state == 2);
    CHECK_FALSE(e.an->isPausedPlayable());
    e.run("AN^RESUME()");
    CHECK(e.an->state == 0);
    e.an->SetFPS(0);
    CHECK(e.an->fps == 0);
}

TEST_CASE("riu wave 2: the other rows keep the CPlayable status and the raise to 1") {
    Env e;
    e.run("AN^PLAY(\"WALK\")");
    e.run("AN^PAUSE()");
    CHECK(e.an->isPausedPlayable());
    e.an->SetFPS(0);
    CHECK(e.an->fps == 1);
}

#ifndef _WIN32
TEST_CASE("riu CMC_Animo_Runner::getPixel 0x100301e0: no bound test, past the pixels strictCrash") {
    Env e;
    e.run("AN^SETFRAME(0)");
    CHECK_FALSE(abortsStrict([&] { e.run("AN^GETPIXEL(5000, 5000)"); }));
    RiuAnimo r;
    CHECK(abortsStrict([&] { e.run("AN^GETPIXEL(5000, 5000)"); }));
    CHECK(e.i("AN^GETPIXEL(5000, 5000)") == 0);
}
#endif

TEST_CASE("riu CAnimo::Next 0x10006f60: a 0x100000 loop at its end with 0x800000 chains, or stops on its event") {
    // LOOP: 2 frames, loop end 1, flags 0x100000; with and without a next event to chain to
    for (bool chain : {false, true}) {
        auto d = std::make_shared<engine::AnnData>();
        d->file.fps = 15;
        formats::AnnImage im;
        im.w = 2;
        im.h = 2;
        d->file.images.push_back(im);
        d->file.images.push_back(im);
        formats::AnnEvent ev;
        ev.name = "LOOP";
        ev.raw.assign(0x43, 0);
        ev.raw[0x20] = 2;
        ev.raw[0x28] = 1;
        ev.raw[0x34] = 0x10;
        ev.raw[0x36] = 0xff;
        ev.imageIndex = {0, 1};
        ev.frames.resize(2);
        d->file.events.push_back(ev);
        if (chain) {
            ev.name = "TAIL";
            ev.raw[0x20] = 1;
            ev.raw[0x28] = 0;
            ev.raw[0x34] = 0;
            ev.imageIndex = {1};
            ev.frames.resize(1);
            d->file.events.push_back(ev);
        }
        Env e(false, {"AN:ONFINISHED={LOG^SET([LOG+\"f\"]);}"});
        e.an->attach(d);
        RiuAnimo r;
        e.an->flags |= 0x800000;
        e.run("AN^PLAY(\"LOOP\")");
        e.an->next();
        REQUIRE(e.an->frame == 1);
        e.clear();
        const int got = e.an->next();
        if (chain) {
            // 0x10007087 .. 0x100070a6: +0x1c0 = the event + 1, frame 0, no Stop
            CHECK(e.logged() == "");
            CHECK(e.an->ev == 1);
            CHECK(e.an->frame == 0);
        } else {
            // 0x100070ab .. 0x100070d0: Stop(1) (vt 0x30 of +0x118), return 0; the event and the frame stay
            CHECK(e.logged() == "f");
            CHECK(got == 0);
            CHECK(e.an->ev == 0);
            CHECK(e.an->frame == 1);
        }
    }
}
