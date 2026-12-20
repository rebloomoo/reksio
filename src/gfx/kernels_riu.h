#pragma once
// riu's drawing and depth kernels where PIKLIB71.dll (RiU-piklib71) is not the other games' (decompiles and listings
// read with rea ghidra, job server u7). none is reached in riu: its pictures are 16 bit on a 16 bit screen, so
// CGraphicsObject::Redraw 0x10025220 only takes __copy_bpp15_16 (gfx/surface_riu_risp.cpp's blitRiu);
#include "gfx/kernels.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace bloomoo::gfx::kernels {

// __copy 0x10020fd0: by the source depth only (jump table 0x10021054 / 0x10021070): 1, 2, 4 and 8 __copy_bpp1,
// 15 and 16 __copy_bpp15_16 (nullopt: gfx::blit's), 24 __copy_bpp24, any other false
std::optional<bool> copyRiu(const Canvas& s, Canvas& d);
// __copy_bpp1 0x100205e0 (also __copy_bpp2 / 4 / 8): nothing copied; false when +8 or the pixels are null
bool copyBpp1Riu(const Canvas& s, Canvas& d);
// __copy_bpp24 0x10020970: the pixels null: false. the kernels' walk with the source's pixel size (3) on both
// sides, but the destination starts at the source position only (no rect corner) and a row moves it by
// d.w - 3 * width bytes (the width not times the pixel size); each row width * 3 bytes; true
bool copyBpp24Riu(const Canvas& s, Canvas& d);
// __copy_alpha15 0x100213e0: riwc's (alpha 0 skipped, 0xff copied, else the plain table blend, blend15) without
// riwc's size test: a size of 0 or below runs the do-while loops on
bool copyAlpha15Riu(const Canvas& s, Canvas& d);

// __get_convert_code 0x10020b40 (jump tables 0x10020c2c..0x10020d00): from 15: to 8 1, 16 2, 24 3, 32 4, 15 0xf;
// from 16: 15 5, 24 6, 32 7, 16 0xf; from 24: 15 9, 16 10, 32 0xb, 24 0xf; from 32: 15 0xc, 16 0xd, 24 0xe,
// 32 0xf; any other 0
int getConvertCodeRiu(int from, int to);

// _convert32to16 0x10017270: w * h dword pixels (b, g, r, a) into 565 words, the alpha plane alpha[i] = ~a.
// a do-while over w * h: 0 or below runs on (strictCrash, nothing done)
void convert32to16Riu(const std::vector<uint32_t>& in, int w, int h, std::vector<uint8_t>& alpha,
                      std::vector<uint16_t>& out);
// _convert32to15 0x10017180: the same into 555, the alpha a (not inverted) at alpha[w * h + i]: past the w * h
// block __convert_bpp 0x10020d00 makes for it (strictCrash at the first byte outside alpha)
void convert32to15Riu(const std::vector<uint32_t>& in, int w, int h, std::vector<uint8_t>& alpha,
                      std::vector<uint16_t>& out);

}
