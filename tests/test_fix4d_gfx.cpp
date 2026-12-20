// fix batch 4 (graphics): IMAGE, ANIMO and CGraphicsObject against the second dll read
#include <doctest.h>

#include <csignal>
#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/resources.h"
#include "formats/ann.h"
#include "gfx/canvas.h"
#include "gfx/surface.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/gfxref.h"
#include "objects/image.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {
bool abortsStrict(const std::function<void()>& fn) {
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

struct GameScope {
    explicit GameScope(const char* g) { REQUIRE(engine::setGame(g)); }
    ~GameScope() { engine::setGame("rikn"); }
};

std::shared_ptr<formats::Bitmap> bitmap(int w, int h, uint16_t px, bool alpha) {
    auto b = std::make_shared<formats::Bitmap>();
    b->w = w;
    b->h = h;
    b->px.assign((size_t)w * h, px);
    if (alpha) b->alpha.assign((size_t)w * h, 0);
    return b;
}

// an ann of one event with `frames` frames, each its own 2 x 2 image
std::shared_ptr<engine::AnnData> ann(const std::vector<std::string>& events, int frames, const char* magic = "NVP") {
    auto d = std::make_shared<engine::AnnData>();
    d->file.header.assign(0x2c, 0);
    for (int i = 0; i < 3; i++) d->file.header[i] = (uint8_t)magic[i];
    d->file.headerFlags = 0x12345678;
    for (int i = 0; i < frames; i++) {
        formats::AnnImage im;
        im.w = 2;
        im.h = 2;
        d->file.images.push_back(im);
    }
    for (auto& n : events) {
        formats::AnnEvent ev;
        ev.name = n;
        ev.raw.assign(0x43, 0);
        ev.raw[0x20] = (uint8_t)frames;
        ev.raw[0x36] = 0xff;
        for (int f = 0; f < frames; f++) {
            ev.imageIndex.push_back(f);
            ev.frames.push_back(formats::AnnFrameRef{});
        }
        d->file.events.push_back(ev);
    }
    return d;
}

struct AnimoEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    objects::Animo* an = nullptr;
    script::Ctx ctx;
    explicit AnimoEnv(std::shared_ptr<engine::AnnData> d) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto a = std::make_unique<objects::Animo>(&scene, nullptr);
        a->setName("AN");
        an = static_cast<objects::Animo*>(scene.adopt(std::move(a)));
        an->attach(d);
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
};
}  // namespace

TEST_CASE("fix4d: an IMAGE through the setPosition slot loses its anchor, Move adds without it") {
    // CGraphicsObject::setPosition riwc 0x10030830 -> SetPosition 0x1002e520 (N 0x100bb770 -> 0x100b93d0):
    // +0x7c = x - +0x84, +0x80 = y - +0x88; Move riwc 0x1002e570 adds to +0x7c / +0x80
    objects::Container scene{nullptr, "S", objects::TScene};
    objects::Image im(&scene, nullptr);
    im.setBitmapRef(bitmap(4, 4, 1, false), true);
    im.anchorX = 3;
    im.anchorY = 4;
    objects::gfxSetPosition(&im, 10, 20);
    CHECK(im.x == 7);
    CHECK(im.y == 16);
    // CCanvas::draw N 0x100b0be0 puts the old place back through the same slot from GetPosition (+0x7c as stored)
    int ox, oy;
    objects::gfxPosition(&im, ox, oy);
    objects::gfxSetPosition(&im, ox, oy);
    CHECK(im.x == 4);
    CHECK(im.y == 12);
    objects::gfxMove(&im, 1, 2);
    CHECK(im.x == 5);
    CHECK(im.y == 14);
}

TEST_CASE("fix4d: removeObject takes the first queue entry only, an emptied queue drops the +0x30 copy") {
    // CGraphicsObject::removeObject riwc 0x100316d0 (N 0x100bc850, W 0x100bccd0, ric 0x1002cd40),
    // CValidationQuene::remove riwc 0x100d2b40
    objects::Container scene{nullptr, "S", objects::TScene};
    objects::Image t(&scene, nullptr);
    t.setBitmapRef(bitmap(2, 2, 5, false), true);
    objects::Image a(&scene, nullptr);
    t.addObject(&a);
    t.addObject(&a);
    REQUIRE(t.queue.size() == 2);
    t.removeObject(&a);
    CHECK(t.queue.size() == 1);
    // the copy is still there: a draw puts the pixels back to it
    t.writableBitmap()->px[0] = 9;
    gfx::Surface s;
    s.resize(2, 2);
    t.draw(s);
    CHECK(t.bitmap()->px[0] == 5);
    t.removeObject(&a);
    CHECK(t.queue.empty());
    // the copy went with the queue: the composited pixels stay
    t.writableBitmap()->px[0] = 9;
    t.draw(s);
    CHECK(t.bitmap()->px[0] == 9);
    // a later DRAWONTO backs up the pixels as they are now
    t.addObject(&a);
    t.writableBitmap()->px[0] = 11;
    t.draw(s);
    CHECK(t.bitmap()->px[0] == 9);
    // no queue: nothing
    objects::Image u(&scene, nullptr);
    u.removeObject(&a);
    CHECK(u.queue.empty());
}

TEST_CASE("fix4d: a twice queued IMAGE going away leaves one entry in the dll: dropped here, strict stops") {
    // onDestroy 0x100017da once per observer -> removeObject (N 0x100bc850); the other entry points at freed memory
    objects::Container scene{nullptr, "S", objects::TScene};
    objects::Image t(&scene, nullptr);
    t.setBitmapRef(bitmap(2, 2, 5, false), true);
    {
        objects::Image a(&scene, nullptr);
        t.addObject(&a);
    }
    CHECK(t.queue.empty());
    {
        auto a = std::make_unique<objects::Image>(&scene, nullptr);
        t.addObject(a.get());
        t.addObject(a.get());
        a.reset();
        CHECK(t.queue.empty());
    }
    CHECK(abortsStrict([&] {
        objects::Image a(&scene, nullptr);
        t.addObject(&a);
        t.addObject(&a);
    }));
}

TEST_CASE("fix4d: an IMAGE clone shares the original's pixels and alpha, anchor and flips start at 0") {
    // CImage::clone riwc 0x10034030 -> CImage(CImage&) 0x10033fa0 -> CGraphicsObject(window, object) 0x1002d0a0
    // (N 0x100c1640 / 0x100bd5a0, W 0x100bd9d0, ric 0x1002f2f0 / 0x10028850, riu 0x10028550 / 0x10023bf0)
    objects::Container scene{nullptr, "S", objects::TScene};
    objects::Image im(&scene, nullptr);
    auto cache = bitmap(3, 2, 7, true);
    im.setBitmapRef(cache, false);
    im.anchorX = 2;
    im.anchorY = 1;
    im.flippedH = true;
    im.flippedV = true;
    im.x = 40;
    im.y = 50;
    auto o = im.cloneObject();
    auto* c = dynamic_cast<objects::Image*>(o.get());
    REQUIRE(c);
    CHECK(c->anchorX == 0);
    CHECK(c->anchorY == 0);
    CHECK_FALSE(c->flippedH);
    CHECK_FALSE(c->flippedV);
    CHECK(c->x == 40);
    CHECK(c->y == 50);
    REQUIRE(c->bitmap() == im.bitmap());
    // the cache's picture is not written
    CHECK(im.bitmap() != cache.get());
    c->writableBitmap()->px[1] = 0x1234;
    c->writableBitmap()->alpha[2] = 0x80;
    CHECK(im.bitmap()->px[1] == 0x1234);
    CHECK(im.bitmap()->alpha[2] == 0x80);
    im.writableBitmap()->px[0] = 0x4321;
    CHECK(c->bitmap()->px[0] == 0x4321);
    CHECK(cache->px[0] == 7);
    CHECK(cache->px[1] == 7);
    // SETPOSITION on the clone: no anchor taken off
    c->setPosition(5, 6);
    CHECK(c->x == 5);
    CHECK(c->y == 6);
}

TEST_CASE("fix4d: CAnimo::Load3 ORs 0x200000 into the flags for NV+ and NVP, not NVI") {
    // riwc 0x1000a980 (0x1000b1dd OR [+0x208]), N 0x100a9e80, W 0x100aa650, ric 0x1000a9d0, riu 0x100089d0,
    // risp 0x10009650
    AnimoEnv p(ann({"A"}, 1, "NVP"));
    CHECK(p.an->GetAnimoFlags() == ((0x12345678u & 0xffff00u) | 0x200000u));
    AnimoEnv q(ann({"A"}, 1, "NV+"));
    CHECK(q.an->GetAnimoFlags() == ((0x12345678u & 0xffff00u) | 0x200000u));
    AnimoEnv i(ann({"A"}, 1, "NVI"));
    CHECK(i.an->GetAnimoFlags() == (0x12345678u & 0xffff00u));
}

TEST_CASE("fix4d: SetEventFrame by name: an unnamed frame is \"Frame <i>\", an empty name \"Default\"") {
    // CAnimo::GetName N 0x100aaeb0 (W 0x100ab680, riwc 0x1000bb80, ric 0x1000bc10, riu 0x1000a1b0, risp
    // 0x1000a4c0), from SetEventFrame(int, CXString)
    auto d = ann({"A"}, 4);
    auto& fr = d->file.events[0].frames;
    fr[1].namePtr = 1;  // a name pointer with an empty name
    fr[3].namePtr = 1;
    fr[3].name = "Named";
    AnimoEnv e(d);
    CHECK(e.an->setEventFrame(0, "DEFAULT") == 1);
    CHECK(e.an->setEventFrame(0, "frame 2") == 2);
    CHECK(e.an->setEventFrame(0, "FRAME 0") == 0);
    CHECK(e.an->setEventFrame(0, "Frame 1") == -1);
    CHECK(e.an->setEventFrame(0, "named") == 3);
    CHECK(e.an->setEventFrame(0, "Frame 3") == -1);
}

TEST_CASE("fix4d: riu getFrameNo(CXString) takes the first event of the name, ignoring case") {
    // CAnimo::getFrameNo(CXString) riu 0x1000ab30 (0x1000abd9 CMP AL,1 / JZ 0x1000abfa), as N 0x100ab3d0
    GameScope g("riu");
    AnimoEnv e(ann({"X", "run", "RUN"}, 3));
    e.run("AN^SETFRAME(\"RUN\", 2)");
    CHECK(e.an->ev == 1);
    CHECK(e.an->eventNo("Run") == 1);
}

TEST_CASE("fix4d: risp getGraphicsAt reads an IMAGE's alpha as GetPixel indexes: the right and bottom edges") {
    // CRefreshScreen::getGraphicsAt 0x1004d640, GetPixel(-1, ClientCoords) 0x10020cc0, ClientCoords 0x10020a00
    GameScope g("risp");
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    scene.setEngine(&eng);
    objects::Image im(&scene, nullptr);
    auto b = bitmap(2, 2, 1, true);
    b->alpha = {0, 0, 0xff, 0};
    im.setBitmapRef(b, true);
    im.x = 10;
    im.y = 20;
    eng.canvas().put(&im, 0);
    // inside: the plane's byte
    CHECK(gfx::graphicsAtRisp(eng.canvas(), 10, 20, -1, -1) == nullptr);
    CHECK(gfx::graphicsAtRisp(eng.canvas(), 10, 21, -1, -1) == &im);
    // right edge of row 0 (x == w): i = 2, the next row's first byte
    CHECK(gfx::graphicsAtRisp(eng.canvas(), 12, 20, -1, -1) == &im);
    CHECK(im.alphaAt(12, 20) == 0);
    // bottom edge, x > 0: i = 5 above the size 4, 0xff
    CHECK(gfx::graphicsAtRisp(eng.canvas(), 11, 22, -1, -1) == &im);
    // i == the size: one past the plane
    CHECK(gfx::graphicsAtRisp(eng.canvas(), 10, 22, -1, -1) == nullptr);
    CHECK(abortsStrict([&] { (void)gfx::graphicsAtRisp(eng.canvas(), 10, 22, -1, -1); }));
    eng.canvas().remove(&im);
}

TEST_CASE("fix4d: ISNEAR of an IMAGE without pixels runs isNear: 0 / 0 is true where isNearNanTrue") {
    // riu CMC_Image_Runner::isNear 0x10054a70 -> CGraphicsObject::isNear 0x100249e0 (no pixel test; ric 0x100744d0)
    auto run = [](const char* game) {
        GameScope g(game);
        engine::ManualClock clk;
        engine::Engine eng{&clk};
        objects::Container scene{nullptr, "S", objects::TScene};
        scene.setEngine(&eng);
        script::Ctx ctx;
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(
            {"OBJECT=K", "K:TYPE=IMAGE", "K:FILENAME=", "K:VISIBLE=TRUE", "K:TOCANVAS=FALSE", "K:PRIORITY=0"}));
        eng.initObjects(eng.createObjects(&scene, f));
        auto* k = dynamic_cast<objects::Image*>(scene.getObject("K"));
        REQUIRE(k);
        REQUIRE(k->bitmap() == nullptr);
        return script::runText("K^ISNEAR(0, 0, 10, 10, 50)", ctx).b;
    };
    CHECK(run("riu"));
    CHECK(run("riwc"));
    CHECK_FALSE(run("rikn"));
}
