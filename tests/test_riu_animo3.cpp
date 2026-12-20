// riu's animo group, wave 3: the kernels, the graphics object model,
// AddEvent and the background colour of PIKLIB71.dll, and the profile fields with the other games' rows unchanged
#include <doctest.h>

#include <cstring>
#include <vector>

#include "engine/game.h"
#include "engine/game_animo_riu_risp.h"
#include "engine/game_riwc.h"
#include "formats/annedit.h"
#include "gfx/canvas.h"
#include "gfx/gobject.h"
#include "gfx/gobject_riu.h"
#include "gfx/kernels.h"
#include "gfx/kernels_riu.h"

#include "objects/misc.h"

#include "formats/compression.h"

using namespace bloomoo;
namespace k = bloomoo::gfx::kernels;

namespace {

struct Buf {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> alpha;
    k::Canvas c;
    Buf(int w, int h, int bpp, int ps = 2) {
        bytes.assign((size_t)w * h * ps, 0);
        c.data = bytes.data();
        c.dataBytes = bytes.size();
        c.bpp = bpp;
        c.w = w;
        c.h = h;
    }
    void withAlpha(std::vector<uint8_t> a) {
        alpha = std::move(a);
        c.alpha = alpha.data();
        c.alphaBytes = alpha.size();
    }
    uint16_t p16(int i) const {
        uint16_t v;
        std::memcpy(&v, bytes.data() + i * 2, 2);
        return v;
    }
    void set16(int i, uint16_t v) { std::memcpy(bytes.data() + i * 2, &v, 2); }
};

}

TEST_CASE("riu animo 3: applyRiuAnimo sets gfxSaveNone and collisionNotifyAlways, the other rows do not") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRiuAnimo(g);
    CHECK(g.gfxSaveNone);
    CHECK(g.collisionNotifyAlways);
    CHECK_FALSE(engine::gameRikn.gfxSaveNone);
    CHECK_FALSE(engine::gameRikn.collisionNotifyAlways);
    CHECK_FALSE(engine::gameRikwa.gfxSaveNone);
    CHECK_FALSE(engine::gameRiwc.collisionNotifyAlways);
    CHECK_FALSE(engine::ricRow().gfxSaveNone);
    CHECK_FALSE(engine::ricRow().collisionNotifyAlways);
}

TEST_CASE("riu __copy 0x10020fd0: the source depth, 1 to 8 __copy_bpp1, 15 / 16 the blit, 24 __copy_bpp24") {
    Buf d(2, 1, 16);
    Buf s8(2, 1, 8);
    // __copy_bpp1: false without +8
    CHECK(k::copyRiu(s8.c, d.c) == std::optional<bool>(false));
    int tag = 0;
    s8.c.f8 = &tag;
    CHECK(k::copyRiu(s8.c, d.c) == std::optional<bool>(true));
    Buf s16(2, 1, 16);
    CHECK_FALSE(k::copyRiu(s16.c, d.c).has_value());
    Buf s32(2, 1, 32);
    CHECK(k::copyRiu(s32.c, d.c) == std::optional<bool>(false));
    // riwc's: 8 is false whatever +8
    CHECK(k::copyRiwc(s8.c, d.c) == std::optional<bool>(false));
}

TEST_CASE("riu __copy_bpp24 0x10020970: the row skip is d.w - 3 * width bytes, the start the source position") {
    // a 2 x 2 source of 24 bit onto a 4 wide destination of 3 bytes a pixel
    Buf s(2, 2, 24, 3), d(4, 3, 24, 3);
    for (size_t i = 0; i < s.bytes.size(); i++) s.bytes[i] = (uint8_t)(i + 1);
    s.c.x = 1;
    s.c.y = 1;
    REQUIRE(k::copyBpp24Riu(s.c, d.c));
    // row 0 at (1 * 4 + 1) * 3 = 15: bytes 1..6, of which row 1 writes over the last two
    for (int i = 0; i < 4; i++) CHECK(d.bytes[(size_t)(15 + i)] == i + 1);
    // row 1 at 15 + 6 + (4 - 6) = 19 (not 15 + 12 = 27)
    for (int i = 0; i < 6; i++) CHECK(d.bytes[(size_t)(19 + i)] == i + 7);
    // no pixels: false
    Buf e(1, 1, 24, 3);
    e.c.data = nullptr;
    CHECK_FALSE(k::copyBpp24Riu(e.c, d.c));
}

TEST_CASE("riu __copy_alpha15 0x100213e0: riwc's blend, 0 skipped and 0xff copied") {
    Buf s(3, 1, 15), d(3, 1, 15);
    s.set16(0, 0x7fff);
    s.set16(1, 0x7fff);
    s.set16(2, 0x1234);
    s.withAlpha({0x80, 0, 0xff});
    d.set16(1, 0x0421);
    REQUIRE(k::copyAlpha15Riu(s.c, d.c));
    CHECK(d.p16(0) == (15 | 15 << 5 | 15 << 10));
    CHECK(d.p16(1) == 0x0421);
    CHECK(d.p16(2) == 0x1234);
}

TEST_CASE("riu __get_convert_code 0x10020b40: the jump tables") {
    CHECK(k::getConvertCodeRiu(15, 8) == 1);
    CHECK(k::getConvertCodeRiu(15, 16) == 2);
    CHECK(k::getConvertCodeRiu(15, 15) == 0xf);
    CHECK(k::getConvertCodeRiu(16, 15) == 5);
    CHECK(k::getConvertCodeRiu(16, 32) == 7);
    CHECK(k::getConvertCodeRiu(16, 8) == 0);
    CHECK(k::getConvertCodeRiu(24, 16) == 10);
    CHECK(k::getConvertCodeRiu(24, 32) == 0xb);
    CHECK(k::getConvertCodeRiu(32, 16) == 0xd);
    CHECK(k::getConvertCodeRiu(32, 24) == 0xe);
    CHECK(k::getConvertCodeRiu(8, 16) == 0);
}

TEST_CASE("riu _convert32to16 0x10017270 / _convert32to15 0x10017180: dword pixels, the alpha planes") {
    std::vector<uint32_t> in{0x80ff8040u, 0x00123456u};
    std::vector<uint8_t> a(2, 0);
    std::vector<uint16_t> out;
    k::convert32to16Riu(in, 2, 1, a, out);
    REQUIRE(out.size() == 2);
    CHECK(out[0] == (uint16_t)(((0x80ff8040u >> 8) & 0xf800) | ((0x80ff8040u & 0xfc00) >> 5) | ((0x40u & 0xf8) >> 3)));
    CHECK(a[0] == 0x7f);
    CHECK(a[1] == 0xff);
    // 32 to 15: the alpha at w * h + i, so a plane of 2 * w * h holds it
    std::vector<uint8_t> a2(4, 0);
    k::convert32to15Riu(in, 2, 1, a2, out);
    CHECK(a2[0] == 0);
    CHECK(a2[2] == 0x80);
    CHECK(a2[3] == 0x00);
    CHECK(out[0] == (uint16_t)(((0x80ff8040u & 0xf80000) >> 9) | ((0x8000u & 0xf800) >> 6) | (0x40u >> 3)));
}

TEST_CASE("riu putPixel 0x10024ec0: the channels times a, no blend with the pixel there") {
    gfx::GraphicsObject g;
    g.w = 2;
    g.h = 1;
    g.pitch = 2;
    g.bpp = 16;
    g.data = gfx::heapNew(4, "test");
    gfx::heapWr16(g.data, 2, 0xffff, "test");
    gfx::putPixelRiu(g, 1, 0, (int16_t)0xffff, 0x80);
    // 565 white times 0x80: r 31 * 128 >> 8 = 15, g -1 >> 5 & 0x3f = 63 * 128 >> 8 = 31, b 31 * 128 >> 8 = 15
    CHECK(gfx::heapRd16(g.data, 2, "test") == (uint16_t)((15 << 11) | (31 << 5) | 15));
    g.bpp = 15;
    gfx::putPixelRiu(g, 0, 0, 0x7fff, 0x100);
    CHECK(gfx::heapRd16(g.data, 0, "test") == 0x7fff);
    g.bpp = 24;
    gfx::putPixelRiu(g, 0, 0, 0, 0);
    CHECK(gfx::heapRd16(g.data, 0, "test") == 0x7fff);
    gfx::heapReset();
}

TEST_CASE("riu Scale2x 0x100262e0: the alpha stays the old one, the old pixels are not freed") {
    gfx::GraphicsObject g;
    g.w = 4;
    g.h = 2;
    g.data = gfx::heapNew(16, "test");
    gfx::HeapPtr old = g.data;
    for (int i = 0; i < 8; i++) gfx::heapWr16(g.data, i * 2, (uint16_t)i, "test");
    g.alpha = gfx::heapNew(8, "test");
    gfx::HeapPtr oldAlpha = g.alpha;
    gfx::scale2xRiu(g);
    CHECK(g.w == 2);
    CHECK(g.h == 1);
    CHECK(gfx::heapRd16(g.data, 0, "test") == 0);
    CHECK(gfx::heapRd16(g.data, 2, "test") == 2);
    CHECK(g.alpha == oldAlpha);
    CHECK(g.alpha->bytes.size() == 8);
    CHECK(gfx::heapLive(old));
    gfx::heapReset();
}

TEST_CASE("riu CAnimo::AddEvent 0x10007c80: a copy of the record, fresh frame records, the sound row") {
    formats::AnnSaveAnimo a;
    formats::AnnEvent e0;
    e0.raw.assign(0x43, 0);
    a.events.push_back(e0);
    a.sounds.push_back({});
    formats::AnnEvent rec;
    rec.raw.assign(0x43, 0);
    rec.name = "NEW";
    rec.imageIndex = {3, 4};
    formats::annSetEventCount(rec, 2);
    formats::animoAddEventRiu(a, rec);
    REQUIRE(a.events.size() == 2);
    CHECK(a.events[1].name == "NEW");
    CHECK(a.events[1].imageIndex == std::vector<int>{3, 4});
    REQUIRE(a.events[1].frames.size() == 2);
    CHECK(a.events[1].frames[0].opacity == 0xff);
    CHECK(a.events[1].frames[0].unk0c == 0xffffffffu);
    REQUIRE(a.sounds.size() == 2);
    CHECK(a.sounds[1] == std::vector<uintptr_t>{0, 0});
    // no frames: empty rows
    formats::AnnEvent none;
    none.raw.assign(0x43, 0);
    formats::animoAddEventRiu(a, none);
    CHECK(a.events[2].frames.empty());
    CHECK(a.sounds[2].empty());
}

TEST_CASE("riu CBackgroundManager::SetBackground(CColor*) 0x1008ae00: null leaves no surface, the mode stays") {
    gfx::Canvas cv;
    cv.width = 4;
    cv.height = 2;
    const uint16_t c = 0x1234;
    cv.setBackgroundColorRiu(&c);
    REQUIRE(cv.background() != nullptr);
    CHECK(cv.background()->px[0] == 0x1234);
    CHECK(cv.background()->w == 4);
    cv.setBackgroundColorRiu(nullptr);
    CHECK(cv.background() == nullptr);
}

TEST_CASE("riu __convert_bpp 0x10020d00: in place for 15 / 16, a new block for 24, the alpha block for 32") {
    gfx::HeapPtr d = gfx::heapNew(4, "test"), a = nullptr;
    gfx::heapWr16(d, 0, 0x7fff, "test");
    gfx::heapWr16(d, 2, 0x001f, "test");
    // 15 to 16: (v & 0x1f001f) | (v & 0xffc0ffc0) << 1, in place
    gfx::HeapPtr same = d;
    CHECK(gfx::convertBppRiu(d, a, 2, 1, 15, 16, nullptr, true));
    CHECK(d == same);
    CHECK(gfx::heapRd16(d, 0, "test") == (uint16_t)((0x7fff & 0x1f) | ((0x7fff & 0xffc0) << 1)));
    // 16 to 24: a new block of w * h * 3, the old one freed
    CHECK(gfx::convertBppRiu(d, a, 2, 1, 16, 24, nullptr, true));
    CHECK_FALSE(gfx::heapLive(same));
    REQUIRE(d->bytes.size() == 6);
    // 24 to 32: true, nothing done
    gfx::HeapPtr keep = d;
    CHECK(gfx::convertBppRiu(d, a, 2, 1, 24, 32, nullptr, true));
    CHECK(d == keep);
    // no code: false
    CHECK_FALSE(gfx::convertBppRiu(d, a, 2, 1, 8, 16, nullptr, true));
    // 32 to 16: a new alpha block of w * h, ~a
    gfx::HeapPtr p32 = gfx::heapNew(8, "test");
    gfx::heapWr16(p32, 2, 0x8000, "test");
    CHECK(gfx::convertBppRiu(p32, a, 2, 1, 32, 16, nullptr, false));
    REQUIRE(a != nullptr);
    CHECK(a->bytes.size() == 2);
    CHECK(a->bytes[0] == 0x7f);
    gfx::heapReset();
}

TEST_CASE("riu canvasRedrawRiu: set by applyRiuAnimo only") {
    engine::GameProfile g = engine::gameRikn;
    engine::applyRiuAnimo(g);
    CHECK(g.canvasRedrawRiu);
    CHECK_FALSE(engine::gameRikn.canvasRedrawRiu);
    CHECK_FALSE(engine::ricRow().canvasRedrawRiu);
}

TEST_CASE("ricrows: riu's base CGraphStaticFilter kernel 0x1006d180: a packed object unpacked, the flag frees") {
    // riu's row: DeCompressRLE2 0x10025ee0 keeps no packed pointer
    engine::GameProfile row = engine::gameRikn;
    engine::applyRiuAnimo(row);
    CHECK(row.gobjDecompressNoHold);
    CHECK(engine::gameRiu.gobjDecompressNoHold);
    struct Swap {
        const engine::GameProfile* was;
        ~Swap() { engine::swapGame(was); }
    } swap{engine::swapGame(&row)};
    for (bool free : {false, true}) {
        gfx::GraphicsObject g;
        g.w = 2;
        g.h = 2;
        g.bpp = 16;
        const std::vector<uint8_t> px = {1, 0, 2, 0, 3, 0, 4, 0};
        const std::vector<uint8_t> al = {9, 8, 7, 6};
        const std::vector<uint8_t> pp = formats::rleCompress16(px, 8), pa = formats::rleCompress8(al, 4);
        // not packed (+0xb4 != 4): nothing is read or freed
        g.data = gfx::heapNew((int64_t)pp.size(), "test");
        g.data->bytes = pp;
        g.alpha = gfx::heapNew((int64_t)pa.size(), "test");
        g.alpha->bytes = pa;
        gfx::HeapPtr d0 = g.data, a0 = g.alpha;
        objects::staticFilterBaseKernelRiu(g, free);
        CHECK(g.data == d0);
        CHECK(g.alpha == a0);
        g.compression = 4;
        g.packedSize = (int32_t)pp.size();
        objects::staticFilterBaseKernelRiu(g, free);
        CHECK(g.compression == 0);
        CHECK(g.data != d0);
        CHECK(g.alpha != a0);
        for (int i = 0; i < 4; i++) {
            CHECK(gfx::heapRd16(g.data, i * 2, "test") == i + 1);
            CHECK(gfx::heapRd8(g.alpha, i, "test") == al[(size_t)i]);
        }
        CHECK(g.chSize[3] == 4);
        // the packed blocks: deleted with the flag, else left (leaked)
        CHECK(gfx::heapLive(d0) == !free);
        CHECK(gfx::heapLive(a0) == !free);
        // PIKLIB71's DeCompressRLE2 holds no packed pointer
        CHECK(g.held44 == nullptr);
        CHECK(g.heldB0 == nullptr);
        gfx::heapReset();
    }
}
