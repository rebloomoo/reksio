// the 15 and 32 bit kernels (N 0x100b4380 .. 0x100b6180, getBppConversionTable 0x100d0150; W the
// same code) and the depth dispatch: pixels against values worked out from the listings
#include "doctest.h"

#include "gfx/kernels.h"

#include <cstring>
#include <vector>

using namespace bloomoo::gfx;
namespace k = bloomoo::gfx::kernels;

namespace {

struct Buf {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> alpha;
    k::Canvas c;
    Buf(int w, int h, int bpp) {
        bytes.assign((size_t)w * h * k::pixelSize(bpp), 0);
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
    uint32_t p32(int i) const {
        uint32_t v;
        std::memcpy(&v, bytes.data() + i * 4, 4);
        return v;
    }
    void set16(int i, uint16_t v) { std::memcpy(bytes.data() + i * 2, &v, 2); }
    void set32(int i, uint32_t v) { std::memcpy(bytes.data() + i * 4, &v, 4); }
};

}

TEST_CASE("__get_pixel_size 0x10002b2b and prepareBppConversionTable 0x10001929") {
    CHECK(k::pixelSize(15) == 2);
    CHECK(k::pixelSize(16) == 2);
    CHECK(k::pixelSize(24) == 3);
    CHECK(k::pixelSize(32) == 4);
    CHECK(k::pixelSize(8) == 1);
    k::resetBppConversionTable();
    k::prepareBppConversionTable(16);
    CHECK(k::bppConversionTable() == nullptr);  // only 24 or 32 make it
    k::prepareBppConversionTable(32);
    const uint32_t* t = k::bppConversionTable();
    REQUIRE(t != nullptr);
    CHECK(t[0xffff] == 0xf8fcf8);
    CHECK(t[0xf800] == 0xf80000);
    CHECK(t[0x07e0] == 0x00fc00);
    CHECK(t[0x001f] == 0x0000f8);
    CHECK(t[0x1234] == 0x1044a0);
    k::prepareBppConversionTable(24);
    CHECK(k::bppConversionTable() == t);  // once
}

TEST_CASE("the per pixel blends of the 15 and 32 bit kernels") {
    // (d * 256 + (s - d) * a) >> 8 through the 16 bit mul array words; alpha15 adds 1, clamped
    CHECK(k::alpha15(0x0000, 0x7fff, 0x80) == 0x4210);
    CHECK(k::alpha15(0x7fff, 0x0000, 0x80) == 0x4210);
    CHECK(k::alpha15(0x1234, 0x5678, 0x40) == 0x2656);
    CHECK(k::alpha15(0x7fff, 0x7fff, 0xfe) == 0x7fff);  // 32 clamped to 31
    CHECK(k::blend15(0x0000, 0x7fff, 0x80) == 0x3def);
    CHECK(k::blend15(0x1234, 0x5678, 0x40) == 0x2235);
    k::prepareBppConversionTable(32);
    // the destination's top five bits a byte, green's low source bit dropped
    CHECK(k::blend32(0x000000, 0xffff, 0x80) == 0x787878);
    CHECK(k::blend32(0xffffff, 0x0000, 0x80) == 0x787878);
    CHECK(k::blend32(0x123456, 0x5678, 0x40) == 0x205068);
}

TEST_CASE("__copy_alpha15 0x100b4380: 0 skips, 0xff copies, the rest blends; at the source position") {
    Buf dst(4, 3, 15), src(2, 2, 15);
    for (int i = 0; i < 12; i++) dst.set16(i, 0x7fff);
    for (int i = 0; i < 4; i++) src.set16(i, 0x0000);
    src.withAlpha({0x00, 0xff, 0x80, 0x40});
    src.c.x = 1, src.c.y = 1;
    CHECK(k::copyAlpha15(src.c, dst.c));
    CHECK(dst.p16(5) == 0x7fff);
    CHECK(dst.p16(6) == 0x0000);
    CHECK(dst.p16(9) == 0x4210);
    CHECK(dst.p16(10) == k::alpha15(0x7fff, 0, 0x40));
    CHECK(dst.p16(0) == 0x7fff);
    CHECK(dst.p16(11) == 0x7fff);
}

TEST_CASE("__copy_alpha15: the source rect picks the part, the destination still starts at its corner") {
    Buf dst(4, 4, 15), src(3, 3, 15);
    for (int i = 0; i < 9; i++) src.set16(i, (uint16_t)(i + 1));
    src.withAlpha(std::vector<uint8_t>(9, 0xff));
    src.c.rect = Rect{1, 1, 3, 3};
    CHECK(k::copyAlpha15(src.c, dst.c));
    // source pixels 4, 5, 7, 8 (values 5, 6, 8, 9) at the rect's corner 1,1 of the destination
    CHECK(dst.p16(5) == 5);
    CHECK(dst.p16(6) == 6);
    CHECK(dst.p16(9) == 8);
    CHECK(dst.p16(10) == 9);
    CHECK(dst.p16(0) == 0);
    // a negative size answers false, nothing drawn
    Buf d2(4, 4, 15);
    src.c.rect = Rect{2, 1, 1, 3};
    CHECK(!k::copyAlpha15(src.c, d2.c));
    // a zero size, which the dll's do-while would run near 2^32 times: nothing (strictCrash
    // under BLOOMOO_STRICT=1)
    Buf s0(0, 2, 15);
    s0.withAlpha({});
    CHECK(!k::copyAlpha15(s0.c, d2.c));
}

TEST_CASE("__copy_blend15 0x100b51a0 / __copy_alpha_blend15 0x100b4ef0: opacity, alpha * opacity >> 8") {
    Buf dst(2, 1, 15), src(2, 1, 15);
    src.set16(0, 0x7fff), src.set16(1, 0x7fff);
    CHECK(k::copyBlend15(src.c, dst.c, 0x80));
    CHECK(dst.p16(0) == 0x3def);
    CHECK(dst.p16(1) == 0x3def);
    Buf d0(2, 1, 15);
    CHECK(k::copyBlend15(src.c, d0.c, 0));
    CHECK(d0.p16(0) == 0);
    Buf d2(2, 1, 15);
    src.withAlpha({0xff, 0x01});
    CHECK(k::copyAlphaBlend15(src.c, d2.c, 0x80));
    CHECK(d2.p16(0) == k::blend15(0, 0x7fff, 0x7f));  // 0xff * 0x80 >> 8
    CHECK(d2.p16(1) == 0);                            // 1 * 0x80 >> 8 is 0: skipped
}

TEST_CASE("the 32 bit kernels: a 565 source through the conversion table") {
    k::prepareBppConversionTable(32);
    Buf dst(2, 2, 32), src(2, 1, 16);
    src.set16(0, 0xffff), src.set16(1, 0x1234);
    src.c.y = 1;
    CHECK(k::copyBpp32(src.c, dst.c));
    CHECK(dst.p32(0) == 0);
    CHECK(dst.p32(2) == 0xf8fcf8);
    CHECK(dst.p32(3) == 0x1044a0);
    Buf a(2, 1, 32);
    a.set32(0, 0xffffff), a.set32(1, 0xffffff);
    src.c.y = 0;
    src.withAlpha({0xff, 0x80});
    CHECK(k::copyAlpha32(src.c, a.c));
    CHECK(a.p32(0) == 0xf8fcf8);
    CHECK(a.p32(1) == k::blend32(0xffffff, 0x1234, 0x80));
    Buf b(2, 1, 32);
    CHECK(k::copyAlphaBlend32(src.c, b.c, 0x80));
    CHECK(b.p32(0) == k::blend32(0, 0xffff, 0x7f));
    CHECK(b.p32(1) == k::blend32(0, 0x1234, 0x40));
    Buf c(2, 1, 32);
    src.c.alpha = nullptr;
    CHECK(k::copyBlend32(src.c, c.c, 0x80));
    CHECK(c.p32(0) == 0x787878 + 0);  // 0xffff onto 0 at half
    CHECK(c.p32(1) == k::blend32(0, 0x1234, 0x80));
    // __copy_bpp32: no data or abs(h) + abs(w) of 0 answers false
    Buf e(0, 0, 16);
    CHECK(!k::copyBpp32(e.c, c.c));
    // absolute 0x100fa4a0: x * 3 for a negative x, so w = -1, h = 3 sums to 0: no picture
    CHECK(k::absolute(5) == 5);
    CHECK(k::absolute(-1) == -3);
    CHECK(k::absolute(-4) == -12);
    Buf n(1, 1, 16);
    n.c.w = -1;
    n.c.h = 3;
    CHECK(!k::copyBpp32(n.c, c.c));
}

TEST_CASE("__copy / __copy_alpha / __copy_blend: the kernel by the two depths") {
    k::prepareBppConversionTable(32);
    Buf s16(1, 1, 16), s15(1, 1, 15), d15(1, 1, 15), d24(1, 1, 24), d32(1, 1, 32), d16(1, 1, 16);
    s16.set16(0, 0xffff);
    s15.set16(0, 0x7fff);
    // 16 onto 16: the port's 16 bit kernels (gfx::blit)
    CHECK(!k::copy(s16.c, d16.c).has_value());
    CHECK(!k::copyAlpha(s16.c, d16.c).has_value());
    CHECK(!k::copyBlend(s16.c, d16.c, 0x80).has_value());
    CHECK(!k::copy(s15.c, d15.c).has_value());  // __copy_bpp15_16 for 15 as well
    // 24: __copy true with nothing copied, the other two false
    CHECK(*k::copy(s16.c, d24.c) == true);
    CHECK(*k::copyAlpha(s16.c, d24.c) == false);
    CHECK(*k::copyBlend(s16.c, d24.c, 0x80) == false);
    CHECK(d24.bytes == std::vector<uint8_t>(3, 0));
    // 32
    CHECK(*k::copy(s16.c, d32.c) == true);
    CHECK(d32.p32(0) == 0xf8fcf8);
    // 15 onto 16 (unequal, no 24 / 32): __copy false, the others true without a kernel
    CHECK(*k::copy(s15.c, d16.c) == false);
    CHECK(*k::copyAlpha(s15.c, d16.c) == true);
    CHECK(*k::copyBlend(s15.c, d16.c, 0x80) == true);
    // 15 onto 15 with alpha / without
    s15.withAlpha({0x80});
    CHECK(*k::copyAlpha(s15.c, d15.c) == true);
    CHECK(d15.p16(0) == 0x4210);
    Buf e15(1, 1, 15);
    CHECK(*k::copyBlend(s15.c, e15.c, 0xff) == true);
    CHECK(e15.p16(0) == k::blend15(0, 0x7fff, 0x7f));
    // a 32 bit kernel with no table reads through null: nothing here
    k::resetBppConversionTable();
    Buf f32(1, 1, 32);
    CHECK(*k::copy(s16.c, f32.c) == false);
    CHECK(f32.p32(0) == 0);
    k::prepareBppConversionTable(32);
}
