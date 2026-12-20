// FILTER: CMC_Filter N 0x1005d220 and the dynamic filters behind it
// (conditions, expressions and filters, Difference 10). each case is built from the listings
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>

#include "engine/engine.h"
#include "gfx/surface.h"
#include "objects/archive.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/filter.h"
#include "objects/image.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {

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

formats::Bitmap bmpOf(int w, int h, std::vector<uint16_t> px, std::vector<uint8_t> alpha = {}) {
    formats::Bitmap b;
    b.w = w;
    b.h = h;
    b.px = std::move(px);
    b.alpha = std::move(alpha);
    return b;
}

struct DynScene {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Filter* f = nullptr;
    objects::Image* im = nullptr;
    explicit DynScene(const std::string& action, std::vector<std::string> extra = {}) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        std::vector<std::string> l = {"OBJECT=IM", "IM:TYPE=IMAGE", "OBJECT=V", "V:TYPE=STRING", "V:VALUE=",
                                      "OBJECT=F", "F:TYPE=FILTER", "F:ACTION=" + action};
        l.insert(l.end(), extra.begin(), extra.end());
        auto file = std::make_shared<script::CnvFile>(script::parseCnvLines(l));
        eng.initObjects(eng.createObjects(&scene, file));
        f = static_cast<objects::Filter*>(scene.getObject("F"));
        im = static_cast<objects::Image*>(scene.getObject("IM"));
        REQUIRE(f);
        REQUIRE(im);
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    std::string v() { return scene.getObject("V")->value().toStr(); }
    void tick(int n = 1) {
        for (int i = 0; i < n; i++) f->filter()->tick();
    }
    void pixels(int w, int h, std::vector<uint16_t> px, std::vector<uint8_t> alpha = {}) {
        im->setBitmapRef(std::make_shared<formats::Bitmap>(bmpOf(w, h, std::move(px), std::move(alpha))), true);
    }
};

}  // namespace

TEST_CASE("difference 10: createFilter N 0x1005cf00 makes the six kinds with their settings, an unknown ACTION reads through null") {
    using K = objects::DynamicFilter::Kind;
    DynScene in("FADEIN");
    CHECK(in.f->type() == objects::TFilter);
    CHECK(in.f->filter()->kind == K::FadeIn);
    CHECK(in.f->filter()->settings.id == 1);
    CHECK(in.f->filter()->settings.speed == 0.1);
    CHECK(in.f->filter()->settings.start == 0.0);
    CHECK(in.f->filter()->settings.end == 255.0);
    // CXTimer::add(window +0x80, this, 1 ms, the notificator)
    REQUIRE(in.eng.timers().find(in.f->filter()));
    CHECK(in.eng.timers().find(in.f->filter())->elapse == 1);
    DynScene out("FADEOUT");
    CHECK(out.f->filter()->settings.id == 2);
    CHECK(out.f->filter()->settings.start == 255.0);
    CHECK(out.f->filter()->settings.end == 0.0);
    DynScene io("FADEINOUT");
    CHECK(io.f->filter()->kind == K::FadeInOut);
    CHECK(io.f->filter()->settings.id == 1);
    DynScene pa("PATH");
    CHECK(pa.f->filter()->settings.id == 4);
    CHECK(pa.f->filter()->settings.pathSpeed == 1);
    DynScene wa("WATER");
    CHECK(wa.f->filter()->settings.id == 5);
    CHECK(wa.f->filter()->settings.factor == 1.1);
    DynScene wv("WAVING");
    CHECK(wv.f->filter()->settings.id == 300);
    CHECK(wv.f->filter()->settings.amplitude == 4);
    CHECK(wv.f->filter()->settings.density == 1.0);
    // getBehavioursList 0x1005b2c0, vt 0x2c 0x1005b2b0
    CHECK(in.f->signalNames() ==
          std::vector<std::string>{"ONINIT", "ONDONE", "ONSIGNAL", "ONSTARTED", "ONFINISHED", "ONTICK"});
    CHECK(in.f->doneFirst());
    // operator== is case sensitive; an unknown ACTION reads +0x4c's +0x14 through null in the ctor
    CHECK(strictStops([] { DynScene("fadein"); }));
    DynScene low("fadein");
    CHECK(low.f->filter() == nullptr);
    CHECK(strictStops([] { DynScene("NOSUCH").run("F^SETPROPERTY(\"SPEED\",\"1\")"); }));
    // the settings by operator==, an unknown key to ONEATTIME's 0x1005a820
    wv.run("F^SETPROPERTY(\"AMPLITUDE\",\"7\")");
    wv.run("F^SETPROPERTY(\"DENSITY\",\"0.5\")");
    wv.run("F^SETPROPERTY(\"ONEATTIME\",\"true\")");
    CHECK(wv.f->filter()->settings.amplitude == 7);
    CHECK(wv.f->filter()->settings.density == 0.5);
    CHECK(wv.f->filter()->settings.oneAtTime);
    pa.run("F^SETPROPERTY(\"PATHDEF\",\"P\")");
    pa.run("F^SETPROPERTY(\"LOOPED\",\"TRUE\")");
    pa.run("F^SETPROPERTY(\"SPEED\",\"3\")");
    CHECK(pa.f->filter()->settings.pathDef == "P");
    CHECK(pa.f->filter()->settings.looped);
    CHECK(pa.f->filter()->settings.pathSpeed == 3);
    wa.run("F^SETPROPERTY(\"FACTOR\",\"2.5\")");
    CHECK(wa.f->filter()->settings.factor == 2.5);
    // FADE takes SPEED as a double, PATH as a number
    in.run("F^SETPROPERTY(\"SPEED\",\"2.5\")");
    CHECK(in.f->filter()->settings.speed == 2.5);
    // setProperty 0x1005d570 reads both parameters without an argc test
    CHECK(strictStops([] { DynScene("WATER").run("F^SETPROPERTY(\"FACTOR\")"); }));
    CHECK(strictStops([] { DynScene("WATER").run("F^LINK()"); }));
}

TEST_CASE("difference 10: the runner N 0x1005dc70: LINK, START, ISRUNNING, STOP, UNLINK and the notifier signals") {
    DynScene s("FADEIN", {"F:ONSTARTED^IM={V^SET([V+\"s\"]);}", "F:ONFINISHED={V^SET([V+\"f\"]);}",
                          "F:ONTICK={V^SET([V+\"t\"]);}"});
    s.pixels(1, 1, {1});
    // nothing linked: nothing
    s.run("F^START(\"IM\")");
    CHECK(s.v() == "");
    CHECK(s.run("F^ISRUNNING(\"IM\")").b == false);
    s.run("F^SETPROPERTY(\"SPEED\",\"100\")");
    s.run("F^LINK(\"IM\")");
    REQUIRE(s.f->filter()->records().size() == 1);
    CHECK(!s.f->filter()->records()[0]->running);
    // a second LINK finds the record
    s.run("F^LINK(\"IM\")");
    CHECK(s.f->filter()->records().size() == 1);
    // START: the notifiers' vt 0, ONSTARTED^IM; then e +8 = START and SetOpacity
    s.run("F^START(\"IM\")");
    CHECK(s.v() == "s");
    CHECK(s.im->opacity == 0);
    CHECK(s.run("F^ISRUNNING(\"IM\")").b == true);
    s.run("F^START(\"IM\")");
    CHECK(s.v() == "s");
    // each tick: e +4 + 1, the kernel; not done: the notifiers' vt 4, ONFINISHED
    s.tick();
    CHECK(s.im->opacity == 100);
    CHECK(s.v() == "sf");
    s.tick();
    CHECK(s.im->opacity == 200);
    // END reached: done, vt 0x30 0x1005baa0 stops the record's graphics object (+0x10): vt 0x28
    // (settings, 0), then the notifiers' vt 8: ONTICK; the run is over, later ticks do nothing
    s.tick();
    CHECK(s.im->opacity == 255);
    CHECK(s.v() == "sfft");
    CHECK(s.run("F^ISRUNNING(\"IM\")").b == false);
    s.tick(2);
    CHECK(s.v() == "sfft");
    // STOP of a stopped run: nothing
    s.run("F^STOP(\"IM\")");
    CHECK(s.v() == "sfft");
    CHECK(s.run("F^ISRUNNING(\"IM\")").b == false);
    // START again: a new run from START (ONSTARTED^IM), STOP ends it (ONTICK)
    s.run("F^START(\"IM\")");
    CHECK(s.run("F^ISRUNNING(\"IM\")").b == true);
    s.run("F^STOP(\"IM\")");
    CHECK(s.run("F^ISRUNNING(\"IM\")").b == false);
    CHECK(s.v() == "sfftst");
    s.clk.t += 50;
    s.eng.timers().poll();
    CHECK(s.v() == "sfftst");
    s.run("F^UNLINK(\"IM\")");
    CHECK(s.f->filter()->records().empty());
}

TEST_CASE("difference 10: the 1 ms CXTimer entry ticks the filter; ONFINISHED N 0x1005b520 reads ONSTARTED's flag") {
    DynScene s("FADEOUT", {"F:ONFINISHED={V^SET([V+\"f\"]);}"});
    s.pixels(1, 1, {1});
    s.run("F^LINK(\"IM\")");
    s.run("F^START(\"IM\")");
    CHECK(s.im->opacity == 255);
    // three polls 1 ms apart: three ticks
    for (int i = 0; i < 3; i++) {
        s.clk.t += 1;
        s.eng.timers().poll();
    }
    CHECK(s.f->filter()->records()[0]->step == 3);
    // no ONSTARTED handler, so no ONFINISHED either
    CHECK(s.v() == "");
    // 255 - 0.1 each tick; the opacity is set only when the new value is not the old integer
    CHECK(s.im->opacity == 254);
}

TEST_CASE("difference 10: FADEINOUT N 0x100b3340 by the direction byte no ctor writes, never done") {
    CHECK(strictStops([] {
        DynScene s("FADEINOUT");
        s.pixels(1, 1, {1});
        s.run("F^LINK(\"IM\")");
        s.run("F^START(\"IM\")");
        s.tick();
    }));
    DynScene s("FADEINOUT", {"F:ONSTARTED={V^SET([V+\"s\"]);}", "F:ONFINISHED={V^SET([V+\"f\"]);}"});
    s.pixels(1, 1, {1});
    s.run("F^SETPROPERTY(\"SPEED\",\"200\")");
    s.run("F^LINK(\"IM\")");
    s.run("F^START(\"IM\")");
    // the heap's byte taken as not 1: down first, held at START 0 and turned up, held at END
    // 255 and turned down
    s.tick();
    CHECK(s.im->opacity == 0);
    s.tick();
    CHECK(s.im->opacity == 200);
    s.tick();
    CHECK(s.im->opacity == 255);
    s.tick();
    CHECK(s.im->opacity == 55);
    CHECK(s.v() == "sffff");
}

TEST_CASE("difference 10: WATER N 0x100b7370 moves each pixel by (sin51[i] cos + cos51[i] sin) * FACTOR in the copy") {
    DynScene s("WATER");
    std::vector<uint16_t> px;
    std::vector<uint8_t> al;
    for (int i = 0; i < 16; i++) {
        px.push_back((uint16_t)(100 + i));
        al.push_back((i % 4 == 3 || i >= 12) ? 0 : 255);
    }
    s.pixels(4, 4, px, al);
    s.run("F^SETPROPERTY(\"FACTOR\",\"2\")");
    s.run("F^LINK(\"IM\")");
    REQUIRE(s.f->filter()->records()[0]->wsin.size() == 16);
    s.run("F^START(\"IM\")");
    s.tick();
    // i = 1; the offsets by the distance from (2, 2): -1, 0, 0 / 0, 1, 1 / 0, 1, 1; x held to
    // 0..4, y to 0..4; the alpha 0 pixels (the last row and column) are kept
    CHECK(s.im->bitmap()->px == std::vector<uint16_t>{100, 101, 102, 103, 104, 110, 111, 107, 108, 114, 115, 111,
                                                      112, 113, 114, 115});
    // FACTOR 0: every pixel its own copy's
    s.run("F^SETPROPERTY(\"FACTOR\",\"0\")");
    s.tick();
    CHECK(s.im->bitmap()->px == px);
    // a held edge reads past the w * h copy
    CHECK(strictStops([] {
        DynScene t("WATER");
        t.pixels(1, 1, {5});
        t.run("F^SETPROPERTY(\"FACTOR\",\"2\")");
        t.run("F^LINK(\"IM\")");
        t.run("F^START(\"IM\")");
        t.tick();
    }));
}

TEST_CASE("difference 10: WAVING N 0x100b7530 every tenth tick from the kept pixels, displacementFilter(points, 1, 0)") {
    DynScene s("WAVING");
    s.pixels(4, 2, {1, 2, 3, 4, 5, 6, 7, 8}, {10, 20, 30, 40, 50, 60, 70, 80});
    s.run("F^SETPROPERTY(\"AMPLITUDE\",\"2\")");
    s.run("F^LINK(\"IM\")");
    s.run("F^START(\"IM\")");
    // count 0: y = _ftol2(sin(col) * 2) = 0, 1, 1, 0; the source (y + row) * 4 + col when in (0, 8)
    s.tick();
    CHECK(s.im->bitmap()->px == std::vector<uint16_t>{0, 6, 7, 4, 5, 0, 0, 8});
    CHECK(s.im->bitmap()->alpha == std::vector<uint8_t>{10, 60, 70, 40, 50, 60, 70, 80});
    // counts 1..9 leave it
    s.tick(9);
    CHECK(s.im->bitmap()->px == std::vector<uint16_t>{0, 6, 7, 4, 5, 0, 0, 8});
    // count 10: the kept pixels back, then sin(col + 1) * 2 = 1, 1, 0, -1
    s.tick();
    CHECK(s.im->bitmap()->px == std::vector<uint16_t>{5, 6, 3, 0, 0, 0, 7, 4});
    CHECK(s.im->bitmap()->alpha == std::vector<uint8_t>{50, 60, 30, 40, 50, 60, 70, 40});
    // an image without alpha: displacementFilter reads it through null
    CHECK(strictStops([] {
        DynScene t("WAVING");
        t.pixels(2, 1, {1, 2});
        t.run("F^LINK(\"IM\")");
        t.run("F^START(\"IM\")");
        t.tick();
    }));
}

TEST_CASE("difference 10: PATH N 0x100b6f40: SPEED 0 divides by zero, a PATHDEF that is no PATH is read as one") {
    auto run = [](const char* speed, const char* def) {
        DynScene s("PATH");
        s.im->x = 3;
        s.im->y = 4;
        s.run(std::string("F^SETPROPERTY(\"SPEED\",\"") + speed + "\")");
        s.run(std::string("F^SETPROPERTY(\"PATHDEF\",\"") + def + "\")");
        s.run("F^LINK(\"IM\")");
        s.run("F^START(\"IM\")");
        // the record's start point is getPosition (0x1005c570)
        CHECK(s.f->filter()->records()[0]->px == 3);
        CHECK(s.f->filter()->records()[0]->py == 4);
        s.tick();
    };
    CHECK(strictStops([&] { run("0", "V"); }));
    CHECK(strictStops([&] { run("1", "V"); }));
    CHECK(strictStops([&] { run("1", "NOBODY"); }));
    // SPEED 2: the first tick (step 1) does nothing
    CHECK(!strictStops([&] { run("2", "V"); }));
}

TEST_CASE("difference 10: CMC_Filter::serialize N 0x1005d360 leaks the old filter, which keeps its entry and notifier") {
    DynScene s("FADEIN", {"F:ONSTARTED={V^SET([V+\"s\"]);}"});
    objects::DynamicFilter* old = s.f->filter();
    // storing: the name, the handler count (the handler table's keys crash CMC_Object::serialize,
    // so the loading side is built by hand), ACTION
    DynScene plain("FADEIN");
    objects::XArchive st;
    plain.f->archive(st);
    objects::XArchive want;
    want.putString("F");
    want.putInt(0);
    want.putString("FADEIN");
    CHECK(st.data == want.data);
    objects::XArchive ar;
    ar.putString("F");
    ar.putInt(0);
    ar.putString("FADEIN");
    ar.storing = false;
    s.f->archive(ar);
    CHECK(s.f->action == "FADEIN");
    CHECK(s.f->filter() != old);
    CHECK(s.eng.timers().find(old));
    CHECK(s.eng.timers().find(s.f->filter()));
    // an unknown ACTION read back keeps +0x4c and adds the notifier again: each signal twice
    objects::XArchive ar2;
    ar2.putString("F");
    ar2.putInt(0);
    ar2.putString("NOSUCH");
    ar2.storing = false;
    objects::DynamicFilter* cur = s.f->filter();
    s.f->archive(ar2);
    CHECK(s.f->filter() == cur);
    CHECK(s.f->action == "NOSUCH");
    s.pixels(1, 1, {1});
    s.run("F^LINK(\"IM\")");
    s.run("F^START(\"IM\")");
    CHECK(s.v() == "ss");
}

TEST_CASE("difference 10: ONEATTIME: LINK drops every other record (FUN_1005a9e0), nothing is put back") {
    DynScene s("WAVING", {"OBJECT=I2", "I2:TYPE=IMAGE", "OBJECT=I3", "I3:TYPE=IMAGE"});
    s.run("F^LINK(\"IM\")");
    s.run("F^LINK(\"I2\")");
    s.run("F^SETPROPERTY(\"ONEATTIME\",\"TRUE\")");
    s.run("F^LINK(\"I3\")");
    // IM went, I2 stayed, I3 added
    REQUIRE(s.f->filter()->records().size() == 2);
    CHECK(s.f->filter()->records()[1]->gfx == s.scene.getGraphicsObject("I3"));
}
