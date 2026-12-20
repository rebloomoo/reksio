// risp's animo group: PIKLib61.dll's image formats, compression,
// animo and graphics object code, with the other games' rows unchanged
#include <doctest.h>

#include <csignal>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_animo_riu_risp.h"
#include "engine/game_animo_risp.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "formats/compression.h"
#include "formats/image.h"
#include "gfx/canvas.h"
#include "gfx/surface.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/sequence.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {

struct Risp {
    engine::GameProfile g = engine::gameRikn;
    const engine::GameProfile* old;
    Risp() {
        engine::applyRispAnimo(g);
        old = engine::swapGame(&g);
    }
    ~Risp() { engine::swapGame(old); }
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

// images 10x7 at (2,5), 20x9 at (-3,4), 4x3 at (0,0); events WALK 0,1,2 and B_REVERSE 1, then a second WALK 2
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
    ev("WALK", {2});
    return d;
}

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Variable* log;
    objects::Animo* an;
    explicit Env(std::vector<std::string> extra = {}, bool withData = true) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", script::VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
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
};

void put32(std::string& s, size_t at, int32_t v) { std::memcpy(&s[at], &v, 4); }

// a PIK header: w, h, depth, +0x10, +0x14, the compression, the alpha size, x, y
std::string pik(int w, int h, int bpp, int comp, int alpha) {
    std::string s(0x28, '\0');
    std::memcpy(&s[0], "PIK", 4);
    put32(s, 4, w);
    put32(s, 8, h);
    put32(s, 0xc, bpp);
    put32(s, 0x10, w * h * 2);
    put32(s, 0x18, comp);
    put32(s, 0x1c, alpha);
    put32(s, 0x20, 5);
    put32(s, 0x24, 7);
    return s;
}

}

TEST_CASE("risp CBackgroundManager::Redraw 0x1004c310: no background skips the blits, no strict fault") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRispAnimo(g);
    CHECK(g.bkgRedrawNullSkip);
    CHECK_FALSE(engine::riuRow().bkgRedrawNullSkip);
#ifndef _WIN32
    CHECK_FALSE(abortsStrict([] {
        Risp risp;
        gfx::Canvas cv;
        cv.width = 4;
        cv.height = 2;
        gfx::Surface s;
        s.w = 4;
        s.h = 2;
        s.px.assign(8, 0x1234);
        cv.drawBackground(s);
    }));
#endif
}

TEST_CASE("risp imgPikRaw: set by applyRispAnimo only") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRispAnimo(g);
    CHECK(g.imgPikRaw);
    CHECK(engine::rispRow().imgPikRaw);
    CHECK_FALSE(engine::gameRikn.imgPikRaw);
    CHECK_FALSE(engine::gameRikwa.imgPikRaw);
    CHECK_FALSE(engine::gameRiwc.imgPikRaw);
    CHECK_FALSE(engine::ricRow().imgPikRaw);
    CHECK_FALSE(engine::riuRow().imgPikRaw);
}

TEST_CASE("risp CImage::Load(CFile*) 0x100239f0: compression 4 in the header, raw pixels and alpha (17ciemnosc/maska)") {
    Risp risp;
    std::string f = pik(2, 2, 16, 4, 4);
    const uint16_t px[4] = {0x1111, 0x2222, 0x3333, 0x4444};
    f.append((const char*)px, 8);
    f.append("\x01\x00\xff\x02", 4);
    auto img = formats::loadImg(f);
    REQUIRE(img);
    CHECK(img->compression == 0);
    CHECK(img->packed.compression == 0);
    CHECK(img->x == 5);
    CHECK(img->y == 7);
    REQUIRE(img->bmp.px.size() == 4);
    CHECK(img->bmp.px[0] == 0x1111);
    CHECK(img->bmp.px[3] == 0x4444);
    REQUIRE(img->bmp.alpha.size() == 4);
    CHECK(img->bmp.alpha[0] == 1);
    CHECK(img->bmp.alpha[2] == 0xff);
}

TEST_CASE("risp CImage::Load(CFile*) 0x100239f0: the data size read, no lzo for a shorter file, the alpha after it") {
    Risp risp;
    // 3 pixels' bytes of a 2x2 picture with a 2 byte alpha: the data read takes 8 bytes (the alpha's 2 among them),
    // then the alpha read finds the end of the file
    std::string f = pik(2, 2, 16, 0, 2);
    const uint16_t px[3] = {0x1111, 0x2222, 0x3333};
    f.append((const char*)px, 6);
    f.append("\x09\x08", 2);
    auto img = formats::loadImg(f);
    REQUIRE(img);
    CHECK(img->compression == 0);
    REQUIRE(img->bmp.px.size() == 4);
    CHECK(img->bmp.px[2] == 0x3333);
    CHECK(img->bmp.px[3] == 0x0809);
    REQUIRE(img->bmp.alpha.size() >= 2);
    CHECK(img->bmp.alpha[0] == 0);
    CHECK(img->bmp.alpha[1] == 0);
}

TEST_CASE("rikn's PIK load is unchanged: a size other than the data size is lzo, compression 4 stays") {
    std::string f = pik(2, 2, 16, 4, 0);
    const uint16_t px[4] = {1, 2, 3, 4};
    f.append((const char*)px, 8);
    auto img = formats::loadImg(f);
    REQUIRE(img);
    CHECK(img->compression == 4);
}

TEST_CASE("risp CRLECompression::Compress 0x100147c0: the last byte after a full literal goes out as a literal of 2") {
    std::vector<uint8_t> in;
    for (int i = 0; i < 128; i++) in.push_back((uint8_t)i);
    std::vector<uint8_t> r = formats::rleCompressRisp(in, 128);
    REQUIRE(r.size() == 1 + 127 + 3);
    CHECK(r[0] == 127);
    CHECK(r[128] == 2);
    CHECK(r[129] == 127);
    CHECK(r[130] == 0);  // the byte past the buffer
    // __compresschar (the twins') runs 1 there
    std::vector<uint8_t> n = formats::rleCompress8(in, 128);
    REQUIRE(n.size() == 1 + 127 + 2);
    CHECK(n[128] == 1);
    // a run of 5, then two bytes: the same records in both
    std::vector<uint8_t> b = {7, 7, 7, 7, 7, 1, 2};
    std::vector<uint8_t> want = {0x85, 7, 2, 1, 2};
    CHECK(formats::rleCompressRisp(b, 7) == want);
    CHECK(formats::rleCompress8(b, 7) == want);
    // Decompress 0x10014f60 is __decompresschar's loop
    std::vector<uint8_t> d = formats::rleDecompress8(want.data(), want.size(), 7);
    CHECK(d == b);
}

TEST_CASE("risp CRLECompression::Compress2 0x10014d60: 16 bit units, the last unit after a full literal as 2 units") {
    std::vector<uint8_t> in;
    for (int i = 0; i < 128; i++) {
        in.push_back((uint8_t)i);
        in.push_back(0x10);
    }
    std::vector<uint8_t> r = formats::rleCompress2Risp(in, 256);
    REQUIRE(r.size() == 1 + 254 + 1 + 4);
    CHECK(r[0] == 127);
    CHECK(r[255] == 2);
    CHECK(r[256] == 127);
    CHECK(r[257] == 0x10);
    CHECK(r[258] == 0);
    CHECK(r[259] == 0);
}

TEST_CASE("risp animo runner: applyRispAnimo takes risp's runner, animoLacksRisp has run 0x100266e0's names") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRispAnimo(g);
    engine::GameProfile u = engine::gameRikn;
    engine::applyRiuAnimo(u);
    CHECK(g.animoRunner != nullptr);
    CHECK(g.animoRunner != u.animoRunner);
    CHECK(engine::animoLacksRisp("SETOPACITY"));
    CHECK(engine::animoLacksRisp("EXIT"));
    CHECK(engine::animoLacksRisp("ADDBEHAVIOUR"));
    CHECK(engine::animoLacksRisp("GETNOFINEVENT"));
    CHECK_FALSE(engine::animoLacksRisp("ISPAUSED"));
    CHECK_FALSE(engine::animoLacksRisp("INVALIDATE"));
    CHECK_FALSE(engine::animoLacksRisp("PLAY"));
}

TEST_CASE("risp CMC_Animo_Runner::run 0x100266e0 STOP: stop(1) whatever the argument") {
    Env e({"AN:ONFINISHED={LOG^SET([LOG+\"f\"]);}"});
    Risp r;
    e.run("AN^PLAY(\"WALK\")");
    e.clear();
    e.run("AN^STOP(FALSE)");
    CHECK_FALSE(e.run("AN^ISPLAYING()").b);
    CHECK(e.logged() == "f");
}

TEST_CASE("risp CMC_Animo_Runner::run 0x100266e0: an event name is the first event of that name, 0 when none") {
    Env e;
    Risp r;
    // getFrameNo(CXString) 0x1000adb0: WALK is event 0, not the second WALK (riu takes the last)
    e.run("AN^SETFRAME(\"WALK\", 0)");
    CHECK(e.an->ev == 0);
    CHECK(e.an->image == 0);
    e.run("AN^SETFRAME(\"B_REVERSE\", 0)");
    CHECK(e.an->ev == 1);
    CHECK(e.i("AN^GETFRAMENO(\"WALK\", -3)") == 2);
    // no such name: event 0 (rikn's GetEventNo gives -1, the current event)
    e.run("AN^SETFRAME(\"NONE\", 1)");
    CHECK(e.an->ev == 0);
    CHECK(e.an->frame == 1);
    CHECK(e.run("AN^GETFRAMENAME(\"NONE\", 0)").s == "");
}

TEST_CASE("risp CMC_Animo_Runner::run 0x100266e0 ISPAUSED: a name risp's runner has") {
    Env e;
    Risp r;
    CHECK(e.run("AN^ISPAUSED()").type == script::VType::Bool);
    CHECK_FALSE(e.run("AN^ISPAUSED()").b);
}

TEST_CASE("risp CMC_Animo 0x100256e0: no ASBUTTON, no ONFIRSTFRAME, no FPS property") {
    Risp r;
    Env e({"AN:ASBUTTON=TRUE", "AN:ONFIRSTFRAME=TRUE", "AN:FPS=3"});
    CHECK_FALSE(e.an->asButton);
    CHECK_FALSE(e.an->onFirstFrame);
}

TEST_CASE("risp CMC_Animo::onPlayableTick 0x10025ee0: a named frame raises ONFRAMECHANGEDFRAME^<its name>") {
    auto d = ann();
    d->file.events[0].frames[1].namePtr = 1;
    d->file.events[0].frames[1].name = "w1";
    Env e({"AN:ONFRAMECHANGED^W1={LOG^SET([LOG+\"n\"]);}", "AN:ONFRAMECHANGEDFRAME^W1={LOG^SET([LOG+\"F\"]);}",
           "AN:ONFRAMECHANGED^WALK={LOG^SET([LOG+\"w\"]);}", "AN:ONFRAMECHANGED={LOG^SET([LOG+\"c\"]);}"}, false);
    e.an->attach(d);
    Risp r;
    e.clear();
    e.run("AN^SETFRAME(0, 0)");
    e.clear();
    e.run("AN^SETFRAME(0, 1)");
    CHECK(e.logged() == "F");
    // an unnamed frame: FRAME^<frame> has no handler, then ^WALK
    e.clear();
    e.run("AN^SETFRAME(0, 2)");
    CHECK(e.logged() == "w");
}

#ifndef _WIN32
TEST_CASE("risp CMC_Animo_Runner::run 0x100266e0 GETALPHA: no box test, no alpha plane is a read past it") {
    Env e;
    Risp r;
    e.run("AN^SETFRAME(0, 0)");
    CHECK(e.i("AN^GETALPHA(0, 0)") == 0);
    CHECK(abortsStrict([&] { e.run("AN^GETALPHA(0, 0)"); }));
}
#endif

TEST_CASE("risp CMC_Animo: no CMouseListener, an ONCLICK handler does not register the animo") {
    {
        Env e({"AN:ONCLICK={LOG^SET(\"c\");}"});
        CHECK(e.an->listening);
    }
    Risp r;
    Env e({"AN:ONCLICK={LOG^SET(\"c\");}"});
    CHECK_FALSE(e.an->listening);
}

TEST_CASE("risp CAnimo::PlaySoundFX 0x10006970: a ';' frame sound draws rand() on every play, a plain one does not") {
    auto d = ann();
    d->file.events[0].frames[1].soundPtr = 1;
    d->file.events[0].frames[1].sound = "A.WAV;B.WAV";
    d->file.events[0].frames[2].soundPtr = 1;
    d->file.events[0].frames[2].sound = "C.WAV";
    Env e({}, false);
    e.an->attach(d);
    Risp r;
    e.run("AN^PLAY(\"WALK\")");
    const uint64_t before = objects::crtDraws();
    e.an->setEventFrame(0, 1);
    CHECK(objects::crtDraws() == before + 1);
    const engine::SoundPlayer* first = e.an->soundSlot();
    CHECK(first != nullptr);
    e.an->setEventFrame(0, 2);
    CHECK(objects::crtDraws() == before + 1);
    e.an->setEventFrame(0, 1);
    CHECK(objects::crtDraws() == before + 2);
}

TEST_CASE("risp CGraphicsObject::GetPixel(_channel, CXPoint) 0x10020cc0: past the alpha plane the channel's byte") {
    auto d = ann();
    auto& pk = d->file.images[2].packed;
    pk.w = 4;
    pk.h = 3;
    pk.bpp = 16;
    pk.data.assign(24, 0);
    pk.alpha.assign(12, 0x40);
    d->file.images[2].extra[3] = 12;
    Env e({}, false);
    e.an->attach(d);
    if (!e.an->frameBitmap(2) || !e.an->frameBitmap(2)->hasAlpha()) return;
    CHECK(e.an->frameAlpha(2, 1, 1) == 0x40);
    CHECK(e.an->frameAlpha(2, 1, 9) == 0);
    Risp r;
    CHECK(e.an->frameAlpha(2, 1, 1) == 0x40);
    CHECK(e.an->frameAlpha(2, 1, 9) == 0xff);
}

TEST_CASE("risp CAnimo::Set(int) 0x1000a600: ONFRAMECHANGED's handler sees the new frame's size") {
    for (bool risp : {false, true}) {
        Env e({"AN:ONFRAMECHANGED={LOG^SET(AN^GETWIDTH());}"});
        engine::GameProfile g = engine::gameRikn;
        if (risp) engine::applyRispAnimo(g);
        else engine::applyRiuAnimo(g);
        const engine::GameProfile* was = engine::swapGame(&g);
        e.run("AN^SETFRAME(0, 0)");
        e.clear();
        e.run("AN^SETFRAME(0, 1)");
        CHECK(e.logged() == (risp ? "20" : "10"));
        engine::swapGame(was);
    }
}

TEST_CASE("risp CAnimo::Next 0x10007360: a 0x100000 loop past its end with 0x800000 and no next event stops, as riu") {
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
    ev.raw[0x28] = 1;     // loop end
    ev.raw[0x34] = 0x10;  // flags 0x100000
    ev.raw[0x36] = 0xff;
    ev.imageIndex = {0, 1};
    ev.frames.resize(2);
    d->file.events.push_back(ev);
    for (bool risp : {false, true}) {
        Env e({"AN:ONFINISHED={LOG^SET([LOG+\"f\"]);}"}, false);
        e.an->attach(d);
        std::unique_ptr<Risp> r;
        if (risp) r = std::make_unique<Risp>();
        e.an->flags |= 0x800000;
        e.run("AN^PLAY(\"LOOP\")");
        e.an->next();
        REQUIRE(e.an->frame == 1);
        e.clear();
        e.an->next();
        CHECK(e.logged() == "f");
        CHECK(e.an->ev == 0);
    }
}

// risp-animo2

namespace {
struct Box : gfx::Drawable {
    gfx::Rect r;
    bool vis = true;
    uint8_t a = 0xff;
    bool alpha = false;
    Box(gfx::Rect rr, bool v = true) : r(rr), vis(v) {}
    bool isVisible() const override { return vis; }
    void setVisible(bool v) override { vis = v; }
    gfx::Rect boundingBox() const override { return r; }
    void draw(gfx::Surface&) override {}
    void drawAt(gfx::Surface&, int, int) override {}
    bool hasAlpha() const override { return alpha; }
    uint8_t alphaAt(int, int) const override { return a; }
};
}

TEST_CASE("risp CGraphicsObject::Redraw 0x100210a0: __copy_blend16 0x1001ef80 is empty, other kernels as riu") {
    formats::Bitmap b;
    b.w = 2;
    b.h = 1;
    b.px = {0xffff, 0xffff};
    for (bool risp : {false, true}) {
        engine::GameProfile g = engine::gameRikn;
        if (risp) engine::applyRispAnimo(g);
        else engine::applyRiuAnimo(g);
        const engine::GameProfile* was = engine::swapGame(&g);
        gfx::Surface s;
        s.resize(4, 1);
        gfx::blit(s, b, 0, 0, 0x80, nullptr);
        CHECK((s.px[0] != 0) == !risp);
        gfx::blit(s, b, 2, 0, 0xff, nullptr);
        CHECK(s.px[2] == 0xffff);
        formats::Bitmap ba = b;
        ba.alpha = {0xff, 0xff};
        gfx::Surface s2;
        s2.resize(2, 1);
        gfx::blit(s2, ba, 0, 0, 0x80, nullptr);
        CHECK(s2.px[0] != 0);
        engine::swapGame(was);
    }
}

TEST_CASE("risp CRefreshScreen::getGraphicsAt 0x1004d640: hidden objects count, the alpha always, edges inclusive") {
    gfx::Canvas cv;
    Box lo({0, 0, 10, 10}), hid({0, 0, 10, 10}, false), al({0, 0, 10, 10});
    al.alpha = true;
    al.a = 0;
    cv.put(&lo, 1);
    cv.put(&hid, 2);
    cv.put(&al, 3);
    // riu / rikn: only visible, the alpha 0 one skipped unless ignoreAlpha
    CHECK(cv.graphicsAt(5, 5, true, -1, -1, false) == &lo);
    CHECK(cv.graphicsAt(5, 5, false, -1, -1, true) == &al);
    CHECK(cv.graphicsAt(10, 10, false, -1, -1, true) == nullptr);
    Risp r;
    CHECK(cv.graphicsAt(5, 5, true, -1, -1, true) == &hid);
    CHECK(cv.graphicsAt(10, 10, true, -1, -1, true) == &hid);
    al.a = 1;
    CHECK(cv.graphicsAt(5, 5, true, -1, -1, true) == &al);
    // min / max both at the one priority every entry has: no entry is refused
    gfx::Canvas one;
    one.put(&lo, 4);
    CHECK(one.graphicsAt(5, 5, false, 4, 9, false) == &lo);
#ifndef _WIN32
    CHECK(!abortsStrict([&] { (void)one.graphicsAt(5, 5, false, 4, 9, false); }));
#endif
}

TEST_CASE("risp CAnimo6::Redraw 0x1000b120 keeps no drawn frame: the alpha is the current frame's") {
    auto d = ann();
    for (int k : {0, 1}) {
        auto& im = d->file.images[k];
        im.packed.w = im.w;
        im.packed.h = im.h;
        im.packed.bpp = 16;
        im.packed.data.assign((size_t)im.w * im.h * 2, 0);
        im.packed.alpha.assign((size_t)im.w * im.h, k == 0 ? 0x11 : 0x22);
        im.extra[3] = im.w * im.h;
    }
    Env e({}, false);
    e.an->attach(d);
    if (!e.an->frameBitmap(0) || !e.an->frameBitmap(0)->hasAlpha()) return;
    e.an->setEventFrame(0, 0);
    gfx::Surface s;
    s.resize(800, 600);
    e.an->draw(s);
    e.an->setEventFrame(0, 1);
    // frame 1 at (-3, 4), 20 x 9: a point inside it
    const int x = e.an->boundingBox().x0 + 1, y = e.an->boundingBox().y0 + 1;
    {
        engine::GameProfile g = engine::gameRikn;
        engine::applyRiuAnimo(g);
        const engine::GameProfile* was = engine::swapGame(&g);
        CHECK(e.an->alphaAt(x, y) != 0x22);
        engine::swapGame(was);
    }
    Risp r;
    CHECK(e.an->alphaAt(x, y) == 0x22);
}

TEST_CASE("risp CGraphicsObject::mergeAlpha 0x10022350: no clamp, a column outside lands in the row beside it") {
    auto d = ann();
    auto& im = d->file.images[2];
    im.packed.w = 4;
    im.packed.h = 3;
    im.packed.bpp = 16;
    im.packed.data.assign(24, 0);
    im.packed.alpha.assign(12, 0x40);
    im.extra[3] = 12;
    Env e({}, false);
    e.an->attach(d);
    e.an->setEventFrame(2, 0);
    if (!e.an->gfxAlpha()) return;
    Box self({0, 0, 6, 4});
    std::vector<uint8_t> a(24, 0);
    auto alpha = [&](size_t& n) {
        n = a.size();
        return a.data();
    };
    {
        Risp r;
        objects::mergeAlpha(&self, 6, 4, alpha, -1, 1, e.an);
        CHECK(a[5] == 0x40);  // row 0's last column: (1 + 0) * 6 - 1
        CHECK(a[8] == 0x40);
        CHECK(a[9] == 0);
        CHECK(a[17] == 0x40);  // the mask's third row: 3 * 6 - 1
        // the next merge puts the saved rows back first
        objects::mergeAlpha(&self, 6, 4, alpha, 2, 0, e.an);
        CHECK(a[5] == 0x40);
        CHECK(a[6] == 0);
        CHECK(a[17] == 0x40);
        CHECK(a[11] == 0x40);
        CHECK(a[1] == 0);
    }
    // riu: the region cut to the object, a column outside not written
    std::fill(a.begin(), a.end(), 0);
    engine::GameProfile g = engine::gameRikn;
    engine::applyRiuAnimo(g);
    const engine::GameProfile* was = engine::swapGame(&g);
    objects::mergeAlpha(&self, 6, 4, alpha, -1, 1, e.an);
    CHECK(a[5] == 0);
    CHECK(a[6] == 0x40);
    engine::swapGame(was);
}

TEST_CASE("risp CMC_Animo::getBehavioursList 0x10025c00: ten names, no mouse signals") {
    Env e;
    CHECK(e.an->signalNames().size() == 14);
    Risp r;
    auto n = e.an->signalNames();
    REQUIRE(n.size() == 10);
    CHECK(n.back() == "ONCOLLISIONFINISHED");
}
