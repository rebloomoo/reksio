#pragma once
// CGraphicsObject functions where PIKLIB71.dll (RiU-piklib71) is not the other games', on the memory model of
// gfx/gobject.h (decompiles read with rea ghidra, job server u7). unreachable in riu: no reference but the export
// table and each other
#include "gfx/gobject.h"

#include <cstdint>

namespace bloomoo::gfx {

// putPixel(int, int, short, int) 0x10024ec0: depth 15 putPixel15, 16 putPixel16, any other nothing
void putPixelRiu(GraphicsObject& g, int32_t x, int32_t y, int16_t c, int32_t a);
// putPixel15 0x10024f10: the colour's channels times a, >> 8, at data + (pitch * y + x) * 2. no blend with the
// pixel there (riwc's has a fifth argument and blends with 0xff - a)
void putPixel15Riu(GraphicsObject& g, int32_t x, int32_t y, int16_t c, int32_t a);
// putPixel16 0x10024f80: the same for 565, red not masked after the >> 8
void putPixel16Riu(GraphicsObject& g, int32_t x, int32_t y, int16_t c, int32_t a);
// Scale2x 0x100262e0: w / 2 x h / 2 words, every second pixel of every second row; with an alpha plane a block
// of nh * nw is made and dropped (never stored); the old pixels and alpha are not deleted and the alpha
// pointer stays the old one (at the old size)
void scale2xRiu(GraphicsObject& g);

// __get_pixel_size 0x10020ac0: 8 1, 15 / 16 2, 24 3, any other (32 too) 0; __get_data_size 0x10020b20 that * w * h
int pixelSizeRiu(int bpp);
int32_t dataSizeRiu(int32_t w, int32_t h, int bpp);
// CGraphicsObject::__convert_bpp(char**, char**, CXSize, int, int, _palette**, bool) 0x10020d00 (listing, jump table
// 0x10020f94) on the heap model: by __get_convert_code (kernels_riu.h)
//   0: false;
//   1 (15 to 8): a block of the 8 bit data size, _convert24to8 0x100170b0: a 15 bit block made and filled by
//     _convert24to15 0x10017120 from the pixels read as 24 bit, _convert15to8 0x10017450 (*palette 0, an empty
//     loop, the block given back untouched), the 15 bit block deleted: the pixels become the untouched block;
//   2 (15 to 16) _convert15to16 0x10017350 / 5 (16 to 15) _convert16to15 0x10017400: in place, (w * h) >> 1 dwords;
//   3 (15 to 24) _convert15to24 0x100172f0 / 6 (16 to 24) _convert16to24 0x100173a0: a block of w * h * 3, the
//     inline asm's three stosb of ax (only the blue byte survives for 15; for 16 green's bit 5 lands in bit 7);
//   9 (24 to 15) / 10 (24 to 16): a block of the data size, _convert24to15 / _convert24to16 0x10017210 (a dword read
//     every 3 bytes);
//   12 (32 to 15) / 13 (32 to 16): alpha = a new w * h block (the old one let go), then a block of the data size,
//     _convert32to15 0x10017180 / _convert32to16 0x10017270;
//   4, 7, 11 and the rest: true, nothing done.
// the cases with a new block put it in data, and delete the old pixels when freeOld; true. every kernel is a
// do-while (or LOOP) over its count: 0 or below runs on (strictCrash, the guard stops there)
bool convertBppRiu(HeapPtr& data, HeapPtr& alpha, int32_t w, int32_t h, int from, int to, HeapPtr* palette,
                   bool freeOld);

}
