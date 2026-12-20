#pragma once
// the walk every 15 / 32 bit kernel shares (kernels.cpp, and riwc's own kernels further down kernels.cpp)
#include "gfx/kernels.h"
#include "gfx/wrap32.h"
#include "objects/behaviour.h"

#include <cstdint>
#include <cstring>

namespace bloomoo::gfx::kernels::walk {


using wrap32::mul32;

// the walk every kernel shares (the asm of __copy_alpha15 0x100b4380 and the rest): the source
// rect, when it has a size (x1 != x0 and y1 != y0), moves the start and gives the size and the
// row skip; the destination's rect then moves the start again by its x0 + y0 * that width (a
// source offset) and gives the size; the destination starts at the source rect's corner plus
// the source position, whether that rect was taken or not. rows and columns are do-while loops
struct Walk {
    int64_t so = 0, ao = 0, dof = 0;  // byte offsets: source pixels, alpha, destination
    int32_t cw = 0, ch = 0, skip = 0, drow = 0;
    int ps = 2, pd = 2;
};

inline Walk setup(const Canvas& s, const Canvas& d, int pd) {
    Walk k;
    k.ps = pixelSize(s.bpp);
    k.pd = pd;
    k.cw = s.w;
    k.ch = s.h;
    if (s.rect.x1 != s.rect.x0 && s.rect.y1 != s.rect.y0) {
        const int32_t off = s.rect.x0 + mul32(s.w, s.rect.y0);
        k.so += mul32(off, k.ps);
        k.ao += off;
        k.cw = s.rect.x1 - s.rect.x0;
        k.ch = s.rect.y1 - s.rect.y0;
        k.skip = mul32(s.w - k.cw, k.ps);
    }
    if (d.rect.x1 != d.rect.x0 && d.rect.y1 != d.rect.y0) {
        const int32_t off = d.rect.x0 + mul32(d.rect.y0, k.cw);
        k.so += mul32(off, k.ps);
        k.ao += off;
        k.cw = d.rect.x1 - d.rect.x0;
        k.ch = d.rect.y1 - d.rect.y0;
        k.skip += mul32(s.w - k.cw, k.ps);
    }
    k.dof = mul32(mul32(s.rect.y0 + s.y, d.w) + s.rect.x0 + s.x, pd);
    k.drow = mul32(d.w - k.cw, pd);
    return k;
}

// guards: a do-while over a size of 0 or below runs near 2^32 times, and a pixel outside the
// buffers is a read or write the dll makes into other memory. both draw nothing more here and
// stop under BLOOMOO_STRICT=1
inline bool sizeGuard(const Walk& k, const char* fn) {
    if (k.cw > 0 && k.ch > 0) return true;
    if (objects::strictMode()) objects::strictCrash(fn);
    return false;
}

inline bool inside(int64_t off, int n, size_t bytes) { return off >= 0 && off + n <= (int64_t)bytes; }

// Px(src pixel, alpha byte or 0, dst pointer); withAlpha: the alpha plane walks along
template <class Px>
bool run(const Canvas& s, Canvas& d, Walk k, bool withAlpha, const char* fn, Px px) {
    if (!sizeGuard(k, fn)) return false;
    int32_t rows = k.ch;
    do {
        int32_t n = k.cw;
        do {
            if (!inside(k.so, 2, s.dataBytes) || !inside(k.dof, k.pd, d.dataBytes) ||
                (withAlpha && !inside(k.ao, 1, s.alphaBytes))) {
                if (objects::strictMode()) objects::strictCrash(fn);
                return false;
            }
            uint16_t sp;
            std::memcpy(&sp, s.data + k.so, 2);
            px(sp, withAlpha ? s.alpha[k.ao] : (uint8_t)0, d.data + k.dof);
            k.so += k.ps;
            k.ao++;
            k.dof += k.pd;
        } while (--n != 0);
        k.so += k.skip;
        // shr eax, 1 of the byte skip: logical
        if (withAlpha) k.ao += (int64_t)((uint32_t)k.skip >> 1);
        k.dof += k.drow;
    } while (--rows != 0);
    return true;
}

inline uint16_t get16(const uint8_t* p) {
    uint16_t v;
    std::memcpy(&v, p, 2);
    return v;
}
inline void put16(uint8_t* p, uint16_t v) { std::memcpy(p, &v, 2); }
inline uint32_t get32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}
inline void put32(uint8_t* p, uint32_t v) { std::memcpy(p, &v, 4); }

inline bool tableGuard(const char* fn) {
    if (bppConversionTable()) return true;
    // a null table read
    if (objects::strictMode()) objects::strictCrash(fn);
    return false;
}


}
