// CMC_Animo::done N 0x1002edb0 / W 0x1002f100 / riwc 0x1003af90 and CMC_Image::done N 0x100630f0 / W 0x10063570 /
// riwc 0x10077f40 call removeCollisionsMonitoring (vt 0xa4 / 0xa0, riwc 0x94 / 0x90) only in a scene, not a clone,
// with +0x58 / +0x54 left after the resources' remove. no dtor (~CMC_Animo 0x1002dba0, ~CMC_Image 0x100623f0,
// ~CMC_VirtualGraphicsObject 0x100a10e0, ~CGraphicsObject 0x100bd960) tells the inspector, so the observer and the
// graphic's entry stay as freed memory: a later notify / tick reading them is a strictCrash, skipped by default
#include <doctest.h>

#include <functional>

#include "engine/collision.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/sequence.h"
#include "script/cnv.h"
#include "script/interp.h"

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#include <csignal>
#include "objects/behaviour.h"
#endif

using namespace bloomoo;

namespace {
std::shared_ptr<engine::AnnData> boxAnn() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    formats::AnnImage im;
    im.w = im.h = 10;
    im.packed.w = im.packed.h = 10;
    im.packed.data.assign(200, 0);
    d->file.images.push_back(im);
    formats::AnnEvent e;
    e.name = "A";
    e.raw.assign(0x43, 0);
    e.raw[0x20] = 1;
    e.raw[0x36] = 0xff;
    e.imageIndex = {0};
    e.frames.resize(1);
    d->file.events.push_back(e);
    return d;
}

struct Box : gfx::Drawable {
    gfx::Rect r;
    explicit Box(int x0) : r{x0, 0, x0 + 10, 10} {}
    bool isVisible() const override { return true; }
    void setVisible(bool) override {}
    gfx::Rect boundingBox() const override { return r; }
    void draw(gfx::Surface&) override {}
    void drawAt(gfx::Surface&, int, int) override {}
    int gfxWidth() const override { return 10; }
    int gfxHeight() const override { return 10; }
    const uint8_t* gfxAlpha() const override { return nullptr; }
};

struct Recorder : engine::CollisionObserver {
    int calls = 0;
    void onCollision(gfx::Drawable*, gfx::Drawable*) override { calls++; }
    void onCollisionFinished(gfx::Drawable*, gfx::Drawable*) override { calls++; }
};

// a scene with monitored ANIMOs: MA and MB on P.ANN (one listed player, two uses), MC alone on Q.ANN
struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    std::vector<std::shared_ptr<engine::AnnData>> keep;
    explicit Env(std::vector<std::string> extra = {}) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        for (const char* f : {"P.ANN", "Q.ANN", "R.ANN"}) {
            auto d = boxAnn();
            engine::Resources::Prepared p;
            p.anns.push_back({engine::resolveFile(f, scene.fileDir()), d});
            eng.resources().adopt(p);
            keep.push_back(d);
        }
        std::vector<std::string> lines;
        auto add = [&](const char* n, const char* f, const char* mon) {
            for (std::string l : {std::string("OBJECT=") + n, std::string(n) + ":TYPE=ANIMO",
                                  std::string(n) + ":FILENAME=" + f, std::string(n) + ":TOCANVAS=TRUE",
                                  std::string(n) + ":PRIORITY=3", std::string(n) + ":" + mon + "=TRUE"})
                lines.push_back(l);
        };
        add("MC", "Q.ANN", "MONITORCOLLISION");
        for (auto& l : extra) lines.push_back(l);
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    void run(const std::string& s) { script::runText(s, ctx); }
    objects::Animo* animo(const std::string& n) { return static_cast<objects::Animo*>(scene.getObject(n)); }
    engine::CollisionInspector& ci() { return eng.collisions(); }
};

#ifndef _WIN32
bool abortsInStrictMode(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
#endif
}  // namespace

TEST_CASE("CMC_Animo::done: the last use of a listed player leaves the observer and the entry (RiKN ANNMASKWEGL)") {
    // wegorze.cnv:385 ANNMASKWEGL: a scene ANIMO, FILENAME listed with one use, MONITORCOLLISION=TRUE
    Env e;
    auto* mc = e.animo("MC");
    auto& ur = objects::unitResources(e.eng);
    REQUIRE(ur.uses(mc->player()) == 1);
    CHECK(e.ci().notifierCount() == 1);
    CHECK(e.ci().monitored().size() == 1);
    // remove 0x10005d2b answers true (deleted), +0x58 = 0: no vt 0xa4
    mc->done();
    CHECK(e.ci().notifierCount() == 1);
    CHECK(e.ci().freedNotifiers() == 0);
    REQUIRE(e.ci().monitored().size() == 1);
    CHECK(e.ci().monitored()[0]->freed);
    CHECK(e.ci().monitored()[0]->active);
    // the scene's delete: ~CMC_Animo leaves the observer too
    e.scene.removeObject(mc);
    CHECK(e.ci().notifierCount() == 1);
    CHECK(e.ci().freedNotifiers() == 1);
    // nothing is ever queued (the entry's +0x140 is clear, nothing else is monitored): no tick reads them
    e.ci().tick();
}

TEST_CASE("CMC_Animo::done: a listed player others hold, in a scene: vt 0xa4 (observer out, entry inactive)") {
    Env e({"OBJECT=MA", "MA:TYPE=ANIMO", "MA:FILENAME=P.ANN", "MA:TOCANVAS=TRUE", "MA:MONITORCOLLISION=TRUE",
           "OBJECT=MB", "MB:TYPE=ANIMO", "MB:FILENAME=P.ANN", "MB:TOCANVAS=TRUE"});
    auto* ma = e.animo("MA");
    auto* mb = e.animo("MB");
    auto& ur = objects::unitResources(e.eng);
    REQUIRE(ma->player() == mb->player());
    CHECK(ur.uses(ma->player()) == 2);
    objects::Animo* p = ma->player();
    CHECK(e.ci().notifierCount() == 2);
    ma->done();
    CHECK(e.ci().notifierCount() == 1);
    REQUIRE(e.ci().find(p));
    CHECK_FALSE(e.ci().find(p)->active);
    CHECK_FALSE(e.ci().find(p)->freed);
    CHECK(ur.uses(p) == 1);
}

TEST_CASE("CMC_Animo::done: a clone keeps its observer (no vt 0xa4 on the delete branch)") {
    Env e;
    e.run("MC^CLONE(1)");
    auto* c = e.animo("MC_1");
    REQUIRE(c);
    e.run("MC_1^MONITORCOLLISION(FALSE)");
    size_t n = e.ci().notifierCount();
    c->done();
    CHECK(e.ci().notifierCount() == n);
    CHECK(e.ci().freedMonitored() == 1);
}

TEST_CASE("collision inspector: a freed observer is skipped by default") {
    engine::CollisionInspector ci;
    Recorder a, b;
    ci.addNotifier(&a);
    ci.addNotifier(&b);
    ci.observerFreed(&a);
    // a new object never matches the stale entry
    ci.addNotifier(&a);
    CHECK(ci.notifierCount() == 3);
    Box x(0), y(5);
    ci.notify(1, &x, &y);
    CHECK(a.calls == 1);
    CHECK(b.calls == 1);
    ci.removeNotifier(&a);
    CHECK(ci.notifierCount() == 2);
    CHECK(ci.freedNotifiers() == 1);
}

TEST_CASE("collision inspector: a freed entry stays, inactive ones queued leave at the tick's end") {
    engine::CollisionInspector ci;
    Recorder r;
    ci.addNotifier(&r);
    Box a(0), b(5), c(50);
    ci.addMonitoredObject(&a, false);
    ci.addMonitoredObject(&b, false);
    ci.addMonitoredObject(&c, false);
    ci.onPositionChanged(&b);
    ci.forget(&b);
    CHECK(ci.monitored().size() == 3);
    CHECK_FALSE(ci.find(&b));
    // the queued freed entry is skipped, it stays (active)
    ci.tick();
    CHECK(r.calls == 0);
    CHECK(ci.monitored().size() == 3);
    // c's entry inactive, queued, then freed: dropped at the end of the tick
    ci.removeMonitoredObject(&c);
    ci.onPositionChanged(&c);
    ci.forget(&c);
    ci.tick();
    CHECK(ci.monitored().size() == 2);
    // a moving onto b's old place: the freed b is skipped, nothing told
    ci.onPositionChanged(&a);
    ci.tick();
    CHECK(r.calls == 0);
}

#ifndef _WIN32
TEST_CASE("collision inspector strict: reads of freed observers and entries crash") {
    // notify 0x10002da6 through a freed observer
    CHECK(abortsInStrictMode([] {
        engine::CollisionInspector ci;
        Recorder a;
        ci.addNotifier(&a);
        ci.observerFreed(&a);
        Box x(0), y(5);
        ci.notify(1, &x, &y);
    }));
    // tick 0x100048c7: vt 0xe8 of a freed active entry, inner loop
    CHECK(abortsInStrictMode([] {
        engine::CollisionInspector ci;
        Box a(0), b(50);
        ci.addMonitoredObject(&a, false);
        ci.addMonitoredObject(&b, false);
        ci.forget(&b);
        ci.onPositionChanged(&a);
        ci.tick();
    }));
    // and the outer loop: freed while queued
    CHECK(abortsInStrictMode([] {
        engine::CollisionInspector ci;
        Box a(0);
        ci.addMonitoredObject(&a, false);
        ci.onPositionChanged(&a);
        ci.forget(&a);
        ci.tick();
    }));
    // an inactive freed entry is never read
    CHECK_FALSE(abortsInStrictMode([] {
        engine::CollisionInspector ci;
        Box a(0), b(5);
        ci.addMonitoredObject(&a, false);
        ci.addMonitoredObject(&b, false);
        ci.removeMonitoredObject(&b);
        ci.forget(&b);
        ci.onPositionChanged(&a);
        ci.tick();
    }));
    // ANNMASKWEGL's path in RiKN: nothing reads them
    CHECK_FALSE(abortsInStrictMode([] {
        Env e;
        auto* mc = e.animo("MC");
        mc->done();
        e.scene.removeObject(mc);
        e.ci().tick();
    }));
    // a monitored ANIMO left in the inspector, another one moving: the tick reads the freed one
    CHECK(abortsInStrictMode([] {
        Env e({"OBJECT=MD", "MD:TYPE=ANIMO", "MD:FILENAME=R.ANN", "MD:TOCANVAS=TRUE", "MD:MONITORCOLLISION=TRUE"});
        auto* mc = e.animo("MC");
        mc->done();
        e.scene.removeObject(mc);
        e.run("MD^MONITORCOLLISION(FALSE)");
        e.run("MD^SETPOSITION(1,1)");
        e.ci().tick();
    }));
}
#endif
