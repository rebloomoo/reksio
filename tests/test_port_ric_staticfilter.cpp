// port-ric: ric's STATICFILTER (RiC-Patched/PIKLIB8.dll) where it differs from rikn's: the ROTATE kernel 0x1002d3f0,
// the WAVES points 0x1002d9a0 (both riwc's code since the dllports merge: rotateFilterRiwcRic, wavesPoints fsin), the GRAYSCALE kernel 0x10027980, the ROTATE / SCALE settings 0x100a19b0 / 0x100a1ad0,
// removeRecord 0x100a1050 and the frame change 0x100a1380 without the backups test. each case runs the shared filter
// under ric's row and under rikn's
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <functional>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/resources.h"
#include "gfx/surface.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace bloomoo::engine {
formats::Bitmap grayScaleFilterRic(const formats::Bitmap& src, int bpp);
}

namespace {

struct Scope {
    const engine::GameProfile* was;
    explicit Scope(const engine::GameProfile& g) : was(engine::swapGame(&g)) {}
    ~Scope() { engine::swapGame(was); }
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

// image 0: 2x1, image 1: 3x2; event A shows 0, B shows 1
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

struct FilterScene {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Animo* an = nullptr;
    objects::StaticFilter* f = nullptr;
    explicit FilterScene(const std::string& action) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto file = std::make_shared<script::CnvFile>(script::parseCnvLines(
            {"OBJECT=AN", "AN:TYPE=ANIMO", "OBJECT=F", "F:TYPE=STATICFILTER", "F:ACTION=" + action}));
        eng.initObjects(eng.createObjects(&scene, file));
        an = static_cast<objects::Animo*>(scene.getObject("AN"));
        f = static_cast<objects::StaticFilter*>(scene.getObject("F"));
        REQUIRE(an);
        REQUIRE(f);
        auto d = twoImageAnn();
        d->file.images[0].packed.alpha = {255, 0};
        an->attach(d);
        run("AN^SETFRAME(\"A\",0)");
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
};

}  // namespace

TEST_CASE("port-ric ROTATE 0x1002d3f0: one fmul by the folded -3.141582 / 180, fsin / fcos, (y c + h / 2) + x0 s") {
    // a 3x2 image: rikn's and ric's agree on the extent and the pixels at the right angles
    const auto src = bmpOf(3, 2, {1, 2, 3, 4, 5, 6});
    for (double a : {0.0, 90.0, 180.0, -90.0}) {
        const auto n = gfx::rotateFilter(src, a, 0);
        const auto r = gfx::rotateFilterRiwcRic(src, a);
        CHECK(r.bmp.w == n.bmp.w);
        CHECK(r.bmp.h == n.bmp.h);
        CHECK(r.bmp.px == n.bmp.px);
        CHECK(r.moveX == n.moveX);
        CHECK(r.moveY == n.moveY);
    }
    // 90 degrees: the extent of the corners (-1, -1), (2, 1) turned
    const auto r90 = gfx::rotateFilterRiwcRic(src, 90.0);
    CHECK(r90.bmp.w == 2);
    CHECK(r90.bmp.h == 3);
    // SMOOTH has no meaning in ric: the kernel takes none, and ric's settings ignore the key
    {
        Scope s(engine::gameRic);
        FilterScene fs("ROTATE");
        fs.run("F^SETPROPERTY(\"SMOOTH\",\"1\")");
        fs.run("F^SETPROPERTY(\"ANGLE\",\"90\")");
        CHECK(fs.f->smooth == 0);
        CHECK(fs.f->angle == 90.0);
    }
    {
        Scope s(engine::gameRikn);
        FilterScene fs("ROTATE");
        fs.run("F^SETPROPERTY(\"SMOOTH\",\"1\")");
        CHECK(fs.f->smooth == 1);
    }
}

TEST_CASE("port-ric ROTATE: the frame of a linked ANIMO goes through ric's kernel under ric's row") {
    CHECK(engine::gameRic.staticRotate == engine::gameRiwc.staticRotate);
    Scope s(engine::gameRic);
    FilterScene fs("ROTATE");
    fs.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    fs.run("F^SETPROPERTY(\"ANGLE\",\"33\")");
    fs.run("F^LINK(\"AN\")");
    const auto want = gfx::rotateFilterRiwcRic(bmpOf(2, 1, {11, 22}, {255, 0}), 33.0);
    CHECK(fs.an->currentBitmap()->px == want.bmp.px);
    fs.run("F^UNLINK(\"AN\")");
    CHECK(fs.an->currentBitmap()->px == std::vector<uint16_t>{11, 22});
}

TEST_CASE("port-ric SCALE 0x100a1ad0: FACTORX and FACTORY alone, BYCENTER and SMOOTH go to the base settings") {
    Scope s(engine::gameRic);
    FilterScene fs("SCALE");
    fs.run("F^SETPROPERTY(\"FACTORX\",\"2.5\")");
    fs.run("F^SETPROPERTY(\"BYCENTER\",\"true\")");
    fs.run("F^SETPROPERTY(\"SMOOTH\",\"2\")");
    CHECK(fs.f->factorX == 2.5);
    CHECK(!fs.f->byCenter);
    CHECK(fs.f->scaleSmooth == 0);
}

TEST_CASE("port-ric WAVES 0x1002d9a0: the fsin instruction where rikn calls _CIsin") {
    const auto n = gfx::wavesPoints(3, 2, 4, 1.0, 1);
    const auto r = gfx::wavesPoints(3, 2, 4, 1.0, 1, true);
    REQUIRE(r.size() == 6);
    // sin(2) * 4 = 3.63..: both 3; the offset is x
    CHECK(r == n);
    CHECK(r[2].second == 3);
    CHECK(r[0].first == 1);
}

TEST_CASE("port-ric GRAYSCALE 0x10027980: ric's ToGrayScale 0x1002ba30 (red as (p & 0xf700) >> 0xb)") {
    // pixel 0 keeps its colour (the loop stops at index 1); pixel 1 red 0x1f: rikn 31 / 3, ric (0xf800 & 0xf700) >> 0xb
    const auto src = bmpOf(2, 1, {0, 0xf800});
    const auto r = engine::grayScaleFilterRic(src, 16);
    const auto n = gfx::grayScaleFilter(src, 16);
    const uint16_t gr = (uint16_t)(((0xf800 & 0xf700) >> 0xb) / 3);
    const uint16_t gn = (uint16_t)(31 / 3);
    CHECK(r.px[1] == (uint16_t)(gr | gr << 6 | gr << 0xb));
    CHECK(n.px[1] == (uint16_t)(gn | gn << 6 | gn << 0xb));
    CHECK(r.px[0] == 0);
}

TEST_CASE("port-ric removeRecord 0x100a1050 / frame change 0x100a1380: done[] read with no test of the backups") {
    // an ANIMO linked without CANUNDO (CURRENTFRAME on by default): ric reads done[0] of a null array at UNLINK
    CHECK(strictStops([] {
        Scope s(engine::gameRic);
        FilterScene fs("NEGATIVE");
        fs.run("F^LINK(\"AN\")");
        fs.run("F^UNLINK(\"AN\")");
    }));
    // rikn's 0x1008d0e0 tests e +8 first
    CHECK(!strictStops([] {
        Scope s(engine::gameRikn);
        FilterScene fs("NEGATIVE");
        fs.run("F^LINK(\"AN\")");
        fs.run("F^UNLINK(\"AN\")");
    }));
    // with CANUNDO first, as Barandalf.cnv's __INIT__ has it, ric goes through
    CHECK(!strictStops([] {
        Scope s(engine::gameRic);
        FilterScene fs("ROTATE");
        fs.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
        fs.run("F^SETPROPERTY(\"CURRENTFRAME\",\"TRUE\")");
        fs.run("F^SETPROPERTY(\"ANGLE\",\"10\")");
        fs.run("F^LINK(\"AN\")");
        fs.run("AN^SETFRAME(\"B\",0)");
        fs.run("F^UNLINK(\"AN\")");
    }));
}
