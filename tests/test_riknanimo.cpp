// CMC_Animo::done N 0x1002edb0 / W 0x1002f100 / riwc 0x1003af90: a clone (or an object outside a scene) whose
// player is listed and still held by others deletes it under the list. strictCrash in strict mode, otherwise the
// holders keep it and the last remove deletes it once
#include <doctest.h>

#include <functional>

#include "engine/engine.h"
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
std::shared_ptr<engine::AnnData> oneFrameAnn() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    formats::AnnImage im;
    im.w = im.h = 2;
    d->file.images.push_back(im);
    formats::AnnEvent e;
    e.name = "A";
    e.raw.assign(0x43, 0);
    e.raw[0x20] = 1;
    e.raw[0x36] = 0xff;
    e.imageIndex.push_back(0);
    e.frames.push_back({});
    d->file.events.push_back(e);
    return d;
}

struct AnEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    std::vector<std::shared_ptr<engine::AnnData>> keep;
    AnEnv() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        for (const char* f : {"P.ANN", "Q.ANN"}) {
            auto d = oneFrameAnn();
            engine::Resources::Prepared p;
            p.anns.push_back({engine::resolveFile(f, scene.fileDir()), d});
            eng.resources().adopt(p);
            keep.push_back(d);
        }
        std::vector<std::string> lines = {"OBJECT=A0", "A0:TYPE=ANIMO", "A0:FILENAME=P.ANN", "A0:TOCANVAS=TRUE",
                                          "A0:PRIORITY=3"};
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
        REQUIRE(animo("A0"));
    }
    void run(const std::string& s) { script::runText(s, ctx); }
    objects::Animo* animo(const std::string& n) { return static_cast<objects::Animo*>(scene.getObject(n)); }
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

TEST_CASE("CMC_Animo::done 0x1002edb0: a clone holding a listed player others hold") {
    AnEnv e;
    auto& ur = objects::unitResources(e.eng);
    auto* a0 = e.animo("A0");
    CHECK(ur.uses(a0->player()) == 1);
    e.run("A0^CLONE(1)");
    auto* c = e.animo("A0_1");
    REQUIRE(c);
    CHECK(c->isClone);
    // the copy is a CAnimo of its own, not listed
    CHECK(c->player() != a0->player());
    CHECK_FALSE(ur.contains(c->player()));
    // the clone loads another file (its own file keeps the copy): a new listed player; A0 loads it too,
    // the listed player with one more use
    e.run("A0_1^LOAD(\"Q.ANN\")");
    objects::Animo* shared = c->player();
    CHECK(ur.uses(shared) == 1);
    e.run("A0^LOAD(\"Q.ANN\")");
    CHECK(a0->player() == shared);
    CHECK(ur.uses(shared) == 2);
    // default: remove answers false, the guard keeps the player for A0 (the dll deletes it here)
    c->done();
    CHECK(ur.contains(shared));
    CHECK(ur.uses(shared) == 1);
    CHECK(a0->player() == shared);
    CHECK(e.eng.canvas().contains(shared));
    // the last holder's remove deletes it, once
    a0->done();
    CHECK_FALSE(ur.contains(shared));
}

#ifndef _WIN32
TEST_CASE("CMC_Animo::done 0x1002edb0: strictCrash only for the listed player held by others") {
    // clone on the shared listed player: the dll's delete under the list
    CHECK(abortsInStrictMode([] {
        AnEnv e;
        e.run("A0^CLONE(1)");
        e.run("A0_1^LOAD(\"Q.ANN\")");
        e.run("A0^LOAD(\"Q.ANN\")");
        e.animo("A0_1")->done();
    }));
    // clone on a listed player of its own: remove deletes it and clears +0x58, nothing more
    CHECK_FALSE(abortsInStrictMode([] {
        AnEnv e;
        e.run("A0^CLONE(1)");
        e.run("A0_1^LOAD(\"Q.ANN\")");
        e.animo("A0_1")->done();
        e.animo("A0")->done();
    }));
    // clone not listed: deleted outright; the original in the scene with others holding: vt 0xa4 only
    CHECK_FALSE(abortsInStrictMode([] {
        AnEnv e;
        e.run("A0^CLONE(1)");
        e.animo("A0_1")->done();
        e.run("A0^CLONE(1)");
        e.run("A0_2^LOAD(\"Q.ANN\")");
        e.run("A0^LOAD(\"Q.ANN\")");
        e.animo("A0")->done();
        e.animo("A0_2")->done();
    }));
}
#endif
