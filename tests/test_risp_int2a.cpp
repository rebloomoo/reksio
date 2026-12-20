// risp-int2a: the animo rows risp-animo2 left open, PIKLib61.dll
// read with rea ghidra against riu's twins; the other games' rows keep their code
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

#include "engine/ddraw.h"
#include "engine/game.h"
#include "engine/game_text_risp.h"
#include "engine/window.h"
#include "formats/ann.h"
#include "formats/annedit.h"
#include "gfx/canvas.h"
#include "gfx/psd.h"
#include "gfx/surface.h"
#include "objects/behaviour.h"

using namespace bloomoo;

namespace {

struct Risp {
    engine::GameProfile g = engine::gameRikn;
    const engine::GameProfile* old;
    bool was = objects::strictMode();
    Risp() {
        engine::applyRispInt2a(g);
        old = engine::swapGame(&g);
        objects::strictMode() = false;
    }
    ~Risp() {
        engine::swapGame(old);
        objects::strictMode() = was;
    }
};

struct Plain {
    bool was = objects::strictMode();
    Plain() { objects::strictMode() = false; }
    ~Plain() { objects::strictMode() = was; }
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

void p16(std::string& s, int v) {
    s += (char)(v & 0xff);
    s += (char)((v >> 8) & 0xff);
}
void p32(std::string& s, uint32_t v) {
    p16(s, (int)(v & 0xffff));
    p16(s, (int)(v >> 16));
}
uint32_t r32(const std::string& s, size_t o) {
    return (uint8_t)s[o] | ((uint8_t)s[o + 1] << 8) | ((uint8_t)s[o + 2] << 16) | ((uint32_t)(uint8_t)s[o + 3] << 24);
}

// an old layout file: magic, image count, bpp flag; then the three tags
std::string oldPi3() {
    std::string s("PI3X", 4);
    p16(s, 2);
    p16(s, 4);
    s.resize(0xc, '\0');
    s += "EXT";
    p32(s, 0);
    p32(s, 0);
    p32(s, 0);
    s += "SEQ";
    p32(s, 0);
    s += "POS";
    return s;
}

// one layer w x h at (0, 0), one red channel of compression comp and the bytes given (CPSD::Load's layout)
std::string psdOne(int w, int h, uint16_t comp, const std::vector<uint8_t>& data) {
    std::string s;
    auto u8 = [&](int v) { s += (char)(v & 0xff); };
    auto be16 = [&](int v) { u8(v >> 8), u8(v); };
    auto be32 = [&](int v) { be16(v >> 16), be16(v); };
    s += "8BPS";
    s.append(22, '\0');
    be32(0);
    be32(0);
    be32(0);
    be32(0);
    be16(1);
    be32(0), be32(0), be32(h), be32(w);
    be16(1);
    be16(0), be32(0);
    s += "8BIMnorm";
    s.append(8, '\0');
    be32(0);
    be32(0);
    u8(3);
    s += "abc";
    be16(comp);
    for (uint8_t b : data) u8(b);
    return s;
}

struct FakeDds : engine::DdSurface {
    int32_t getDC(uintptr_t* hdc) override {
        *hdc = 77;
        return 0;
    }
    int32_t isLost() override { return 0; }
    int32_t lock(const void*, engine::DdSurfaceDesc*, uint32_t, uintptr_t) override { return 0; }
    int32_t releaseDC(uintptr_t) override { return 0; }
    int32_t restore() override { return 0; }
    int32_t unlock(const void*) override { return 0; }
};

struct FakeOs : engine::SurfaceOs {
    int64_t counter = 0;
    std::vector<std::string> texts;
    bool queryPerformanceCounter(int64_t* out) override {
        *out = counter;
        return true;
    }
    bool queryPerformanceFrequency(int64_t* out) override {
        *out = 1000;
        return true;
    }
    bool textOut(uintptr_t, int32_t, int32_t, const std::string& t) override {
        texts.push_back(t);
        return true;
    }
};

}  // namespace

TEST_CASE("risp-int2a: CAnimo::Load(CFile*) 0x100052b0 knows no PI3: such a file is type 0") {
    {
        Plain p;
        auto a = formats::loadAnn(oldPi3(), 4);
        REQUIRE(a);
        REQUIRE(a->images.size() == 2);
        CHECK(a->images[1].packed.compression == 2);
        CHECK(!a->usesPriorCompression);
    }
    Risp r;
    auto a = formats::loadAnn(oldPi3(), 4);
    REQUIRE(a);
    REQUIRE(a->images.size() == 2);
    // type 0: no frame header or pixels read, +0xd4 the one before
    CHECK(a->images[1].packed.compression == 4);
    CHECK(a->images[1].w == 0);
    CHECK(a->images[1].packed.data.empty());
    CHECK(a->usesPriorCompression);
}

TEST_CASE("risp-int2a: CFrame::SaveHeaderNew 0x10004110 writes the frame's name at 0x20, the dwords over it") {
    formats::AnnSaveFrame f;
    f.w = 2;
    f.h = 3;
    f.count90 = 4;
    f.m94[0] = 0x11111111;
    f.m94[3] = 0x44444444;
    f.name = std::string("frame1");
    {
        Plain p;
        std::string s = formats::frameSaveHeaderNew(f, 0);
        REQUIRE(s.size() == 0x34);
        CHECK(s[0x20] == 0);
    }
    Risp r;
    std::string s = formats::frameSaveHeaderNew(f, 0);
    REQUIRE(s.size() == 0x34);
    CHECK(r32(s, 0x10) == 0x11111111u);
    CHECK(r32(s, 0x1c) == 0x44444444u);
    CHECK(std::string(s.c_str() + 0x20) == "frame1");
    // five dwords: the fifth lands on the name's first four bytes
    f.count90 = 5;
    f.m94[4] = 0x00636261;
    s = formats::frameSaveHeaderNew(f, 0);
    CHECK(std::string(s.c_str() + 0x20) == "abc");
#ifndef _WIN32
    // a frame never named (NV+, PAK, old layouts): strcpy of null
    CHECK(abortsStrict([] {
        engine::GameProfile g = engine::gameRikn;
        engine::applyRispInt2a(g);
        engine::swapGame(&g);
        formats::AnnSaveFrame n;
        (void)formats::frameSaveHeaderNew(n, 0);
    }));
    CHECK(abortsStrict([] {
        engine::GameProfile g = engine::gameRikn;
        engine::applyRispInt2a(g);
        engine::swapGame(&g);
        formats::AnnSaveFrame n;
        n.name = std::string(20, 'x');
        (void)formats::frameSaveHeaderNew(n, 0);
    }));
#endif
}

TEST_CASE("risp-int2a: CAnimo::AddFrame 0x10006550 names the new frame after the source's file name") {
    formats::AnnSaveFrame src;
    src.w = 1;
    src.h = 1;
    src.data = {1, 2};
    src.fileName = "kot.img";
    {
        Plain p;
        formats::AnnSaveAnimo a;
        CHECK(!formats::animoAddFrame(a, src).name);
    }
    Risp r;
    formats::AnnSaveAnimo a;
    auto& f = formats::animoAddFrame(a, src);
    REQUIRE(f.name);
    CHECK(*f.name == "kot.img");
}

TEST_CASE("CPSD::Load(CFile*) riu 0x10087a00, risp 0x10049890: an RLE channel reads its rows' sum, as all six") {
    // one row of 2 pixels: 1 -> copy the next 2 bytes; the row count 3
    std::vector<uint8_t> rle = {0x00, 0x03, 0x01, 7, 8};
    for (const engine::GameProfile* g : {&engine::gameRikn, &engine::gameRiu, &engine::gameRisp}) {
        const engine::GameProfile* was = engine::swapGame(g);
        Plain pl;
        gfx::Psd p;
        p.load(psdOne(2, 1, 1, rle));
        engine::swapGame(was);
        REQUIRE(p.currentLayer());
        CHECK(p.currentLayer()->bgr == std::vector<uint8_t>{0, 0, 7, 0, 0, 8});
    }
    // two rows, 2 and 3 bytes: -1 -> 2 copies of 5; 1 -> 6, 7. the sum 5 starts at 0 for every channel
    std::vector<uint8_t> two = {0x00, 0x02, 0x00, 0x03, 0xff, 5, 0x01, 6, 7};
    {
        Plain pl;
        gfx::Psd p;
        p.load(psdOne(2, 2, 1, two));
        REQUIRE(p.currentLayer());
        CHECK(p.currentLayer()->bgr == std::vector<uint8_t>{0, 0, 5, 0, 0, 5, 0, 0, 6, 0, 0, 7});
    }
#ifndef _WIN32
    // the whole sum is there: no strict stop
    CHECK(!abortsStrict([&] {
        gfx::Psd p;
        p.load(psdOne(2, 2, 1, two));
    }));
    // a row count past the packed bytes read: Decompress runs off the buffer
    CHECK(abortsStrict([&] {
        gfx::Psd p;
        p.load(psdOne(2, 1, 1, {0x00, 0x01, 0x01}));
    }));
#endif
}

TEST_CASE("risp-int2a: CSurface::ShowFPS 0x10056000 writes no spaces after the count") {
    engine::WindowSurface s;
    FakeDds d;
    s.primary = &d;
    FakeOs os;
    engine::fpsStatics() = {};
    {
        Plain p;
        s.showFps(0, 0, nullptr, os);
        CHECK(os.texts.back() == "FPS: 0   ");
    }
    Risp r;
    engine::fpsStatics() = {};
    s.showFps(0, 0, nullptr, os);
    CHECK(os.texts.back() == "FPS: 0");
    engine::fpsStatics() = {};
}

TEST_CASE("risp-int2a: CDirectDrawSurface::Redraw 0x10016e40 wraps the part past the width to x + 800") {
    auto fill = [](gfx::Surface& s, int w, int h, uint16_t base) {
        s.resize(w, h);
        for (int i = 0; i < w * h; i++) s.px[(size_t)i] = (uint16_t)(base + i);
    };
    gfx::Surface dest, src;
    fill(dest, 1000, 50, 0);
    fill(src, 40, 10, 1000);
    // right 60 past the width 40: 0 .. 40 at (5, 3), then 0 .. 20 at 5 - 20 + 800
    gfx::ddsRedrawRisp(dest, src, 5, 3, gfx::Rect{0, 0, 60, 10});
    CHECK(dest.px[(size_t)3 * 1000 + 5] == 1000);
    CHECK(dest.px[(size_t)3 * 1000 + 44] == 1039);
    CHECK(dest.px[(size_t)3 * 1000 + 785] == 1000);
    CHECK(dest.px[(size_t)3 * 1000 + 804] == 1019);
    CHECK(dest.px[(size_t)3 * 1000 + 805] == 3 * 1000 + 805);
    // inside the width: one blit of the rect
    fill(dest, 1000, 50, 0);
    gfx::ddsRedrawRisp(dest, src, 7, 8, gfx::Rect{2, 1, 10, 5});
    CHECK(dest.px[(size_t)8 * 1000 + 7] == 1000 + 1 * 40 + 2);
    CHECK(dest.px[(size_t)11 * 1000 + 14] == 1000 + 4 * 40 + 9);
    CHECK(dest.px[(size_t)12 * 1000 + 7] == 12 * 1000 + 7);
}

namespace {

// a one frame NVP: author "ab" (or the length given), no description, no events, a 1 x 1 frame named "f1"
std::string nvp(uint32_t authorLen = 2) {
    std::string s("NVP", 4);
    p16(s, 1);   // images
    p16(s, 16);  // bpp
    p16(s, 0);   // events
    s.resize(0x2c, '\0');
    p32(s, authorLen);
    if (authorLen == 2) s += "ab";
    p32(s, 0);
    std::string h;
    p16(h, 1);
    p16(h, 1);
    p16(h, 0);
    p16(h, 0);
    p16(h, 0);
    p32(h, 2);
    p16(h, 0);
    h.resize(0x20, '\0');
    h += "f1";
    h.resize(0x34, '\0');
    s += h;
    s += "\x34\x12";
    return s;
}

}  // namespace

TEST_CASE("risp-int2a: risp's loaders read through engine::fileRead (CFile::Read 0x1001a730, no count test)") {
    Plain p;
    auto m = formats::loadAnn(nvp());
    REQUIRE(m);
    engine::GameProfile g = engine::gameRikn;
    g.fileRead = engine::fileReadRisp;
    const engine::GameProfile* old = engine::swapGame(&g);
    auto f = formats::loadAnn(nvp());
    engine::swapGame(old);
    REQUIRE(f);
    CHECK(f->author == m->author);
    CHECK(f->author == "ab");
    REQUIRE(f->images.size() == 1);
    CHECK(f->images[0].name == "f1");
    CHECK(f->images[0].packed.data == m->images[0].packed.data);
    CHECK(f->consumed == m->consumed);
#ifndef _WIN32
    // an author length of -1: new(0), then fread of the rest of the file past the block
    CHECK(abortsStrict([] {
        engine::GameProfile r = engine::gameRikn;
        r.fileRead = engine::fileReadRisp;
        engine::swapGame(&r);
        (void)formats::loadAnn(nvp(0xffffffffu));
    }));
    // a PIK image's alpha size of 2 GB or more (CImage::Load 0x100239f0)
    CHECK(abortsStrict([] {
        engine::GameProfile r = engine::gameRikn;
        r.fileRead = engine::fileReadRisp;
        r.imgPikRaw = true;
        engine::swapGame(&r);
        std::string s("PIK", 4);
        p32(s, 1);
        p32(s, 1);
        p32(s, 16);
        p32(s, 0);
        p32(s, 0);
        p32(s, 0);
        p32(s, 0x80000000u);
        p32(s, 0);
        p32(s, 0);
        s += "xyzw";
        (void)formats::loadImg(s);
    }));
#endif
}
