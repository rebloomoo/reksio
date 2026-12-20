// the runner and filter half of riu's scene group (RiU-piklib71/PIKLIB71.dll):
// FILTER, STATICFILTER and VECTOR's toString under a row with the half's fields set (riwc's with
// applyRiuSceneRunners, so the rest of the riu row does not change what the cases run), and riwc's paths unchanged
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/game_scene_riu.h"
#include "engine/resources.h"
#include "gfx/surface.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/filter.h"
#include "objects/image.h"
#include "objects/misc.h"
#include "objects/vector.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {

const engine::GameProfile& lwaRow() {
    static const engine::GameProfile g = [] {
        engine::GameProfile p = engine::gameRiwc;
        p.key = "riu";
        engine::applyRiuSceneRunners(p);
        return p;
    }();
    return g;
}

struct Riu {
    const engine::GameProfile* was;
    Riu() : was(engine::swapGame(&lwaRow())) {}
    ~Riu() { engine::swapGame(was); }
};

struct Riwc {
    const engine::GameProfile* was;
    Riwc() : was(engine::swapGame(&engine::gameRiwc)) {}
    ~Riwc() { engine::swapGame(was); }
};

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

formats::Bitmap bmpOf(int w, int h, std::vector<uint16_t> px, std::vector<uint8_t> alpha = {}) {
    formats::Bitmap b;
    b.w = w;
    b.h = h;
    b.px = std::move(px);
    b.alpha = std::move(alpha);
    return b;
}

// image 0: 2x1 at (5,5), image 1: 3x2 at (0,0); event A shows 0, B shows 1
std::shared_ptr<engine::AnnData> twoImageAnn() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    auto img = [&](int w, int h, int x, int y, std::vector<uint16_t> px) {
        formats::AnnImage im;
        im.w = w;
        im.h = h;
        im.x = x;
        im.y = y;
        im.packed.w = w;
        im.packed.h = h;
        for (uint16_t v : px) {
            im.packed.data.push_back((uint8_t)(v & 0xff));
            im.packed.data.push_back((uint8_t)(v >> 8));
        }
        d->file.images.push_back(im);
    };
    img(2, 1, 5, 5, {11, 22});
    img(3, 2, 0, 0, {1, 2, 3, 4, 5, 6});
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

struct Scene {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Scene(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
};

struct StaticScene : Scene {
    objects::Animo* an = nullptr;
    objects::StaticFilter* f = nullptr;
    explicit StaticScene(const std::string& action)
        : Scene({"OBJECT=AN", "AN:TYPE=ANIMO", "OBJECT=F", "F:TYPE=STATICFILTER", "F:ACTION=" + action}) {
        an = static_cast<objects::Animo*>(scene.getObject("AN"));
        f = static_cast<objects::StaticFilter*>(scene.getObject("F"));
        REQUIRE(an);
        REQUIRE(f);
        an->attach(twoImageAnn());
        run("AN^SETFRAME(\"A\",0)");
    }
};

struct DynScene : Scene {
    objects::Filter* f = nullptr;
    objects::Image* im = nullptr;
    explicit DynScene(const std::string& action, std::vector<std::string> extra = {})
        : Scene([&] {
              std::vector<std::string> l = {"OBJECT=IM", "IM:TYPE=IMAGE", "OBJECT=V", "V:TYPE=STRING", "V:VALUE=",
                                            "OBJECT=F", "F:TYPE=FILTER", "F:ACTION=" + action};
              l.insert(l.end(), extra.begin(), extra.end());
              return l;
          }()) {
        f = static_cast<objects::Filter*>(scene.getObject("F"));
        im = static_cast<objects::Image*>(scene.getObject("IM"));
        REQUIRE(f);
        REQUIRE(im);
        im->setBitmapRef(std::make_shared<formats::Bitmap>(bmpOf(1, 1, {1})), true);
    }
    std::string v() { return scene.getObject("V")->value().toStr(); }
};

}  // namespace

TEST_CASE("riu CMC_StaticFilter 0x1006c340: six kinds, ROTATE ANGLE only, SCALE FACTORX / FACTORY, no ONEATTIME") {
    Riu r;
    using K = objects::StaticFilter::Kind;
    CHECK(StaticScene("ROTATE").f->kind == K::Rotate);
    CHECK(StaticScene("COLORCHANNEL").f->kind == K::ColorChannel);
    CHECK(StaticScene("RANDOMJITTER").f->kind == K::None);
    CHECK(StaticScene("WAVES").f->kind == K::None);
    StaticScene ro("ROTATE");
    ro.run("F^SETPROPERTY(\"SMOOTH\",\"2\")");
    ro.run("F^SETPROPERTY(\"ONEATTIME\",\"TRUE\")");
    ro.run("F^SETPROPERTY(\"ANGLE\",\"90\")");
    ro.run("F^SETPROPERTY(\"CANUNDO\",\"true\")");
    CHECK(ro.f->smooth == 0);
    CHECK(!ro.f->oneAtTime);
    CHECK(ro.f->angle == 90);
    CHECK(ro.f->canUndo);
    StaticScene sc("SCALE");
    sc.run("F^SETPROPERTY(\"BYCENTER\",\"TRUE\")");
    sc.run("F^SETPROPERTY(\"FACTORY\",\"2\")");
    CHECK(!sc.f->byCenter);
    CHECK(sc.f->factorY == 2.0);
    // the other games keep their own keys: riwc's ROTATE takes ANGLE only too (staticFilterKeysRiwcRic, main 1547f80),
    // rikn's SMOOTH
    Riwc w;
    StaticScene ro2("ROTATE");
    ro2.run("F^SETPROPERTY(\"SMOOTH\",\"2\")");
    CHECK(ro2.f->smooth == 0);
    CHECK(StaticScene("WAVES").f->kind == K::Waves);
}

TEST_CASE("riu frame observer 0x1006d570: the frame left stays filtered, UNLINK 0x1006d2c0 restores every one") {
    Riu r;
    StaticScene s("ROTATE");
    s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    s.run("F^SETPROPERTY(\"ANGLE\",\"90\")");
    s.run("F^LINK(\"AN\")");
    CHECK(s.an->imageW(0) == 1);
    CHECK(s.an->imageH(0) == 2);
    s.run("AN^SETFRAME(\"B\",0)");
    // image 0 keeps its rotation (riwc's observer puts it back), image 1 is rotated
    CHECK(s.an->imageW(0) == 1);
    CHECK(s.an->imageW(1) == 2);
    CHECK(s.an->imageH(1) == 3);
    REQUIRE(s.f->records().size() == 1);
    CHECK(s.f->records()[0]->done == std::vector<uint8_t>{1, 1});
    s.run("AN^SETFRAME(\"A\",0)");
    CHECK(s.an->imageW(0) == 1);
    s.run("F^UNLINK(\"AN\")");
    CHECK(s.an->imageW(0) == 2);
    CHECK(s.an->imageH(0) == 1);
    CHECK(s.an->imageW(1) == 3);
    CHECK(s.f->records().empty());
    Riwc w;
    StaticScene t("ROTATE");
    t.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    t.run("F^SETPROPERTY(\"ANGLE\",\"90\")");
    t.run("F^LINK(\"AN\")");
    t.run("AN^SETFRAME(\"B\",0)");
    CHECK(t.an->imageW(0) == 2);
}

TEST_CASE("riu backup all 0x1006ce10 writes alpha[] / done[] a kind without vt 0x44 / 0x48 never made; no CANUNDO, the observer reads done[] null") {
    Riu r;
    CHECK(strictStops([] {
        StaticScene s("GRAYSCALE");
        s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
        s.run("F^LINK(\"AN\")");
    }));
    CHECK(strictStops([] {
        StaticScene s("ROTATE");
        s.run("F^LINK(\"AN\")");
        s.run("AN^SETFRAME(\"B\",0)");
    }));
    CHECK(!strictStops([] {
        StaticScene s("ROTATE");
        s.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
        s.run("F^LINK(\"AN\")");
        s.run("AN^SETFRAME(\"B\",0)");
        s.run("F^UNLINK(\"AN\")");
    }));
}

TEST_CASE("riu CMC_Filter 0x1004d4a0: no WAVING, no ONEATTIME; a done kernel stops by the graphics object 0x1004e640") {
    {
        Riu r;
        CHECK(DynScene("WAVING").f->filter() == nullptr);
        CHECK(DynScene("WATER").f->filter() != nullptr);
        DynScene s("FADEIN", {"F:ONSTARTED^IM={V^SET([V+\"s\"]);}", "F:ONFINISHED={V^SET([V+\"f\"]);}",
                              "F:ONTICK={V^SET([V+\"t\"]);}"});
        s.run("F^SETPROPERTY(\"ONEATTIME\",\"TRUE\")");
        CHECK(!s.f->filter()->settings.oneAtTime);
        s.run("F^SETPROPERTY(\"SPEED\",\"200\")");
        s.run("F^LINK(\"IM\")");
        s.run("F^START(\"IM\")");
        s.f->filter()->tick();
        CHECK(s.im->opacity == 200);
        CHECK(s.v() == "sf");
        // END: the stop of IM, its notifier vt 8 (ONTICK)
        s.f->filter()->tick();
        CHECK(s.im->opacity == 255);
        CHECK(s.v() == "sft");
        CHECK(s.run("F^ISRUNNING(\"IM\")").b == false);
        s.f->filter()->tick();
        CHECK(s.v() == "sft");
    }
    Riwc w;
    CHECK(DynScene("WAVING").f->filter() != nullptr);
    DynScene s("FADEIN");
    s.run("F^SETPROPERTY(\"SPEED\",\"200\")");
    s.run("F^LINK(\"IM\")");
    s.run("F^START(\"IM\")");
    s.f->filter()->tick();
    s.f->filter()->tick();
    // riwc's done kernel stops by the graphics object too (vt 0x30 0x10071890: record +0x10 into vt 0x34)
    CHECK(s.run("F^ISRUNNING(\"IM\")").b == false);
}

TEST_CASE("riu CMC_Vector::toString 0x1007ba60: no \"0.\" before the doubles") {
    auto make = [] {
        Scene s({"OBJECT=VE", "VE:TYPE=VECTOR", "VE:SIZE=2", "VE:VALUE=0.5,3"});
        auto* v = static_cast<objects::Vector*>(s.scene.getObject("VE"));
        REQUIRE(v);
        return v->toString();
    };
    std::string riu, riwc;
    {
        Riu r;
        riu = make();
    }
    {
        Riwc w;
        riwc = make();
    }
    // v[0] < 1: riwc puts "0." before each double, riu nothing
    const size_t comma = riu.find(',');
    REQUIRE(comma != std::string::npos);
    CHECK(riwc == "0." + riu.substr(0, comma) + ",0." + riu.substr(comma + 1));
}
