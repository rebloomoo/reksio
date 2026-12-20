// riu's kernels (kernels_riu.h), PIKLIB71.dll of RiU-piklib71
#include "gfx/kernels_riu.h"
#include "gfx/kernels_walk.h"

#include "engine/game_riwc.h"
#include "objects/behaviour.h"

#include <cstring>

namespace bloomoo::gfx::kernels {

using namespace walk;

namespace {

bool stop(const char* fn) {
    if (objects::strictMode()) objects::strictCrash(fn);
    return false;
}

}

bool copyBpp1Riu(const Canvas& s, Canvas&) { return s.f8 != nullptr && s.data != nullptr; }

bool copyBpp24Riu(const Canvas& s, Canvas& d) {
    static const char* const fn = "CGraphicsObject::__copy_bpp24 0x10020970";
    if (!s.data) return false;
    const int ps = pixelSize(s.bpp);
    Walk k = setup(s, d, ps);
    // the destination: (y * d.w + x) * pixel size of the source, no rect corner; a row d.w - ps * width bytes on
    k.dof = mul32(mul32(s.y, d.w) + s.x, ps);
    k.drow = d.w - mul32(ps, k.cw);
    // do-while over the rows; a row is width * 3 bytes (an odd byte, a word, then dwords)
    if (k.ch <= 0) return stop(fn);
    const int64_t row = (int64_t)(uint32_t)mul32(k.cw, 3);
    int32_t rows = k.ch;
    do {
        if (row > 0) {
            if (!inside(k.so, (int)row, s.dataBytes) || !inside(k.dof, (int)row, d.dataBytes)) return stop(fn);
            std::memmove(d.data + k.dof, s.data + k.so, (size_t)row);
        }
        k.so += row + k.skip;
        k.dof += row + k.drow;
    } while (--rows != 0);
    return true;
}

bool copyAlpha15Riu(const Canvas& s, Canvas& d) {
    Walk k = setup(s, d, pixelSize(s.bpp));
    // no size test before the loops (riwc's -1 < w && -1 < h): run's guard stops on 0 or below
    return run(s, d, k, true, "CGraphicsObject::__copy_alpha15 0x100213e0", [](uint16_t sp, uint8_t a, uint8_t* dp) {
        if (a == 0) return;
        if (a == 0xff) put16(dp, sp);
        else put16(dp, blend15(get16(dp), sp, a));
    });
}

std::optional<bool> copyRiu(const Canvas& s, Canvas& d) {
    switch (s.bpp) {
    case 1:
    case 2:
    case 4:
    case 8:
        return copyBpp1Riu(s, d);
    case 15:
    case 16:
        return std::nullopt;  // __copy_bpp15_16
    case 24:
        return copyBpp24Riu(s, d);
    default:
        return false;
    }
}

int getConvertCodeRiu(int from, int to) {
    switch (from) {
    case 15:
        switch (to) {
        case 8: return 1;
        case 15: return 0xf;
        case 16: return 2;
        case 24: return 3;
        case 32: return 4;
        default: return 0;
        }
    case 16:
        switch (to) {
        case 15: return 5;
        case 16: return 0xf;
        case 24: return 6;
        case 32: return 7;
        default: return 0;
        }
    case 24:
        switch (to) {
        case 15: return 9;
        case 16: return 10;
        case 24: return 0xf;
        case 32: return 0xb;
        default: return 0;
        }
    case 32:
        switch (to) {
        case 15: return 0xc;
        case 16: return 0xd;
        case 24: return 0xe;
        case 32: return 0xf;
        default: return 0;
        }
    default:
        return 0;
    }
}

namespace {

// the do-while over w * h pixels shared by the two 32 bit converts; px(pixel, index) writes one
template <class Px>
void convert32(const char* fn, const std::vector<uint32_t>& in, int w, int h, std::vector<uint16_t>& out, Px px) {
    const int32_t n = mul32(w, h);
    if (n <= 0) {
        stop(fn);
        return;
    }
    if ((size_t)n > in.size()) {
        stop(fn);
        return;
    }
    out.assign((size_t)n, 0);
    for (int32_t i = 0; i < n; i++)
        if (!px(in[(size_t)i], i)) return;
}

}

void convert32to16Riu(const std::vector<uint32_t>& in, int w, int h, std::vector<uint8_t>& alpha,
                      std::vector<uint16_t>& out) {
    static const char* const fn = "CGraphicsObject::_convert32to16 0x10017270";
    convert32(fn, in, w, h, out, [&](uint32_t p, int32_t i) {
        if ((size_t)i >= alpha.size()) return stop(fn);
        alpha[(size_t)i] = (uint8_t)~(uint8_t)(p >> 24);
        out[(size_t)i] = (uint16_t)(((p >> 8) & 0xf800) | ((p & 0xfc00) >> 5) | ((p & 0xf8) >> 3));
        return true;
    });
}

void convert32to15Riu(const std::vector<uint32_t>& in, int w, int h, std::vector<uint8_t>& alpha,
                      std::vector<uint16_t>& out) {
    static const char* const fn = "CGraphicsObject::_convert32to15 0x10017180 (the alpha past its w * h block)";
    const int64_t base = (int64_t)mul32(w, h);
    convert32(fn, in, w, h, out, [&](uint32_t p, int32_t i) {
        const int64_t at = base + i;
        if (at < 0 || at >= (int64_t)alpha.size()) return stop(fn);
        alpha[(size_t)at] = (uint8_t)(p >> 24);
        out[(size_t)i] = (uint16_t)(((p & 0xf80000) >> 9) | ((p & 0xf800) >> 6) | ((p & 0xf8) >> 3));
        return true;
    });
}

}
