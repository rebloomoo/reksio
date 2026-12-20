// ric's gfx group (PIKLIB8.dll of RiC-Patched): each ported
// difference under a row with applyRicGfx, and the other games' rows unchanged
#include <doctest.h>

#include <csignal>
#include <cstdio>
#include <cstring>
#include <functional>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_gfx_ric.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "formats/image.h"
#include "gfx/canvas.h"
#include "gfx/surface.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/gfxref.h"
#include "objects/image.h"
#include "objects/sequence.h"
#include "objects/variable.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

namespace {

// the running row with ric's gfx values on top, for as long as it lives
struct RicGfx {
    engine::GameProfile g;
    const engine::GameProfile* was;
    RicGfx() : g(engine::game()) {
        engine::applyRicGfx(g);
        was = engine::swapGame(&g);
    }
    ~RicGfx() { engine::swapGame(was); }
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

void wr16(std::vector<uint8_t>& r, size_t o, uint16_t v) {
    r[o] = (uint8_t)(v & 0xff);
    r[o + 1] = (uint8_t)(v >> 8);
}

// images 10x7 at (2,5), 20x9 at (-3,4), 4x3 at (0,0); events WALK 0,1,2 and B 1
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
    ev("B", {1});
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

TEST_CASE("ric gfx: applyRicGfx sets the group's fields, the other games' rows have none of ric's own") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRicGfx(g);
    CHECK(g.pixelSizeAlways2);
    CHECK(g.blendAlpha16 == engine::gameRiwc.blendAlpha16);
    CHECK(g.blit == engine::gameRiwc.blit);
    CHECK(g.targaLoad == engine::gameRiwc.targaLoad);
    CHECK(g.annLoadExtra == engine::gameRiwc.annLoadExtra);
    CHECK(g.colorConvert == engine::gameRiwc.colorConvert);
    CHECK(g.bkgMode3Single);
    CHECK(g.frameExtra == nullptr);
    CHECK(g.turnFrame == nullptr);
    CHECK(g.animoRotateRZ == nullptr);
    CHECK(g.animoDoneNoClear);
    CHECK(g.bkgMode3Fits);
    for (const engine::GameProfile* o : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc}) {
        CHECK_FALSE(o->animoDoneNoClear);
        CHECK_FALSE(o->animoPlayNoNotifier);
        CHECK_FALSE(o->animoPanBy400);
        CHECK_FALSE(o->animoAnchorCorners);
        CHECK_FALSE(o->cropNoClamp);
        CHECK_FALSE(o->mergeAlphaPlain);
        CHECK_FALSE(o->deCompressNoJpeg);
        CHECK_FALSE(o->bkgMode3Fits);
    }
    // riwc's isPlaying / setOpacity moved to the shared code: riwc and ric set them, rikn / rikwa not
    CHECK(engine::gameRiwc.animoIsPlayingByName);
    CHECK(engine::gameRiwc.animoOpacityNoMod);
    CHECK_FALSE(engine::gameRikn.animoIsPlayingByName);
    CHECK_FALSE(engine::gameRikwa.animoOpacityNoMod);
    // the names ric's animo runner table lacks
    CHECK(engine::animoLacksRic("GETANCHOR"));
    CHECK(engine::animoLacksRic("GETFPS"));
    CHECK_FALSE(engine::animoLacksRic("SETANCHOR"));
    CHECK_FALSE(engine::animoLacksRic("PLAY"));
}

TEST_CASE("ric CMC_Animo_Runner::setPanning 0x100397c0: (v - 400) * 3200 / 400, clamped past 3100") {
    Env e;
    e.run("AN^SETPAN(410)");
    CHECK(e.an->soundPan() == 20);  // rikn / rikwa / riwc: / 1600
    RicGfx r;
    e.run("AN^SETPAN(410)");
    CHECK(e.an->soundPan() == 80);
    e.run("AN^SETPAN(400)");
    CHECK(e.an->soundPan() == 0);
    e.run("AN^SETPAN(787)");
    CHECK(e.an->soundPan() == 3096);
    e.run("AN^SETPAN(788)");
    CHECK(e.an->soundPan() == 10000);
    e.run("AN^SETPAN(13)");
    CHECK(e.an->soundPan() == -3096);
    e.run("AN^SETPAN(12)");
    CHECK(e.an->soundPan() == -10000);
}

TEST_CASE("ric CMC_Animo_Runner::setAnchor 0x10039880: CENTER and the corners, LEFT RIGHT TOP BOTTOM are (0, 0)") {
    Env e;
    e.run("AN^SETANCHOR(\"LEFT\")");
    const int nx = e.an->anchorX, ny = e.an->anchorY;
    CHECK((nx != 0 || ny != 0));
    RicGfx r;
    e.run("AN^SETANCHOR(3,4)");
    for (const char* s : {"LEFT", "RIGHT", "TOP", "BOTTOM"}) {
        e.run(std::string("AN^SETANCHOR(\"") + s + "\")");
        CHECK(e.an->anchorX == 0);
        CHECK(e.an->anchorY == 0);
    }
    e.run("AN^SETANCHOR(\"LEFTUPPER\")");
    CHECK(e.an->anchorX == nx);
    e.run("AN^SETANCHOR(\"CENTER\")");
    CHECK(e.an->anchorY != 0);
}

TEST_CASE("ric CMC_Animo_Runner::play 0x10037e60: no addNotifier, a player LOAD left off the canvas stays unheard") {
    std::shared_ptr<engine::AnnData> t = ann(), u = ann();
    auto setup = [&](Env& x) {
        x.provide("T.ANN", t);
        x.provide("U.ANN", u);
    };
    const std::vector<std::string> props = {"AN:FILENAME=T.ANN", "AN:ONSTARTED={LOG^SET([LOG+\"s\"]);}"};
    {
        Env e(false, props, setup);
        e.run("AN^LOAD(\"U.ANN\")");
        e.clear();
        e.run("AN^PLAY(\"B\")");
        CHECK(e.logged() == "s");  // rikn: PLAY adds the observer
    }
    RicGfx r;
    Env e(false, props, setup);
    e.run("AN^LOAD(\"U.ANN\")");
    e.clear();
    e.run("AN^PLAY(\"B\")");
    CHECK(e.logged() == "");
}

TEST_CASE("ric CMC_Animo_Runner isPlaying / setOpacity: the shared riwc handlers under ric's row") {
    Env e;
    RicGfx r;
    e.run("AN^SETOPACITY(300)");
    CHECK(e.an->opacity == (uint8_t)300);
    e.run("AN^PLAY(\"WALK\")");
    CHECK(e.run("AN^ISPLAYING(\"walk\")").b);
    // an integer is the event's name too: "0" is no event
    CHECK_FALSE(e.run("AN^ISPLAYING(0)").b);
}

#ifndef _WIN32
TEST_CASE("ric CMC_Animo::done 0x10035ba0: a clone's listed player the remove deleted is deleted again (strict)") {
    std::shared_ptr<engine::AnnData> t = ann();
    auto run = [&](bool ric) {
        std::unique_ptr<RicGfx> r;
        if (ric) r = std::make_unique<RicGfx>();
        Env e(false, {"AN:FILENAME=T.ANN"}, [&](Env& x) { x.provide("T.ANN", t); });
        e.an->isClone = true;
        e.an->done();
    };
    CHECK_FALSE(abortsStrict([&] { run(false); }));
    CHECK(abortsStrict([&] { run(true); }));
    // the guard deletes it once
    run(true);
}
#endif

TEST_CASE("ric CGraphicsObject::crop 0x10028d10: the rect as given, no clamp") {
    formats::Bitmap b;
    b.w = 4;
    b.h = 3;
    for (int k = 0; k < 12; k++) b.px.push_back((uint16_t)(100 + k));
    // rikn / riwc: x1 <= w raises it to w
    auto n = objects::gfxCrop(b, gfx::Rect{1, 1, 3, 3});
    CHECK(n.w == 3);
    CHECK(n.h == 2);
    RicGfx r;
    auto c = objects::gfxCrop(b, gfx::Rect{1, 1, 3, 3});
    REQUIRE(c.w == 2);
    REQUIRE(c.h == 2);
    CHECK(c.px == std::vector<uint16_t>{105, 106, 109, 110});
}

TEST_CASE("ric CGraphicsObject::DeCompress 0x1002b7b0: compression 5 stays packed") {
    std::string s(0x28, '\0');
    auto put = [&](int at, uint32_t v) {
        for (int i = 0; i < 4; i++) s[(size_t)at + (size_t)i] = (char)((v >> (8 * i)) & 0xff);
    };
    std::memcpy(&s[0], "PIK", 3);
    put(4, 2);
    put(8, 2);
    put(0xc, 4);
    put(0x10, 8);
    put(0x18, (uint32_t)formats::CompJpeg);
    s += std::string("\x01\x00\x02\x00\x03\x00\x04\x00", 8);
    RicGfx r;
    auto f = formats::loadImg(s);
    REQUIRE(f);
    CHECK(f->compression == formats::CompJpeg);
    REQUIRE(f->bmp.px.size() == 4);
    CHECK(f->bmp.px[0] == 1);
    CHECK(f->bmp.px[3] == 4);
}

TEST_CASE("ric CBackgroundManager::checkScrollMode 0x100c8c80: 3 when the background fits the screen") {
    auto mode = [](int w, int h) {
        gfx::Canvas c;
        gfx::Surface s;
        s.resize(w, h);
        c.setBackgroundSurface(&s, 0, 0);
        return c.scrollMode();
    };
    CHECK(mode(800, 600) == 1);
    CHECK(mode(640, 480) == 0);
    CHECK(mode(1600, 1200) == 3);
    CHECK(mode(1600, 600) == 1);
    RicGfx r;
    CHECK(mode(800, 600) == 3);
    CHECK(mode(640, 480) == 3);
    CHECK(mode(1600, 1200) == 0);
    CHECK(mode(1600, 600) == 1);
    CHECK(mode(800, 1200) == 2);
}

#ifdef BLOOMOO_GAME_DIR
namespace {
const char* kMapa21 = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA21.IMG";      // 20x15 at 0,0, alpha
const char* kKropa = "$DANE\\GAME\\PRZYGODA\\LOTBALONEM\\KROPA.IMG";      // 13x13 at 97,56, alpha
std::shared_ptr<formats::Bitmap> bmpOf(const char* file) {
    auto d = platform::vfs().read(engine::resolveFile(file, ""));
    REQUIRE(d);
    auto img = formats::loadImg(*d);
    REQUIRE(img);
    return std::make_shared<formats::Bitmap>(img->bmp);
}
}

TEST_CASE("ric CGraphicsObject::mergeAlpha 0x1002c2f0: the mask's alpha from its start at the region's width") {
    platform::vfs().mount(BLOOMOO_GAME_DIR);
    RicGfx r;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    scene.setEngine(&eng);
    ctx.cont = &scene;
    std::vector<std::string> lines;
    for (auto [n, f] : {std::pair{"A", kMapa21}, std::pair{"K", kKropa}})
        for (const std::string& l : {std::string("OBJECT=") + n, std::string(n) + ":TYPE=IMAGE",
                                     std::string(n) + ":FILENAME=" + f, std::string(n) + ":VISIBLE=TRUE"})
            lines.push_back(l);
    eng.initObjects(eng.createObjects(&scene, std::make_shared<script::CnvFile>(script::parseCnvLines(lines))));
    auto a = bmpOf(kMapa21);
    auto k = bmpOf(kKropa);
    auto* img = dynamic_cast<objects::Image*>(scene.getObject("A"));
    REQUIRE(img);
    script::runText("A^MERGEALPHA(-2,-3,\"K\")", ctx);
    const auto& al = img->bitmap()->alpha;
    // the region 0..10 x 0..9 (11 wide), the mask read at row * 11 + column: no -px / -py offset
    for (int y = 0; y < 15; y++)
        for (int x = 0; x < 20; x++) {
            bool in = x < 11 && y < 10;
            uint8_t want = in ? k->alpha[(size_t)y * 11 + x] : a->alpha[(size_t)y * 20 + x];
            CHECK(al[(size_t)y * 20 + x] == want);
        }
    // past the size: no early way out, the restore, then an empty region
    script::runText("A^MERGEALPHA(20,0,\"K\")", ctx);
    CHECK(al == a->alpha);
}
#endif
