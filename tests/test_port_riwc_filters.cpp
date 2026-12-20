// port-riwc-2: riwc's STATICFILTER record unlink 0x100a9d80 and frame notifier 0x100aa0c0:
// no e +8 test before done[] is read
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {
struct RiwcScope {
    const engine::GameProfile* was;
    RiwcScope() : was(engine::swapGame(&engine::gameRiwc)) {}
    ~RiwcScope() { engine::swapGame(was); }
};

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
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

// image 0: 2x1, image 1: 3x2; event A shows 0, B shows 1
std::shared_ptr<engine::AnnData> twoImageAnn() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    auto img = [&](int w, int h, std::vector<uint16_t> px) {
        formats::AnnImage im;
        im.w = w;
        im.h = h;
        im.packed.w = w;
        im.packed.h = h;
        for (uint16_t v : px) {
            im.packed.data.push_back((uint8_t)(v & 0xff));
            im.packed.data.push_back((uint8_t)(v >> 8));
        }
        d->file.images.push_back(im);
    };
    img(2, 1, {11, 22});
    img(3, 2, {1, 2, 3, 4, 5, 6});
    for (int i = 0; i < 2; i++) {
        formats::AnnEvent e;
        e.name = i ? "B" : "A";
        e.raw.assign(0x43, 0);
        e.raw[0x20] = 1;
        e.raw[0x36] = 0xff;
        e.imageIndex.push_back(i);
        e.frames.push_back({});
        d->file.events.push_back(e);
    }
    return d;
}

struct FilterScene {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Animo* an = nullptr;
    objects::StaticFilter* f = nullptr;
    FilterScene() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto cf = std::make_shared<script::CnvFile>(script::parseCnvLines(
            {"OBJECT=AN", "AN:TYPE=ANIMO", "OBJECT=F", "F:TYPE=STATICFILTER", "F:ACTION=ROTATE"}));
        eng.initObjects(eng.createObjects(&scene, cf));
        an = static_cast<objects::Animo*>(scene.getObject("AN"));
        f = static_cast<objects::StaticFilter*>(scene.getObject("F"));
        REQUIRE(an);
        REQUIRE(f);
        an->attach(twoImageAnn());
        run("AN^SETFRAME(\"A\",0)");
        run("F^SETPROPERTY(\"ANGLE\",\"90\")");
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
};
}  // namespace

TEST_CASE("riwc STATICFILTER unlink 0x100a9d80: an ANIMO linked without CANUNDO reads done[] at null") {
    // rikn's N 0x1008d0e0 tests e +8 first: nothing happens
    CHECK_FALSE(strictStops([] {
        FilterScene s;
        s.run("F^LINK(\"AN\")");
        s.run("F^UNLINK(\"AN\")");
    }));
    CHECK(strictStops([] {
        RiwcScope riwc;
        FilterScene s;
        s.run("F^LINK(\"AN\")");
        s.run("F^UNLINK(\"AN\")");
    }));
    // CURRENTFRAME false: the read is not made
    CHECK_FALSE(strictStops([] {
        RiwcScope riwc;
        FilterScene s;
        s.run("F^SETPROPERTY(\"CURRENTFRAME\",\"FALSE\")");
        s.run("F^LINK(\"AN\")");
        s.run("F^UNLINK(\"AN\")");
    }));
    // with CANUNDO at the LINK (every riwc script) the arrays exist: restored as before
    CHECK_FALSE(strictStops([] {
        RiwcScope riwc;
        FilterScene s;
        s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
        s.run("F^LINK(\"AN\")");
        s.run("F^UNLINK(\"AN\")");
    }));
    // the guard: the record goes, the rotation stays
    RiwcScope riwc;
    FilterScene s;
    s.run("F^LINK(\"AN\")");
    CHECK(s.an->imageW(0) == 1);
    s.run("F^UNLINK(\"AN\")");
    CHECK(s.f->records().empty());
    CHECK(s.an->imageW(0) == 1);
}

TEST_CASE("riwc STATICFILTER frame notifier 0x100aa0c0: a frame change of an ANIMO linked without CANUNDO") {
    CHECK_FALSE(strictStops([] {
        FilterScene s;
        s.run("F^LINK(\"AN\")");
        s.run("AN^SETFRAME(\"B\",0)");
    }));
    CHECK(strictStops([] {
        RiwcScope riwc;
        FilterScene s;
        s.run("F^LINK(\"AN\")");
        s.run("AN^SETFRAME(\"B\",0)");
    }));
    CHECK_FALSE(strictStops([] {
        RiwcScope riwc;
        FilterScene s;
        s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
        s.run("F^LINK(\"AN\")");
        s.run("AN^SETFRAME(\"B\",0)");
    }));
}
