#include "gfx/kernels.h"
#include "gfx/kernels_walk.h"

#include "engine/game.h"
#include "objects/behaviour.h"

#include <cstring>
#include <memory>
#include "engine/game_riwc.h"

namespace bloomoo::gfx::kernels {

int32_t absolute(int32_t x) { return x < 0 ? (int32_t)((uint32_t)x * 3u) : x; }

// riwc 0x1002a7e0: 2 for every depth
int pixelSize(int bpp) {
    if (engine::game().pixelSizeAlways2) return 2;
    switch (bpp) {
    case 15:
    case 16: return 2;
    case 24: return 3;
    case 32: return 4;
    default: return 1;
    }
}

static std::unique_ptr<uint32_t[]>& table() {
    static std::unique_ptr<uint32_t[]> t;
    return t;
}

void prepareBppConversionTable(int bpp) {
    if (table() || (bpp != 24 && bpp != 32)) return;
    table().reset(new uint32_t[0x10000]);
    uint32_t i = 0;
    do {
        table()[i] = (((i & 0xf800) * 8 | (i & 0x7e0)) * 4 | (i & 0x1f)) * 8;
        i++;
    } while ((int)i < 0x10000);
}

const uint32_t* bppConversionTable() { return table().get(); }
void resetBppConversionTable() { table().reset(); }

// the mul array (__initialize_mul_array 0x10006073): row r, alpha a -> (r - 256) * a as int16
unsigned channel(unsigned d, unsigned s, unsigned a) {
    const uint16_t row = (uint16_t)(s + 0x100 - d);
    const uint16_t mul = (uint16_t)(int16_t)(((int)row - 256) * (int)a);
    return (uint16_t)(mul + (uint16_t)(d << 8)) >> 8;
}

uint16_t alpha15(uint16_t d, uint16_t s, uint8_t a) {
    // the 0 and 0xff tests are the walk's; each channel + 1 (inc ax), cmp ax, 0x1f / jle
    auto ch = [&](unsigned dd, unsigned ss) {
        unsigned v = (uint16_t)(channel(dd, ss, a) + 1);
        return (int16_t)v > 0x1f ? 0x1fu : v;
    };
    const unsigned b = ch(d & 0x1f, s & 0x1f) & 0x1f;
    const unsigned g = (ch((d & 0x3e0) >> 5, (s & 0x3e0) >> 5) << 5) & 0x3e0;
    const unsigned r = (ch((d & 0x7c00) >> 10, (s & 0x7c00) >> 10) << 10) & 0x7c00;
    return (uint16_t)(r | b | g);
}

uint16_t blend15(uint16_t d, uint16_t s, uint8_t a) {
    const unsigned b = channel(d & 0x1f, s & 0x1f, a) & 0x1f;
    const unsigned g = (channel((d & 0x3e0) >> 5, (s & 0x3e0) >> 5, a) << 5) & 0x3e0;
    const unsigned r = (channel((d & 0x7c00) >> 10, (s & 0x7c00) >> 10, a) << 10) & 0x7c00;
    return (uint16_t)(r | b | g);
}

uint32_t blend32(uint32_t d, uint16_t s, uint8_t a) {
    // the destination's top five bits of each byte against the 565 source's five (green's low
    // bit dropped: and 0x7e0, shr 6), packed back as 565 with green << 6, then the table
    const unsigned b = channel((d & 0xff) >> 3, s & 0x1f, a) & 0x1f;
    const unsigned g = (channel((d & 0xff00) >> 11, (s & 0x7e0) >> 6, a) << 6) & 0x7e0;
    const unsigned r = (channel((d & 0xff0000) >> 19, (unsigned)(s & 0xf800) >> 11, a) << 11) & 0xf800;
    return bppConversionTable()[(uint16_t)(r | b | g)];
}

using namespace walk;

bool copyAlpha15(const Canvas& s, Canvas& d) {
    Walk k = setup(s, d, pixelSize(s.bpp));
    // test / jl on the size: below 0 answers false
    if (k.cw < 0 || k.ch < 0) return false;
    return run(s, d, k, true, "CGraphicsObject::__copy_alpha15 0x100b4380", [](uint16_t sp, uint8_t a, uint8_t* dp) {
        if (a == 0) return;
        if (a == 0xff) put16(dp, sp);
        else put16(dp, alpha15(get16(dp), sp, a));
    });
}

bool copyAlpha32(const Canvas& s, Canvas& d) {
    const char* fn = "CGraphicsObject::__copy_alpha32 0x100b4990";
    Walk k = setup(s, d, pixelSize(d.bpp));
    if (k.cw < 0 || k.ch < 0) return false;
    if (!tableGuard(fn)) return false;
    return run(s, d, k, true, fn, [](uint16_t sp, uint8_t a, uint8_t* dp) {
        if (a == 0) return;
        // lodsw, the table, stosd
        if (a == 0xff) put32(dp, bppConversionTable()[sp]);
        else put32(dp, blend32(get32(dp), sp, a));
    });
}

bool copyAlphaBlend15(const Canvas& s, Canvas& d, uint8_t opacity) {
    Walk k = setup(s, d, pixelSize(s.bpp));
    return run(s, d, k, true, "CGraphicsObject::__copy_alpha_blend15 0x100b4ef0",
               [opacity](uint16_t sp, uint8_t a, uint8_t* dp) {
                   const uint8_t b = (uint8_t)(((unsigned)a * opacity) >> 8);
                   if (b != 0) put16(dp, blend15(get16(dp), sp, b));
               });
}

bool copyBlend15(const Canvas& s, Canvas& d, uint8_t opacity) {
    Walk k = setup(s, d, pixelSize(s.bpp));
    return run(s, d, k, false, "CGraphicsObject::__copy_blend15 0x100b51a0",
               [opacity](uint16_t sp, uint8_t, uint8_t* dp) {
                   if (opacity != 0) put16(dp, blend15(get16(dp), sp, opacity));
               });
}

bool copyBlend32(const Canvas& s, Canvas& d, uint8_t opacity) {
    const char* fn = "CGraphicsObject::__copy_blend32 0x100b5950";
    Walk k = setup(s, d, pixelSize(d.bpp));
    if (!tableGuard(fn)) return false;
    return run(s, d, k, false, fn, [opacity](uint16_t sp, uint8_t, uint8_t* dp) {
        if (opacity != 0) put32(dp, blend32(get32(dp), sp, opacity));
    });
}

bool copyAlphaBlend32(const Canvas& s, Canvas& d, uint8_t opacity) {
    const char* fn = "CGraphicsObject::__copy_alpha_blend32 0x100b5c00";
    Walk k = setup(s, d, pixelSize(d.bpp));
    if (!tableGuard(fn)) return false;
    return run(s, d, k, true, fn, [opacity](uint16_t sp, uint8_t a, uint8_t* dp) {
        const uint8_t b = (uint8_t)(((unsigned)a * opacity) >> 8);
        if (b != 0) put32(dp, blend32(get32(dp), sp, b));
    });
}

bool copyBpp32(const Canvas& s, Canvas& d) {
    const char* fn = "CGraphicsObject::__copy_bpp32 0x100b6180";
    // no data, or absolute(h) + absolute(w) of the whole source 0: false
    if (!s.data) return false;
    if ((int32_t)((uint32_t)absolute(s.h) + (uint32_t)absolute(s.w)) == 0) return false;
    Walk k = setup(s, d, pixelSize(d.bpp));
    if (!tableGuard(fn)) return false;
    return run(s, d, k, false, fn, [](uint16_t sp, uint8_t, uint8_t* dp) { put32(dp, bppConversionTable()[sp]); });
}

std::optional<bool> copy(const Canvas& s, Canvas& d) {
    const int a = s.bpp, b = d.bpp;
    if (a == b) {
        if ((unsigned)(a - 15) < 2) return std::nullopt;  // __copy_bpp15_16
        return false;
    }
    if ((a == 15 || a == 16) && b == 24) return true;  // nothing copied
    if ((a == 15 || a == 16) && b == 32) return copyBpp32(s, d);
    return false;
}

std::optional<bool> copyAlpha(const Canvas& s, Canvas& d) {
    const int a = s.bpp, b = d.bpp;
    if (a == b) {
        if (a == 15) return copyAlpha15(s, d);
        if (a == 16) return std::nullopt;  // __copy_alpha16
        return true;
    }
    if ((a == 15 || a == 16) && b == 24) return false;
    if ((a == 15 || a == 16) && b == 32) return copyAlpha32(s, d);
    return true;
}

std::optional<bool> copyBlend(const Canvas& s, Canvas& d, uint8_t opacity) {
    const int a = s.bpp, b = d.bpp;
    if (a == b) {
        if (a == 15) return s.alpha ? copyAlphaBlend15(s, d, opacity) : copyBlend15(s, d, opacity);
        if (a == 16) return std::nullopt;  // __copy_alpha_blend16 / __copy_blend16
        return true;
    }
    if ((a == 15 || a == 16) && b == 24) return false;
    if ((a == 15 || a == 16) && b == 32) return s.alpha ? copyAlphaBlend32(s, d, opacity) : copyBlend32(s, d, opacity);
    return true;
}

}

// ---- riwc and ric (PIKLIB8 decompiles the same as riwc's), from kernels_riwc.cpp ----
// riwc's 15 bit kernels, the depth dispatch and copyToCanvas (RiWC-Patched/BlooMooDLL.dll, decompile and listing read
// with rea ghidra). their callers are CGraphicsObject::redraw 0x1002f230's paths. riwc's game draws through
// gfx/surface.cpp's blitRiwc (16 bit pictures), which takes copyToCanvas's pixel step from here
// (copyToCanvasPixelRiwc); the 15 bit kernels and the depth dispatch are not reached (riwc's pictures are 16 bit).
// the shared kernels are kernels.cpp

namespace bloomoo::gfx::kernels {

using namespace walk;

// __copy_alpha15 0x1002a8f0: rikn's walk and its 0 / 0xff tests, but the blend has no + 1 and no clamp (no INC between
// the table add and the shr ax, 8 at 0x1002aa83 / 0x1002aac5 / 0x1002ab0b): the plain table blend, blend15
bool copyAlpha15Riwc(const Canvas& s, Canvas& d) {
    Walk k = setup(s, d, pixelSize(s.bpp));
    // (-1 < w) && (-1 < h), else false
    if (k.cw < 0 || k.ch < 0) return false;
    return run(s, d, k, true, "CGraphicsObject::__copy_alpha15 0x1002a8f0", [](uint16_t sp, uint8_t a, uint8_t* dp) {
        if (a == 0) return;
        if (a == 0xff) put16(dp, sp);
        else put16(dp, blend15(get16(dp), sp, a));
    });
}

// __copy 0x1002a8c0: the source depth only, 15 or 16 to __copy_bpp15_16 whatever the destination's (rikn wants
// the same depth, takes 24 as done and 32 to __copy_bpp32); any other false
std::optional<bool> copyRiwc(const Canvas& s, Canvas&) {
    if (s.bpp == 15 || s.bpp == 16) return std::nullopt;
    return false;
}

// __copy_alpha 0x1002af40: 15 __copy_alpha15 (riwc's), 16 __copy_alpha16, any other true; the destination's
// depth is not read
std::optional<bool> copyAlphaRiwc(const Canvas& s, Canvas& d) {
    if (s.bpp == 15) return copyAlpha15Riwc(s, d);
    if (s.bpp == 16) return std::nullopt;
    return true;
}

// __copy_blend 0x1002b830: 15 __copy_alpha_blend15 / __copy_blend15 by the source alpha (rikn's, the same code),
// 16 the 16 bit pair, any other true; the destination's depth is not read
std::optional<bool> copyBlendRiwc(const Canvas& s, Canvas& d, uint8_t opacity) {
    if (s.bpp == 15) return s.alpha ? copyAlphaBlend15(s, d, opacity) : copyBlend15(s, d, opacity);
    if (s.bpp == 16) return std::nullopt;
    return true;
}

// copyToCanvas 0x1002a350 (inline asm): no data, or absolute(h) + absolute(w) 0: false. the walk is the kernels'
// (the destination alpha moves with the destination pixels, one byte a pixel: + (row skip >> 1)). with a source
// alpha plane, by the source depth (0x1002a4c8): 16 the riwc __copy_alpha16 blend (blendAlpha16Riwc, green
// 0x7e0 >> 6, red 0xf700 >> 0xb), 15 the 555 table blend without + 1 and clamp (blend15), any other depth nothing; a
// pixel: alpha 0 skipped, 0xff copied and the destination alpha 0xff, else blended and the destination alpha + the
// source's, at most 0xff. rikn's copyToCanvas (+ 1, clamped) has a fourth case, onto destination alpha 0 a plain
// copy taking the source alpha: riwc has none. without a source alpha (0x1002a780): the rows copied as words
// (an odd one, then dwords: 2 bytes a pixel whatever the depth), then a second pass sets the destination alpha of
// every pixel to 0xff. true
// one pixel with a source alpha a != 0: 0xff copied and the destination alpha 0xff, else the depth's blend (16
// blendAlpha16Riwc, 15 blend15) and the destination alpha + a, at most 0xff. gfx/surface.cpp's blitRiwc takes it too
void copyToCanvasPixelRiwc(uint16_t& d, uint8_t& da, uint16_t s, uint8_t a, int bpp) {
    if (a == 0xff) {
        d = s;
        da = 0xff;
        return;
    }
    d = bpp == 16 ? blendAlpha16Riwc(d, s, a) : blend15(d, s, a);
    const unsigned t = (unsigned)da + a;
    da = (uint8_t)(t > 0xff ? 0xff : t);
}

bool copyToCanvasRiwc(const Canvas& s, Canvas& d) {
    static const char* const fn = "CGraphicsObject::copyToCanvas 0x1002a350";
    if (!s.data) return false;
    if ((int32_t)((uint32_t)absolute(s.h) + (uint32_t)absolute(s.w)) == 0) return false;
    const int ps = pixelSize(s.bpp);
    Walk k = setup(s, d, ps);
    // the destination alpha: the pixel index of the destination start, the row skip >> 1 (shr: logical)
    int64_t dao = k.dof / ps;
    const int64_t daRow = (int64_t)((uint32_t)k.drow >> 1);
    auto stop = [&]() {
        if (objects::strictMode()) objects::strictCrash(fn);
        return false;
    };
    if (s.alpha) {
        if (s.bpp != 15 && s.bpp != 16) return true;
        // the do-while loops: a size of 0 or below runs near 2^32 times
        if (!sizeGuard(k, fn)) return false;
        int32_t rows = k.ch;
        do {
            int32_t n = k.cw;
            do {
                if (!inside(k.ao, 1, s.alphaBytes)) return stop();
                const uint8_t a = s.alpha[k.ao];
                if (a != 0) {
                    if (!inside(k.so, 2, s.dataBytes) || !inside(k.dof, 2, d.dataBytes) || !d.alpha ||
                        !inside(dao, 1, d.alphaBytes))
                        return stop();
                    uint16_t dp = get16(d.data + k.dof);
                    copyToCanvasPixelRiwc(dp, d.alpha[dao], get16(s.data + k.so), a, s.bpp);
                    put16(d.data + k.dof, dp);
                }
                k.so += 2;
                k.ao++;
                k.dof += 2;
                dao++;
            } while (--n != 0);
            k.so += k.skip;
            k.ao += (int64_t)((uint32_t)k.skip >> 1);
            k.dof += k.drow;
            dao += daRow;
        } while (--rows != 0);
        return true;
    }
    // the pixels: cw words a row (rep movs: a width of 0 copies nothing, a negative one a count near 2^31), the
    // source skip and the destination row skip after each; the rows a do-while
    if (k.ch <= 0 || k.cw < 0) return stop();
    int64_t so = k.so, dof = k.dof;
    int32_t rows = k.ch;
    do {
        for (int32_t n = 0; n < k.cw; n++) {
            if (!inside(so, 2, s.dataBytes) || !inside(dof, 2, d.dataBytes)) return stop();
            std::memcpy(d.data + dof, s.data + so, 2);
            so += 2;
            dof += 2;
        }
        so += k.skip;
        dof += k.drow;
    } while (--rows != 0);
    // then the destination alpha of each of them 0xff
    rows = k.ch;
    do {
        for (int32_t n = 0; n < k.cw; n++) {
            if (!d.alpha || !inside(dao, 1, d.alphaBytes)) return stop();
            d.alpha[dao++] = 0xff;
        }
        dao += daRow;
    } while (--rows != 0);
    return true;
}

}
