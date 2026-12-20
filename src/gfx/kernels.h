#pragma once
// the dll's 15 and 32 bit drawing kernels (CGraphicsObject::__copy_*15 / *32) and the dispatch
// that picks them by the two depths (__copy, __copy_alpha, __copy_blend). N and W have the same
// code. the port draws a 16 bit screen (both exes ask for full screen 16 bit, 15 only when that
// fails; a 32 bit screen needs the `window` token on a 32 bit desktop): these are what the dll
// would run for the other depths, the 16 bit kernels stay gfx::blit
#include "gfx/surface.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace bloomoo::gfx::kernels {

// the dll's _canvas: +0 the pixels, +4 the alpha plane (one byte a pixel, null for none), +0xc
// the depth, +0x10 / +0x14 the position, +0x18 / +0x1c the size, +0x24..+0x30 a rect (x0 y0 x1
// y1). the sizes in bytes bound what the port lets a kernel touch
struct Canvas {
    uint8_t* data = nullptr;
    size_t dataBytes = 0;
    uint8_t* alpha = nullptr;
    size_t alphaBytes = 0;
    // +8, read only by riu's __copy_bpp1 0x100205e0 (null: false)
    const void* f8 = nullptr;
    int bpp = 16;
    int x = 0, y = 0, w = 0, h = 0;
    Rect rect;
};

// absolute N 0x100fa4a0 / W 0x100facf0 (`lea eax, [eax + eax*2]` for a negative x): x * 3, not -x.
// __copy_bpp15_16, __copy_bpp32, copyToCanvas and CXSize::AbsSum test absolute(h) + absolute(w)
// != 0; w = -1, h = 3 is no picture. the port's 16 bit paths (gfx::blit, copyToCanvas's ports)
// take their sizes from vectors, never negative, where the test is w + h != 0
int32_t absolute(int32_t x);

// CGraphicsObject::__get_pixel_size N 0x10002b2b (stub): 15 / 16 2, 24 3, 32 4, else 1
int pixelSize(int bpp);

// CSurface::prepareBppConversionTable N 0x10001929 (stub): only for 24 or 32 and only once, a
// 0x10000 entry table (DAT_1024b248) from a 565 pixel to 888: red << 8, green << 5, blue << 3
void prepareBppConversionTable(int bpp);
// CSurface::getBppConversionTable N 0x100d0150 / W 0x100d01d0: the table, null before a 24 or
// 32 bit CSurface made it
const uint32_t* bppConversionTable();
// tests: back to no table
void resetBppConversionTable();

// one channel of the inline-assembly kernels: ax = s + 0x100 - d (16 bit), the mul array word at
// (ax << 8) + a, plus d << 8 (16 bit), >> 8 (CGraphicsObject::__get_mul_array N 0x1000198d)
unsigned channel(unsigned d, unsigned s, unsigned a);

// the per pixel paths, exposed for tests
uint16_t alpha15(uint16_t d, uint16_t s, uint8_t a);       // __copy_alpha15
uint16_t blend15(uint16_t d, uint16_t s, uint8_t a);       // __copy_blend15 / __copy_alpha_blend15
uint32_t blend32(uint32_t d, uint16_t s, uint8_t a);       // __copy_alpha32's blend, __copy_blend32, alpha_blend32

// CGraphicsObject::__copy_alpha15 N 0x100b4380 / W 0x100b4d90
bool copyAlpha15(const Canvas& s, Canvas& d);
// CGraphicsObject::__copy_alpha32 N 0x100b4990 / W 0x100b53c0
bool copyAlpha32(const Canvas& s, Canvas& d);
// CGraphicsObject::__copy_alpha_blend15 N 0x100b4ef0 / W 0x100b5920
bool copyAlphaBlend15(const Canvas& s, Canvas& d, uint8_t opacity);
// CGraphicsObject::__copy_blend15 N 0x100b51a0 / W 0x100b5bd0
bool copyBlend15(const Canvas& s, Canvas& d, uint8_t opacity);
// CGraphicsObject::__copy_blend32 N 0x100b5950 / W 0x100b6380
bool copyBlend32(const Canvas& s, Canvas& d, uint8_t opacity);
// CGraphicsObject::__copy_alpha_blend32 N 0x100b5c00 / W 0x100b6630
bool copyAlphaBlend32(const Canvas& s, Canvas& d, uint8_t opacity);
// CGraphicsObject::__copy_bpp32 N 0x100b6180 / W 0x100b6bb0
bool copyBpp32(const Canvas& s, Canvas& d);

// the dispatch by the source and destination depths. nullopt where the dll takes a 16 bit
// kernel (or __copy_bpp15_16), which is gfx::blit's
// __copy N 0x100b6950 / W 0x100b7380
std::optional<bool> copy(const Canvas& s, Canvas& d);
// __copy_alpha N 0x100b4e60 / W 0x100b5890
std::optional<bool> copyAlpha(const Canvas& s, Canvas& d);
// __copy_blend N 0x100b5ef0 / W 0x100b6920
std::optional<bool> copyBlend(const Canvas& s, Canvas& d, uint8_t opacity);

}
