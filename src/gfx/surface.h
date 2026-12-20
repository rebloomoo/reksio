#pragma once
// 16 bit rgb565 drawing surface and the CGraphicsObject blitters
#include "formats/image.h"

#include <cstdint>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace bloomoo::gfx {

struct Rect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // x1/y1 exclusive like CXRect
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    bool contains(int x, int y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
    Rect intersect(const Rect& o) const;
};

struct Surface {
    int w = 0, h = 0;
    std::vector<uint16_t> px;
    // a destination with an alpha channel (+0xb0, an IMAGE drawn into): blit then goes
    // through copyToCanvas. empty: none, like the screen and the background
    std::vector<uint8_t> alpha;
    // risp / riu __redraw's clip of an object to a refresh region (gfx/refreshregion_riwc_ric_riu_risp.cpp), in this
    // surface's coordinates: every blit into the surface keeps inside it while set. the dll sets the object's own
    // clipping rect to the region less its position, which its Redraw cuts the pixels to; the same pixels
    const Rect* regionClip = nullptr;
    void resize(int nw, int nh) {
        w = nw;
        h = nh;
        px.assign((size_t)w * h, 0);
    }
    void fill(uint16_t c) { std::fill(px.begin(), px.end(), c); }
};

// a canvas's background as SetBackground(CXString) drew it of a picture file, taken out of a canvas that drops it
// (Canvas::keepBkg): the file's vfs key and generation when it was read, and the surface's pixels
struct KeptBackground {
    std::string key;
    uint64_t gen = 0;
    int w = 0, h = 0;
    std::vector<uint16_t> px;
    explicit operator bool() const { return !key.empty(); }
};

// risp's CGraphicsObject::Redraw 0x100210a0 with +0x69 (autoClip, SetAutoClip 0x10002890) 0, which
// CGraphicsObject(CWindow*) 0x1001f950 leaves (XOR EBX at 0x1001f978) for every CImage: the copy is not cut to the
// destination's size (only the autoClip branch clamps to its Size), so a row that runs past the right edge goes on
// at the start of the next one (the destination's rows lie one after the other, 800 wide), one past the left edge
// ends the row before. rows outside the destination are not written here (the dll writes outside the surface)
void blitLinear(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect& clip);

// CGraphicsObject::redraw dispatch: opaque copy, per pixel alpha, or opacity blend.
// src is drawn with its top-left at (dx, dy); clip limits the source area (local coords)
void blit(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip = nullptr);

// the STATICFILTER ROTATE operation (body 0x100c06d0): a new bitmap holding the corners'
// extent, nearest source pixel by truncation, transparent where the source alpha is 0, an
// optional 2x2 box (SMOOTH 1). move is the Move the dll gives the image afterwards (old
// centre minus new half size), so the centre stays put
struct Rotated {
    formats::Bitmap bmp;
    int moveX = 0, moveY = 0;
};
// CGraphColorChannelFilter vtable 0x24 (N 0x100b6d60 / W 0x100b7790): each pixel anded with the
// mask of the channels named, picked by the window depth bpp: 16 R 0xf800, G 0x07c0 (green's low
// bit dropped); any other R 0x7c00, G 0x03c0; B 0x1f. alpha kept
formats::Bitmap colorChannelFilter(const formats::Bitmap& src, const std::string& channels, int bpp = 16);
Rotated rotateFilter(const formats::Bitmap& src, double degrees, int smooth);
// riu's ROTATE kernel 0x10026b70 (surface_riu.cpp): no SMOOTH, the x87's fsin / fcos
Rotated rotateFilterRiu(const formats::Bitmap& src, double degrees, int smooth);
// riwc's 0x10031d60 and ric's 0x1002d3f0 (one listing; gfx/rotate_riwc_ric.cpp): GameProfile::staticRotate
Rotated rotateFilterRiwcRic(const formats::Bitmap& src, double degrees);

// CGraphGrayScaleFilter vtable 0x24 (N 0x100b77e0 / W 0x100b8210): a copy of the data, then
// CGraphicsObject::ToGrayScale on it at depth bpp; alpha kept
formats::Bitmap grayScaleFilter(const formats::Bitmap& src, int bpp);
// CGraphBlurFilter vtable 0x24 (N 0x100b69d0 / W 0x100b7400): a box of size x size; alpha kept
formats::Bitmap blurFilter(const formats::Bitmap& src, int size, int bpp);
// CGraphNegativeFilter vtable 0x24 (N 0x100beef0 / W 0x100bef70): in place over clip (the
// image's GetClippingRect, x0 y0 x1 y1)
void negativeFilter(formats::Bitmap& b, const Rect& clip, int bpp);
// CGraphicsObject::displacementFilter (N 0x100bc4a0, stub 0x100043fe): pixel i takes the source at
// (pts[i].y + row) * w + pts[i].x + col when that index is in (0, w * h); withAlpha: a new alpha
// the same way, else the old alpha stays
formats::Bitmap displacementFilter(const formats::Bitmap& src, const std::vector<std::pair<int, int>>& pts,
                                   bool withAlpha);
// RANDOMJITTER's points (N 0x100bf0f0 / W 0x100bf170): x then y, each maxJitter / 2 - rand() %
// maxJitter, rand the running game's crt
std::vector<std::pair<int, int>> randomJitterPoints(int w, int h, int maxJitter, int (*rnd)());
// WAVES's points (N 0x100c1350 / W 0x100c13d0): x = offset, y = _ftol(_CIsin(col * density) *
// amplitude), the same for every row; fsin: riwc's 0x10032350, the fsin instruction for _CIsin
// (GameProfile::staticWavesFsin)
std::vector<std::pair<int, int>> wavesPoints(int w, int h, int amplitude, double density, int offset, bool fsin = false);
// the two kernels' points array against what they write: new[] of the box's w * h points of 8 bytes, the count
// one 32 bit imul used unsigned (N 0x100c13b5, 0x100bf155), then h rows of w points written
bool pointsPastArray(int32_t boxW, int32_t boxH, int32_t w, int32_t h);
// CGraphScaleFilter vtable 0x24 (N 0x100c10b0 / W 0x100c1130), smooth < 1: the nearest pixel,
// nw = _ftol(w * fx), nh = _ftol(h * fy); byCenter: Move((w - nw) / 2, (h - nh) / 2)
Rotated scaleFilter(const formats::Bitmap& src, double fx, double fy, bool byCenter);
// SMOOTH >= 1: 0x100c0dc0, devil's iluScale linked into the dll (gfx/ilu.h)
Rotated scaleSmoothFilter(const formats::Bitmap& src, double fx, double fy, bool byCenter, int smooth);

// CGraphicsObject::ToGrayScale 0x10001087 on +0x44 at depth bpp (15 or 16, else nothing)
void toGrayScale(Surface& s, int bpp);

// the individual paths, exposed for tests
uint16_t blendAlpha16(uint16_t dst, uint16_t src, uint8_t a);        // __copy_alpha16
// RiKN's __copy_alpha16 blend, which copyToCanvas (N 0x100b6330 = W 0x100b6d60) has in both dlls
uint16_t blendAlpha16Rikn(uint16_t dst, uint16_t src, uint8_t a);
uint16_t blendOpacity16(uint16_t dst, uint16_t src, uint8_t a);      // __copy_blend16 / alpha_blend16

}
