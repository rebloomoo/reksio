// ricint: what the integration of the ric groups added. CMC_Animo::done of ric 0x10035ba0 never clears +0x58 after
// CResourcesManager::remove 0x100caf80 (animoDoneNoClear) and calls removeCollisionsMonitoring (vt 0x90) on every
// path (animoDoneUnregistersAlways); ric's row is game_ric.cpp's, its runnerLacks the three tables together
#include <doctest.h>

#include <functional>

#include "engine/collision.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/object.h"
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

struct GameScope {
    const engine::GameProfile* was;
    explicit GameScope(const engine::GameProfile* g) : was(engine::swapGame(g)) {}
    ~GameScope() { engine::swapGame(was); }
};

// a scene with MC, a monitored ANIMO alone on Q.ANN (one listed use)
struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    std::vector<std::shared_ptr<engine::AnnData>> keep;
    Env() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        for (const char* f : {"P.ANN", "Q.ANN"}) {
            auto d = boxAnn();
            engine::Resources::Prepared p;
            p.anns.push_back({engine::resolveFile(f, scene.fileDir()), d});
            eng.resources().adopt(p);
            keep.push_back(d);
        }
        std::vector<std::string> lines = {"OBJECT=MC", "MC:TYPE=ANIMO", "MC:FILENAME=Q.ANN", "MC:TOCANVAS=TRUE",
                                          "MC:PRIORITY=3", "MC:MONITORCOLLISION=TRUE"};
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

TEST_CASE("ric CMC_Animo::done 0x10035ba0: the last use of a listed player leaves the inspector (vt 0x90)") {
    CHECK(engine::gameRic.animoDoneNoClear);
    CHECK(engine::gameRic.animoDoneUnregistersAlways);
    for (const engine::GameProfile* o : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc})
        CHECK_FALSE(o->animoDoneUnregistersAlways);
    GameScope g(&engine::gameRic);
    Env e;
    auto* mc = e.animo("MC");
    REQUIRE(objects::unitResources(e.eng).uses(mc->player()) == 1);
    CHECK(e.ci().notifierCount() == 1);
    // rikn's remove clears +0x58 and leaves the observer (test_collmon); ric's keeps +0x58 and unregisters
    mc->done();
    CHECK(e.ci().notifierCount() == 0);
}

TEST_CASE("ric CMC_Animo::done 0x10035ba0: a clone leaves the inspector too") {
    GameScope g(&engine::gameRic);
    Env e;
    e.run("MC^CLONE(1)");
    auto* c = e.animo("MC_1");
    REQUIRE(c);
    e.run("MC_1^MONITORCOLLISION(TRUE)");
    size_t n = e.ci().notifierCount();
    c->done();
    CHECK(e.ci().notifierCount() == n - 1);
}

#ifndef _WIN32
TEST_CASE("ric CMC_Animo::done 0x10035ba0: a clone on a listed player of one use deletes it twice") {
    // rikn's remove answers true and clears +0x58 (no stop, test_riknanimo); ric's delete follows the remove's
    CHECK(abortsInStrictMode([] {
        GameScope g(&engine::gameRic);
        Env e;
        e.run("MC^CLONE(1)");
        e.run("MC_1^LOAD(\"P.ANN\")");
        e.animo("MC_1")->done();
    }));
    CHECK_FALSE(abortsInStrictMode([] {
        GameScope g(&engine::gameRikn);
        Env e;
        e.run("MC^CLONE(1)");
        e.run("MC_1^LOAD(\"P.ANN\")");
        e.animo("MC_1")->done();
    }));
}
#endif

TEST_CASE("ric's row: every group applied, runnerLacks the three tables") {
    const auto& g = engine::gameRic;
    CHECK(std::string(g.key) == "ric");
    CHECK(g.blit != nullptr);
    CHECK(g.blendAlpha16 != nullptr);
    CHECK(g.frameOffset != nullptr);
    CHECK(g.imageNameIsImg != nullptr);
    CHECK(g.databaseAddName != nullptr);
    CHECK(g.runnerOverrideColl != nullptr);
    CHECK(g.signalNullBehaviourCalls);
    REQUIRE(g.runnerLacks);
    CHECK(g.runnerLacks(objects::TScene, "RESUMESEQONLY"));
    CHECK(g.runnerLacks(objects::TArray, "FILL"));
    CHECK(g.runnerLacks(objects::TAnimo, "GETFPS"));
    CHECK_FALSE(g.runnerLacks(objects::TAnimo, "PLAY"));
    CHECK(g.runnerLacks(objects::TNetClient, "GETLATESTTEXT"));
    CHECK_FALSE(g.runnerLacks(objects::TNetClient, "CONNECT"));
}
