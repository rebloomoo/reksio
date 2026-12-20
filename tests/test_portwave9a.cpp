// port wave 9a: CGraphicsObject's dead exports on the model of the dll's object (gfx/gobject.h);
// no script of RiKN or RiKwA reaches any of them. each case from the listings
#include <doctest.h>

#include "engine/game.h"
#include "formats/compression.h"
#include "gfx/canvas.h"
#include "gfx/ddsblt.h"
#include "gfx/gobject.h"
#include "formats/image.h"
#include "objects/image.h"
#include "objects/behaviour.h"

#include <csignal>
#include <cstdio>
#include <functional>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace bloomoo;
using gfx::GraphicsObject;
using gfx::HeapPtr;

namespace {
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

struct Guarded {
    bool was = objects::strictMode();
    Guarded() { objects::strictMode() = false; }
    ~Guarded() {
        objects::strictMode() = was;
        gfx::heapReset();
    }
};

HeapPtr block(const std::vector<uint8_t>& b) {
    HeapPtr p = gfx::heapNew((int64_t)b.size(), "test");
    p->bytes = b;
    return p;
}

HeapPtr words(const std::vector<uint16_t>& v) {
    HeapPtr p = gfx::heapNew((int64_t)v.size() * 2, "test");
    for (size_t i = 0; i < v.size(); i++) gfx::heapWr16(p, (int64_t)i * 2, v[i], "test");
    return p;
}

std::vector<uint16_t> wordsOf(HeapPtr p) {
    std::vector<uint16_t> v;
    for (size_t i = 0; i + 1 < p->bytes.size(); i += 2) v.push_back(gfx::heapRd16(p, (int64_t)i, "test"));
    return v;
}

engine::DllColor rgb(uint8_t r, uint8_t g, uint8_t b) {
    engine::DllColor c;
    c.pixel = (uint32_t)b << 24 | (uint32_t)g << 16 | (uint32_t)r << 8;
    c.model = 4;
    return c;
}

struct Box : gfx::Drawable {
    gfx::Rect r;
    bool isVisible() const override { return true; }
    void setVisible(bool) override {}
    gfx::Rect boundingBox() const override { return r; }
    void draw(gfx::Surface&) override {}
    void drawAt(gfx::Surface&, int, int) override {}
};
}

TEST_CASE("portwave9a: the plain accessors (N 0x10012eb0..0x10013430, 0x100bb650..0x100bb7f0)") {
    Guarded g;
    GraphicsObject o;
    int win = 0, cv = 0;
    o.window = &win;
    o.canvas = &cv;
    CHECK(o.getWindow() == &win);
    CHECK(o.getCanvas() == &cv);
    o.setFlags(0x1234);
    CHECK(o.getFlags() == 0x1234);
    o.opacity = 0x80;
    CHECK(o.getOpacity() == 0x80);
    o.setCompression(4);
    CHECK(o.getCompression() == 4);
    GraphicsObject d;
    o.destiny = &d;
    CHECK(o.getDestiny() == &d);
    HeapPtr p = block({1, 2});
    o.setDataPtr(p);
    CHECK(o.data == p);
    o.scale(2.0f, 0.5f);
    CHECK(o.scaleX == 2.0f);
    CHECK(o.scaleY == 0.5f);
    o.rotate(1.5f);
    CHECK(o.angle == 1.5f);
    o.setPitch(40);
    CHECK(o.getPitch() == 40);
    o.setBpp(15);
    CHECK(o.getBpp() == 15);
    o.setAutoClip(0);
    CHECK(o.getAutoClip() == 0);
    o.setViewport(gfx::Rect{1, 2, 3, 4});
    CHECK(o.viewport.x0 == 1);
    CHECK(o.viewport.y1 == 4);
    o.setViewport(5, 6, 7, 8);
    CHECK(o.viewport.x0 == 5);
    CHECK(o.viewport.y0 == 6);
    CHECK(o.viewport.x1 == 7);
    CHECK(o.viewport.y1 == 8);
    o.setAlphaAsMask(1);
    CHECK(o.alphaAsMask == 1);
    o.ffEntrances = 3;
    o.ffArray = p;
    CHECK(o.getFFEnterances() == 3);
    CHECK(o.getFFArray() == p);
    CHECK(o.getChannelSize(0) == &o.chSize[0]);
    CHECK(o.getChannelSize(3) == &o.chSize[3]);
    CHECK(o.getChannelRed() == &o.red);
    CHECK(o.getChannelGreen() == &o.green);
    CHECK(o.getChannelBlue() == &o.blue);
    CHECK(o.getChannelAlpha() == &o.alpha);
    o.fitCanvas();
    // the 24 bit blitters
    CHECK(gfx::copyBpp24() == 1);
    CHECK(gfx::copyAlpha24() == 0);
    CHECK(gfx::copyBlend24() == 0);
    CHECK(gfx::copyAlphaBlend24() == 0);
    // toLocalAxis: x loses both coordinates, y stays
    o.posX = 3;
    o.posY = 4;
    auto pt = o.toLocalAxis(10, 20);
    CHECK(pt.x == 3);
    CHECK(pt.y == 20);
    gfx::Rect r = o.toLocalAxis(gfx::Rect{9, 9, 9, 9});
    CHECK(r.x0 == 3);
    CHECK(r.y0 == 4);
    CHECK(r.x1 == 3);
    CHECK(r.y1 == 4);
#ifndef _WIN32
    CHECK(abortsStrict([] {
        GraphicsObject q;
        q.getChannelSize(4);
    }));
#endif
}

TEST_CASE("portwave9a: __get_data_size, GetDataSize, AddOpacity, Show / Hide") {
    Guarded g;
    CHECK(gfx::getDataSizeStatic(3, 4, 16) == 24);
    CHECK(gfx::getDataSizeStatic(3, 4, 24) == 36);
    CHECK(gfx::getDataSizeStatic(3, 4, 32) == 48);
    CHECK(gfx::getDataSizeStatic(3, 4, 8) == 12);
    GraphicsObject o;
    o.w = 5;
    o.h = 2;
    o.bpp = 15;
    CHECK(o.getDataSize() == 20);
    o.opacity = 200;
    o.addOpacity(100);
    CHECK(o.opacity == 255);
    o.opacity = 10;
    o.addOpacity(-20);
    CHECK(o.opacity == 0);
    o.opacity = 100;
    o.addOpacity(50);
    CHECK(o.opacity == 150);
    // 10 + 32767 is a negative word
    o.opacity = 10;
    o.addOpacity(32767);
    CHECK(o.opacity == 0);
    // Visible without a window: nothing
    o.visible = 1;
    o.hide();
    CHECK(o.visible == 1);
#ifndef _WIN32
    CHECK(abortsStrict([] {
        GraphicsObject q;
        int win = 0;
        q.window = &win;
        q.show();
    }));
#endif
}

TEST_CASE("portwave9a: SetPixel writes the 555 value at 15 and 16 bit only (N 0x100131c0, 0x100b9700)") {
    Guarded g;
    GraphicsObject o;
    o.w = 4;
    o.h = 3;
    o.bpp = 16;
    o.data = words(std::vector<uint16_t>(12, 0));
    o.setPixel(gfx::xrect::Point{1, 2}, rgb(0xff, 0, 0));
    CHECK(wordsOf(o.data)[9] == 0x7c00);  // 555 red, not 565's 0xf800
    o.setPixel(0, 0, rgb(0, 0xff, 0));
    CHECK(wordsOf(o.data)[0] == 0x03e0);
    o.bpp = 24;
    o.setPixel(3, 0, rgb(0xff, 0xff, 0xff));
    CHECK(wordsOf(o.data)[3] == 0);
    CHECK(gfx::colorInBpp(rgb(0xff, 0, 0), 16) == 0xfffff800u);
    CHECK(gfx::colorInBpp(rgb(0xff, 0, 0), 15) == 0x7c00u);
    CHECK(gfx::colorInBpp(rgb(0xff, 0, 0), 24) == 0xff00u);
    CHECK(gfx::colorInBpp(rgb(0xff, 0, 0), 8) == 8u);
#ifndef _WIN32
    // no bounds test
    CHECK(abortsStrict([] {
        GraphicsObject q;
        q.w = 2;
        q.h = 1;
        q.bpp = 16;
        q.data = words({0, 0});
        q.setPixel(2, 0, rgb(1, 1, 1));
    }));
#endif
}

TEST_CASE("portwave9a: the flood fill (N 0x100b7cb0, 0x100b7ef0 and the span scans 0x100b7900..0x100b7e60)") {
    Guarded g;
    GraphicsObject o;
    o.w = 5;
    o.h = 3;
    o.bpp = 16;
    o.data = words(std::vector<uint16_t>(15, 1));  // no border pixel
    HeapPtr dest = words(std::vector<uint16_t>(15, 0));
    HeapPtr spans = gfx::heapNew(6 * 16, "test");
    engine::DllColor c;
    c.pixel = 0x1234;
    gfx::Rect r = o.prepareFloodFill(1, 1, c, dest, spans);
    // the right scan stops one short of the bound: column 4 is never filled
    CHECK(o.getFFEnterances() == 3);
    CHECK(o.getFFArray() == spans);
    CHECK(r.x0 == 0);
    CHECK(r.y0 == 0);
    CHECK(r.x1 == 4);
    CHECK(r.y1 == 2);
    std::vector<uint16_t> want = {0x1234, 0x1234, 0x1234, 0x1234, 0, 0x1234, 0x1234, 0x1234,
                                  0x1234, 0,      0x1234, 0x1234, 0x1234, 0x1234, 0};
    CHECK(wordsOf(dest) == want);
    // the records: (0, 1, 4), (0, 2, 4), (0, 0, 4)
    std::vector<uint16_t> rec = wordsOf(spans);
    CHECK(rec[0] == 0);
    CHECK(rec[1] == 1);
    CHECK(rec[2] == 4);
    CHECK(rec[4] == 2);
    CHECK(rec[7] == 0);
    // FloodFill: the same spans again with another colour into another buffer
    HeapPtr dest2 = words(std::vector<uint16_t>(15, 0));
    c.pixel = 0x55;
    o.floodFill(c, dest2);
    for (size_t i = 0; i < 15; i++) CHECK(wordsOf(dest2)[i] == (want[i] ? 0x55 : 0));
    // a border pixel (0 in +0x44) ends a span
    gfx::heapReset();
    o.data = words({1, 0, 1, 1, 1, 1, 0, 1, 1, 1, 1, 0, 1, 1, 1});
    dest = words(std::vector<uint16_t>(15, 0));
    spans = gfx::heapNew(6 * 16, "test");
    c.pixel = 7;
    o.prepareFloodFill(3, 1, c, dest, spans);
    std::vector<uint16_t> d = wordsOf(dest);
    CHECK(d[1] == 0);
    CHECK(d[6] == 0);
    CHECK(d[8] == 7);
    CHECK(d[7] == 7);
#ifndef _WIN32
    // the left scan reads the pixel before the row: at row 0 that is before the buffer
    CHECK(abortsStrict([] {
        GraphicsObject q;
        q.w = 3;
        q.h = 1;
        q.bpp = 16;
        q.data = words({1, 1, 1});
        engine::DllColor k;
        k.pixel = 9;
        q.prepareFloodFill(0, 0, k, words({0, 0, 0}), gfx::heapNew(60, "t"));
    }));
#endif
}

TEST_CASE("portwave9a: Copy(CGraphicsObject*, CXRect) and Copy(CGraphicsObject*) (N 0x100b86b0, 0x100b81d0)") {
    Guarded g;
    GraphicsObject src;
    src.name = "SRC";
    src.w = 4;
    src.h = 3;
    src.bpp = 16;
    src.pitch = 8;
    src.posX = 50;
    src.f90 = 7;
    std::vector<uint16_t> px;
    for (int i = 0; i < 12; i++) px.push_back((uint16_t)(0x100 + i));
    src.data = words(px);
    std::vector<uint8_t> al;
    for (int i = 0; i < 12; i++) al.push_back((uint8_t)(0x10 + i));
    src.alpha = block(al);

    GraphicsObject o;
    o.copy(src, gfx::Rect{1, 1, 3, 3});
    CHECK(o.name == "SRC");
    CHECK(o.w == 2);
    CHECK(o.h == 2);
    CHECK(o.pitch == 4);
    CHECK(o.posX == 1);
    CHECK(o.posY == 1);
    CHECK(o.f90 == 7);
    CHECK(wordsOf(o.data) == std::vector<uint16_t>{0x105, 0x106, 0x109, 0x10a});
    CHECK(o.alpha->bytes == std::vector<uint8_t>{0x15, 0x16, 0x19, 0x1a});
    CHECK(o.chSize[3] == 4);

    // ((l == r) == t) == b: (1, 0, 2, 1) passes as "equal": the whole Copy(src)
    GraphicsObject o2;
    o2.copy(src, gfx::Rect{1, 0, 2, 1});
    CHECK(o2.name == "SRCcopy");
    CHECK(o2.w == 4);
    CHECK(o2.h == 3);
    CHECK(o2.posX == 50);
    CHECK(wordsOf(o2.data) == px);
    CHECK(o2.alpha->bytes == al);

    // Copy(src) with a clip: the clip's rows, the clip and the viewport cleared
    src.clip = {1, 0, 3, 2};
    src.viewport = {1, 1, 1, 1};
    GraphicsObject o3;
    o3.copy(src);
    CHECK(o3.w == 2);
    CHECK(o3.h == 2);
    CHECK(o3.clip.x1 == 0);
    CHECK(o3.viewport.x0 == 0);
    CHECK(wordsOf(o3.data) == std::vector<uint16_t>{0x101, 0x102, 0x105, 0x106});
    CHECK(o3.alpha->bytes == std::vector<uint8_t>{0x11, 0x12, 0x15, 0x16});

    // a packed source: unpacked, copied whole, the packed buffers back, +0xc4 4
    GraphicsObject s2;
    s2.w = 2;
    s2.h = 1;
    s2.bpp = 16;
    s2.compression = 4;
    HeapPtr packed = block({0x82, 0x34, 0x12});
    HeapPtr packedA = block({0x82, 0xff});
    s2.data = packed;
    s2.alpha = packedA;
    GraphicsObject o4;
    o4.copy(s2, gfx::Rect{0, 0, 1, 2});
    CHECK(o4.w == 1);
    CHECK(o4.h == 2);
    CHECK(wordsOf(o4.data) == std::vector<uint16_t>{0x1234, 0x1234});
    CHECK(o4.alpha->bytes == std::vector<uint8_t>{0xff, 0xff});
    CHECK(s2.data == packed);
    CHECK(s2.alpha == packedA);
    CHECK(s2.compression == 4);
    CHECK(o4.compression == 0);
}

TEST_CASE("portwave9a: the channel splits and joins, alloc, Alloc, Flush (N 0x100ba540..0x100ba970)") {
    Guarded g;
    GraphicsObject o;
    o.w = 2;
    o.h = 1;
    o.data = block({1, 2, 3, 4, 5, 6});
    o.alpha = block({9, 8});
    o.join2Channels();  // the block it makes is dropped
    CHECK(o.data->bytes.size() == 6);
    o.split();
    CHECK(o.data == nullptr);
    CHECK(o.red->bytes == std::vector<uint8_t>{3, 6});
    CHECK(o.green->bytes == std::vector<uint8_t>{2, 5});
    CHECK(o.blue->bytes == std::vector<uint8_t>{1, 4});
    CHECK(o.chSize[0] == 2);
    CHECK(o.chSize[3] == 2);

    GraphicsObject s;
    HeapPtr src = block({1, 2, 3, 4, 5, 6, 7, 8});
    HeapPtr old = block({0});
    s.data = old;
    s.splitOn2(src, 2);
    CHECK(!gfx::heapLive(old));  // Flush freed it
    CHECK(s.data->bytes == std::vector<uint8_t>{1, 2, 3, 5, 6, 7});
    CHECK(s.alpha->bytes == std::vector<uint8_t>{4, 8});

    GraphicsObject a;
    a.bpp = 16;
    a.chSize[1] = 5;
    a.alloc(3, 2, 0, 0);
    CHECK(a.w == 3);
    CHECK(a.pitch == 3);  // the width, not the bytes
    CHECK(a.h == 2);
    CHECK(a.chSize[1] == 0);
    CHECK(a.dataSize == 12);
    CHECK(a.data->bytes.size() == 12);
    CHECK(a.alpha->bytes.size() == 6);
    HeapPtr d = a.data;
    a.allocData();
    // freed; the new block may sit where it was
    CHECK((!gfx::heapLive(d) || a.data == d));
    CHECK(a.data->bytes.size() == 12);
    CHECK(a.alpha == nullptr);

    // Flush puts a held packed buffer back first (pack(1)), then frees what it owns
    GraphicsObject f;
    f.unpacked = 1;
    f.held44 = block({1});
    f.heldBpp = 15;
    HeapPtr u = block({2});
    f.data = u;
    f.backup = new gfx::DataBuffer2Dim(2, 1, 2);
    f.flush();
    CHECK(!gfx::heapLive(u));
    CHECK(f.data == nullptr);
    CHECK(f.bpp == 15);
    CHECK(f.compression == 4);
    CHECK(f.backup == nullptr);
    CHECK(f.unpacked == 0);
    // not owning: the buffers stay
    GraphicsObject n;
    n.owns = 0;
    HeapPtr k = block({1});
    n.data = k;
    n.flush();
    CHECK(n.data == k);
#ifndef _WIN32
    // Join2Channels with no alpha reads through null
    CHECK(abortsStrict([] {
        GraphicsObject q;
        q.w = 1;
        q.h = 1;
        q.data = block({1, 2, 3});
        q.join2Channels();
    }));
#endif
}

TEST_CASE("portwave9a: InvertColors, outline (N 0x100bb440, 0x100bb4f0)") {
    Guarded g;
    GraphicsObject o;
    o.w = 3;
    o.h = 1;
    o.bpp = 15;
    o.data = words({0x7fff, 0x7fff, 0x8001});
    o.invertColors();
    // pixel 0 is left; bit 15 is dropped
    CHECK(wordsOf(o.data) == std::vector<uint16_t>{0x7fff, 0x0000, 0x7ffe});
    o.bpp = 16;
    o.invertColors();
    CHECK(wordsOf(o.data) == std::vector<uint16_t>{0x7fff, 0x0000, 0x7ffe});
#ifndef _WIN32
    CHECK(abortsStrict([] {
        GraphicsObject q;
        q.w = 1;
        q.h = 1;
        q.bpp = 15;
        q.data = words({1});
        q.invertColors();
    }));
#endif
    GraphicsObject b;
    b.w = 3;
    b.h = 3;
    b.data = words(std::vector<uint16_t>(9, 0));
    b.alpha = block(std::vector<uint8_t>(9, 0));
    b.outline(0x1111, 1);
    CHECK(wordsOf(b.data) == std::vector<uint16_t>{0x1111, 0x1111, 0x1111, 0x1111, 0, 0x1111, 0x1111, 0x1111, 0x1111});
    CHECK(b.alpha->bytes == std::vector<uint8_t>{0xff, 0xff, 0xff, 0xff, 0, 0xff, 0xff, 0xff, 0xff});
}

TEST_CASE("portwave9a: FitRect, FitObject, removeAllObjects, restoreImage, __done_mul_array") {
    Guarded g;
    GraphicsObject o;
    o.w = 10;
    o.h = 4;
    o.fitRect(gfx::Rect{0, 0, 31, 10});
    CHECK(o.posX == 10);
    CHECK(o.posY == 3);
    o.fitRect(gfx::Rect{-5, -5, 0, 0});
    CHECK(o.posX == -7);  // -5 / 2 towards 0
    CHECK(o.posY == -5);
    Box bx;
    bx.r = {2, 2, 22, 12};
    o.fitObject(bx);
    CHECK(o.posX == 7);
    CHECK(o.posY == 5);

    o.queue = new engine::ValidationQuene;
    o.queue->entries.push_back(new engine::ValidationEntry);
    o.queue->entries.push_back(new engine::ValidationEntry);
    o.removeAllObjects();
    CHECK(o.queue == nullptr);
    o.removeAllObjects();

    uint8_t src[4] = {1, 2, 3, 4};
    GraphicsObject r;
    r.data = block({0, 0, 0, 0});
    r.restoreImage();  // no backup: nothing
    CHECK(r.data->bytes == std::vector<uint8_t>{0, 0, 0, 0});
    r.backup = new gfx::DataBuffer2Dim(src, 2, 1, 2);
    r.restoreImage();
    CHECK(r.data->bytes == std::vector<uint8_t>{1, 2, 3, 4});
    delete r.backup;

    gfx::mulArray() = block({1});
    HeapPtr m = gfx::mulArray();
    gfx::doneMulArray();
    CHECK(gfx::mulArray() == nullptr);
    CHECK(!gfx::heapLive(m));
    gfx::doneMulArray();
}

TEST_CASE("portwave9a: GetAbsoluteBoundingBox, Blend (N 0x100b8f40, 0x100ba2f0)") {
    Guarded g;
    GraphicsObject o;
    o.posX = 5;
    o.posY = 6;
    o.w = 10;
    o.h = 4;
    gfx::Rect r = o.getAbsoluteBoundingBox();
    CHECK(r.x0 == 5);
    CHECK(r.y0 == 6);
    CHECK(r.x1 == 15);
    CHECK(r.y1 == 10);
    o.posX = -3;  // no floor
    CHECK(o.getAbsoluteBoundingBox().x0 == -3);
    o.posX = 5;
    o.clip = {2, 1, 4, 3};
    r = o.getAbsoluteBoundingBox();
    CHECK(r.x0 == 7);
    CHECK(r.y0 == 7);
    CHECK(r.x1 == 9);
    CHECK(r.y1 == 9);
    o.clip = {20, 20, 30, 30};
    r = o.getAbsoluteBoundingBox();
    CHECK(r.x0 == 0);
    CHECK(r.x1 == 0);

    GraphicsObject dst;
    dst.w = 4;
    dst.data = block(std::vector<uint8_t>(300, 0));
    GraphicsObject b;
    b.destiny = &dst;
    b.w = 2;
    b.h = 0x25;  // one row of one dword
    std::vector<uint16_t> s(426, 0);
    for (int i = 0; i < 6; i++) s[420 + (size_t)i] = (uint16_t)(i + 1);  // from byte 4 * 0xd2
    HeapPtr src = words(s);
    std::vector<uint8_t> t(64);
    for (int i = 0; i < 64; i++) t[(size_t)i] = (uint8_t)i;
    HeapPtr table = block(t);
    b.blend(src, table, 2, 0);
    // at byte 4 * 0x46 + 2: lo (1 << 8 | 3) | 0x0302, hi (4 << 8 | 6) | 0x0605
    CHECK(gfx::heapRd16(dst.data, 282, "t") == 0x0303);
    CHECK(gfx::heapRd16(dst.data, 284, "t") == 0x0607);
#ifndef _WIN32
    CHECK(abortsStrict([] {
        GraphicsObject d2;
        d2.w = 4;
        d2.data = block(std::vector<uint8_t>(300, 0));
        GraphicsObject q;
        q.destiny = &d2;
        q.w = 2;
        q.h = 0x24;  // (h - 0x23) >> 1 is 0
        q.blend(block({0}), block({0}), 0, 0);
    }));
#endif
}

TEST_CASE("portwave9a: CGraphicsObject::Save(CFile*, compression) writes the compression raw (N 0x100bc120)") {
    Guarded g;
    formats::Bitmap b;
    b.w = 2;
    b.h = 1;
    b.px = {0x1234, 0x5678};
    std::string a = objects::graphicsSaveData(b, 0, 0, {}, 4);
    std::string z = objects::graphicsSaveData(b, 0, 0, {});
    REQUIRE(a.size() == z.size());
    CHECK((uint8_t)a[0x18] == 4);
    CHECK((uint8_t)z[0x18] == 0);
    CHECK(a.substr(0x28) == z.substr(0x28));
}

TEST_CASE("portwave9a: CDirectDrawSurface::Blt(src, rect, rect) (N 0x100b29a0)") {
    Guarded g;
    gfx::Surface src, dst;
    src.resize(4, 3);
    for (int i = 0; i < 12; i++) src.px[(size_t)i] = (uint16_t)i;
    dst.resize(2, 2);
    gfx::Rect r{1, 1, 3, 3};
    gfx::ddsBlt(dst, src, &r, nullptr);
    CHECK(dst.px == std::vector<uint16_t>{5, 6, 9, 10});
    gfx::Surface d2;
    d2.resize(4, 3);
    gfx::ddsBlt(d2, src, nullptr, nullptr);
    CHECK(d2.px == src.px);
#ifndef _WIN32
    CHECK(abortsStrict([] {
        gfx::Surface a, b;
        a.resize(2, 2);
        b.resize(4, 4);
        gfx::ddsBlt(b, a, nullptr, nullptr);  // a stretch
    }));
#endif
}

TEST_CASE("ricrows: CGraphicsObject::unpack N 0x100bca50 / bringBackCompressed 0x100bb260 (ric 0x1002cf00 / 0x1002b9a0)") {
    gfx::heapReset();
    const std::vector<uint8_t> px = {1, 0, 2, 0, 3, 0, 4, 0}, al = {9, 8, 7, 6};
    const std::vector<uint8_t> pp = formats::rleCompress16(px, 8), pa = formats::rleCompress8(al, 4);
    for (bool riu : {false, true}) {
        engine::GameProfile row = engine::gameRikn;
        row.gobjDecompressNoHold = riu;
        const engine::GameProfile* was = engine::swapGame(&row);
        GraphicsObject g;
        g.w = g.h = 2;
        g.bpp = 16;
        g.data = gfx::heapNew((int64_t)pp.size(), "test");
        g.data->bytes = pp;
        g.alpha = gfx::heapNew((int64_t)pa.size(), "test");
        g.alpha->bytes = pa;
        g.packedSize = (int32_t)pp.size();
        g.compression = 4;
        HeapPtr pd = g.data, pal = g.alpha;
        if (riu) {
            // riu 0x10025ee0 / risp 0x10021c60: DeCompressRLE2 keeps no packed pointer
            g.deCompressRLE2();
            CHECK(g.compression == 0);
            CHECK(g.held44 == nullptr);
            CHECK(g.heldB0 == nullptr);
            CHECK(g.heldBpp == 0);
            CHECK(gfx::heapRd16(g.data, 6, "test") == 4);
            CHECK(gfx::heapLive(pd));
            // riu 0x10025f60 with nothing kept: nothing changes
            HeapPtr ud = g.data;
            g.bringBackCompressed();
            CHECK(g.data == ud);
            CHECK(g.compression == 0);
            // its caller's pointers (CFrame::Redraw 0x10004300): the unpacked blocks go, the packed ones are back
            g.held44 = pd;
            g.heldB0 = pal;
            g.heldBpp = 15;
            HeapPtr ua = g.alpha;
            g.bringBackCompressed();
            CHECK(g.data == pd);
            CHECK(g.alpha == pal);
            CHECK(g.bpp == 15);
            CHECK(g.compression == 4);
            CHECK(!gfx::heapLive(ud));
            CHECK(!gfx::heapLive(ua));
            CHECK(g.held44 == nullptr);
            CHECK(g.heldB0 == nullptr);
        } else {
            // unpack: DeCompressRLE2 and the byte; the packed blocks are kept
            g.unpack();
            CHECK(g.unpacked == 1);
            CHECK(g.compression == 0);
            CHECK(g.held44 == pd);
            CHECK(g.heldB0 == pal);
            CHECK(g.heldBpp == 16);
            for (int i = 0; i < 4; i++) {
                CHECK(gfx::heapRd16(g.data, i * 2, "test") == i + 1);
                CHECK(gfx::heapRd8(g.alpha, i, "test") == al[(size_t)i]);
            }
            // a second unpack does nothing (the byte is set), also with +0xc4 back at 4
            HeapPtr ud = g.data, ua = g.alpha;
            g.compression = 4;
            g.unpack();
            CHECK(g.data == ud);
            CHECK(g.compression == 4);
            g.compression = 0;
            // bringBackCompressed with the byte set: nothing
            g.bringBackCompressed();
            CHECK(g.data == ud);
            CHECK(g.held44 == pd);
            // the byte clear: the unpacked blocks deleted, the packed ones and the depth back, +0xc4 4
            g.unpacked = 0;
            g.heldBpp = 15;
            g.bringBackCompressed();
            CHECK(g.data == pd);
            CHECK(g.alpha == pal);
            CHECK(g.bpp == 15);
            CHECK(g.compression == 4);
            CHECK(!gfx::heapLive(ud));
            CHECK(!gfx::heapLive(ua));
            CHECK(g.held44 == nullptr);
            CHECK(g.heldB0 == nullptr);
            // only an alpha held, no current blocks: no delete, +0xc4 and the depth stay
            GraphicsObject a;
            a.heldB0 = pal;
            a.bpp = 16;
            a.bringBackCompressed();
            CHECK(a.alpha == pal);
            CHECK(a.compression == 0);
            CHECK(a.bpp == 16);
        }
        engine::swapGame(was);
        gfx::heapReset();
    }
}
