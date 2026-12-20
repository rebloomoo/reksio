#include "gfx/surface.h"

#include "gfx/wrap32.h"
#include "gfx/ilu.h"
#include "objects/msvcr80_sincos.h"
#include "objects/x87_math.h"

#include "engine/game.h"
#include "objects/behaviour.h"

#include <algorithm>
#include <cmath>
#include "engine/game_riwc.h"
#include "engine/runners_riwc_ric.h"
#include "formats/image.h"
#include "crt/msvcrt_xp.h"
#include <cstddef>
#include <vector>
#include <cstring>

namespace bloomoo::gfx {

Rect Rect::intersect(const Rect& o) const {
    Rect r{std::max(x0, o.x0), std::max(y0, o.y0), std::min(x1, o.x1), std::min(y1, o.y1)};
    if (r.empty()) return {};
    return r;
}

// mul table of __initialize_mul_array 0x10006073: row r, alpha a -> (r - 256) * a as int16
static inline uint16_t mulTerm(int diff, int a) { return (uint16_t)(int16_t)(diff * a); }

// one channel of __copy_blend16 0x10005029 / __copy_alpha_blend16 0x10001db1, no bias
static inline unsigned chanBlend(unsigned d, unsigned s, unsigned a) {
    uint16_t sum = (uint16_t)(mulTerm((int)s - (int)d, (int)a) + (uint16_t)(d * 256));
    return (unsigned)(sum >> 8);
}

// __copy_alpha16, the running game's (surface_<game>.cpp)
uint16_t blendAlpha16(uint16_t d, uint16_t s, uint8_t a) { return engine::game().blendAlpha16(d, s, a); }

uint16_t blendOpacity16(uint16_t d, uint16_t s, uint8_t a) {
    if (a == 0) return d;
    unsigned g = (d & 0x7e0) >> 5;
    unsigned r = chanBlend(d >> 11, s >> 11, a);
    unsigned b = chanBlend(d & 0x1f, s & 0x1f, a);
    unsigned gg = chanBlend(g, (s & 0x7e0) >> 5, a);
    return (uint16_t)((r << 11) | (b & 0x1f) | ((gg & 0x3f) << 5));
}

// CGraphicsObject::ToGrayScale 0x100bb310: from the last pixel down to index 1 as a do-while, so
// pixel 0 keeps its colour; each becomes the truncated mean of its three channels (16 bit: green's
// top five bits) put back in all three, green's low bit 0. no data does nothing; one pixel runs on
// below index 0
void toGrayScale(Surface& s, int bpp) {
    if (s.px.empty() || (bpp != 15 && bpp != 16)) return;
    int i = (int)s.px.size() - 1;
    if (i < 1) {
        if (objects::strictMode()) objects::strictCrash("CGraphicsObject::ToGrayScale 0x100bb310");
        return;
    }
    do {
        uint16_t p = s.px[(size_t)i];
        uint16_t g;
        if (bpp == 15) {
            g = (uint16_t)(((p & 0x1f) + ((p & 0x3e0) >> 5) + ((p & 0x7c00) >> 10)) / 3);
            s.px[(size_t)i] = (uint16_t)(g | g << 5 | g << 10);
        } else {
            g = (uint16_t)(((p & 0x1f) + ((p & 0x7e0) >> 6) + (p >> 11)) / 3);
            s.px[(size_t)i] = (uint16_t)(g | g << 6 | g << 11);
        }
        i--;
    } while (i != 0);
}

// the loop is surface_blit.inl, instantiated with the game's __copy_alpha16 in surface_<game>.cpp
void blit(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip) {
    if (dst.regionClip) {
        // the source part inside the region; nothing of it there: nothing drawn (the kernels take an empty clip
        // for none)
        Rect a{0, 0, src.w, src.h};
        if (clip && !clip->empty()) a = a.intersect(*clip);
        const Rect& g = *dst.regionClip;
        a = a.intersect(Rect{g.x0 - dx, g.y0 - dy, g.x1 - dx, g.y1 - dy});
        if (a.empty()) return;
        engine::game().blit(dst, src, dx, dy, opacity, &a);
        return;
    }
    engine::game().blit(dst, src, dx, dy, opacity, clip);
}

void blitLinear(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect& clip) {
    Rect a = Rect{0, 0, src.w, src.h}.intersect(clip);
    if (dst.regionClip) {
        const Rect& g = *dst.regionClip;
        a = a.intersect(Rect{g.x0 - dx, g.y0 - dy, g.x1 - dx, g.y1 - dy});
    }
    if (a.empty() || dst.w <= 0) return;
    const Rect* keep = dst.regionClip;
    dst.regionClip = nullptr;
    // each source row in the pieces that land in one destination row: x taken modulo the width, the row moved by
    // the whole widths it passed
    for (int sy = a.y0; sy < a.y1; sy++) {
        int sx = a.x0;
        while (sx < a.x1) {
            const long lx = (long)dx + sx;
            const long shift = lx >= 0 ? lx / dst.w : -((-lx + dst.w - 1) / dst.w);
            const int x0 = (int)(lx - shift * dst.w);
            const int n = std::min(a.x1 - sx, dst.w - x0);
            const int row = dy + sy + (int)shift;
            if (row >= 0 && row < dst.h) {
                const Rect piece{sx, sy, sx + n, sy + 1};
                engine::game().blit(dst, src, dx - (int)shift * dst.w, dy + (int)shift, opacity, &piece);
            }
            sx += n;
        }
    }
    dst.regionClip = keep;
}

// FUN_100c06d0 (the ROTATE filter's vtable 0x24). the dll runs this on x87 at double
// precision; every product and sum below keeps the order of the assembly, and contraction
// into fma would change the last bits, so it is off. FUN_1015b1c0 (_ftol2) truncates
formats::Bitmap colorChannelFilter(const formats::Bitmap& src, const std::string& channels, int bpp) {
    // (-(bpp != 16) & 0x8400) - 0x800 and (-(bpp != 16) & 0xfc00) + 0x7c0, as 16 bit words
    uint16_t mask = 0;
    if (channels.find('R') != std::string::npos) mask = bpp == 16 ? 0xf800 : 0x7c00;
    if (channels.find('G') != std::string::npos) mask |= bpp == 16 ? 0x07c0 : 0x03c0;
    if (channels.find('B') != std::string::npos) mask |= 0x001f;
    formats::Bitmap out = src;
    for (uint16_t& p : out.px) p &= mask;
    return out;
}

formats::Bitmap grayScaleFilter(const formats::Bitmap& src, int bpp) {
    // a new w * h buffer, memcpy of the data (null data: memcpy from null)
    if (src.px.empty() && src.w * src.h > 0 && objects::strictMode())
        objects::strictCrash("GRAYSCALE filter 0x100b77e0 (memcpy from null data)");
    Surface s;
    s.w = src.w;
    s.h = src.h;
    s.px = src.px;
    toGrayScale(s, bpp);
    formats::Bitmap out = src;
    out.px = std::move(s.px);
    return out;
}

// the box: rows r .. h - r - 1 and columns r .. w - r - 1 (r = size / 2), each the mean of its
// channel with the mean of the others in the box (size * size - 1 of them). the border of the
// new[] buffer is never written: the dll leaves the heap's bytes there, here 0
formats::Bitmap blurFilter(const formats::Bitmap& src, int size, int bpp) {
    const int w = src.w, h = src.h;
    const int r = size / 2;
    const int div = size * size - 1;
    const int shift = (bpp == 16) + 10;
    const uint16_t gmask = bpp == 16 ? 0x7e0 : 0x3e0;
    const int rmask = (int16_t)(bpp == 16 ? 0xf800 : 0x7c00);  // movsx of the word
    const uint16_t g5 = (uint16_t)((int16_t)gmask >> 5);
    const uint16_t gc = (uint16_t)((g5 & 0x7ff) << 4);
    formats::Bitmap out = src;
    out.px.assign((size_t)std::max(0, w) * (size_t)std::max(0, h), 0);
    const uint16_t* p = src.px.data();
    if (r < 0 && r < w - r && r < h - r) {
        // a negative SIZE reads before the data
        if (objects::strictMode()) objects::strictCrash("BLUR filter 0x100b69d0 (negative SIZE)");
        return src;
    }
    for (int y = r; y < h - r; y++) {
        for (int x = r; x < w - r; x++) {
            uint32_t red = 0, blue = 0;
            uint16_t green = 0;
            const uint16_t c = p[y * w + x];
            for (int yy = y - r; yy <= y + r; yy++)
                for (int xx = x - r; xx <= x + r; xx++) {
                    if (yy == y && xx == x) continue;
                    const uint16_t q = p[yy * w + xx];
                    green = (uint16_t)(green + (uint16_t)((q >> 5) & g5));
                    red += (uint32_t)((int)(q & rmask) >> shift);
                    blue += q & 0x1f;
                }
            if (div == 0) {
                // idiv by size * size - 1 = 0 (SIZE 1)
                if (objects::strictMode()) objects::strictCrash("BLUR filter 0x100b69d0 (divide by zero, SIZE 1)");
                return src;
            }
            uint16_t bp = (uint16_t)((int)(c & rmask) >> shift);
            bp = (uint16_t)(bp + (uint16_t)((int)(uint16_t)red / div));
            const int ga = (int)green / div;
            const uint16_t dx = (uint16_t)((uint16_t)(c >> 1) & gc);
            bp = (uint16_t)(bp >> 1);
            bp = (uint16_t)(bp << shift);
            uint16_t ax = (uint16_t)((uint16_t)(ga << 4) + dx);
            ax = (uint16_t)(ax & gmask & 0xffe0);
            bp |= ax;
            uint16_t bl = (uint16_t)((int)(uint16_t)blue / div);
            bl = (uint16_t)(bl + (c & 0x1f));
            bl = (uint16_t)(bl >> 1);
            bp |= bl;
            out.px[(size_t)y * w + x] = bp;
        }
    }
    return out;
}

void negativeFilter(formats::Bitmap& b, const Rect& clipRect, int bpp) {
    const int w = b.w, h = b.h;
    const int shift = 10 + (bpp == 16);
    const uint16_t rmask = (uint16_t)(0x1f << shift);
    const uint16_t gmask = bpp == 16 ? 0x7c0 : 0x3c0;
    int x0 = clipRect.x0, y0 = clipRect.y0, x1 = clipRect.x1, y1 = clipRect.y1;
    // no width or no height: x over the whole width, y from the clip's top to the height
    if (x1 == x0 || y1 == y0) {
        x0 = 0;
        x1 = w;
        y1 = h;
    }
    if (y0 >= y1) return;
    if (!b.hasAlpha() && x0 < x1) {
        // the alpha is read without a null test
        if (objects::strictMode()) objects::strictCrash("NEGATIVE filter 0x100beef0 (no alpha)");
        return;
    }
    int i = y0 * w + x0;
    const int skip = w - x1 + x0;
    for (int y = y0; y < y1; y++) {
        if (x0 < x1)
            for (int x = x0; x < x1; x++, i++) {
                if (i < 0 || (size_t)i >= b.px.size()) {
                    if (objects::strictMode()) objects::strictCrash("NEGATIVE filter 0x100beef0 (clip past the image)");
                    return;
                }
                if (b.alpha[(size_t)i] == 0) continue;
                const uint16_t p = b.px[(size_t)i];
                uint16_t g = (uint16_t)((uint16_t)(p >> 5) & (uint16_t)(gmask >> 5));
                g = (uint16_t)(0xff - g);
                g = (uint16_t)((uint16_t)(g << 5) & gmask);
                uint16_t rr = (uint16_t)((uint16_t)(p & rmask) >> shift);
                rr = (uint16_t)(0xff - rr);
                rr = (uint16_t)((uint16_t)(rr << shift) & rmask);
                const uint16_t bl = (uint16_t)((uint8_t)(0xff - (uint8_t)p) & 0x1f);
                b.px[(size_t)i] = (uint16_t)(g | rr | bl);
            }
        i += skip;
    }
}

formats::Bitmap displacementFilter(const formats::Bitmap& src, const std::vector<std::pair<int, int>>& pts,
                                   bool withAlpha) {
    const int w = src.w, h = src.h;
    const int n = w * h;
    formats::Bitmap out;
    out.w = w;
    out.h = h;
    // new[] w * h words: what no source index reaches keeps the heap's bytes, here 0
    out.px.assign((size_t)std::max(0, n), 0);
    if (withAlpha) {
        if (!src.hasAlpha() && n > 0) {
            if (objects::strictMode()) objects::strictCrash("displacementFilter 0x100bc4a0 (no alpha)");
            out.alpha.assign((size_t)n, 0);
        } else {
            out.alpha.assign((size_t)std::max(0, n), 0);
        }
    } else {
        out.alpha = src.alpha;
    }
    int i = 0;
    for (int row = 0; row < h; row++)
        for (int col = 0; col < w; col++, i++) {
            const int idx = (pts[(size_t)i].second + row) * w + pts[(size_t)i].first + col;
            if (withAlpha && src.hasAlpha()) out.alpha[(size_t)i] = src.alpha[(size_t)i];
            if (idx > 0 && idx < n) {
                out.px[(size_t)i] = src.px[(size_t)idx];
                if (withAlpha && src.hasAlpha()) out.alpha[(size_t)i] = src.alpha[(size_t)idx];
            }
        }
    return out;
}

std::vector<std::pair<int, int>> randomJitterPoints(int w, int h, int maxJitter, int (*rnd)()) {
    std::vector<std::pair<int, int>> pts;
    if (w <= 0 || h <= 0) return pts;
    if (maxJitter == 0) {
        // idiv by MAXJITTER 0
        if (objects::strictMode()) objects::strictCrash("RANDOMJITTER filter 0x100bf0f0 (divide by zero)");
        pts.assign((size_t)w * h, {0, 0});
        return pts;
    }
    pts.reserve((size_t)w * h);
    const int half = maxJitter / 2;
    for (int row = 0; row < h; row++)
        for (int col = 0; col < w; col++) {
            const int x = half - rnd() % maxJitter;
            const int y = half - rnd() % maxJitter;
            pts.push_back({x, y});
        }
    return pts;
}

std::vector<std::pair<int, int>> wavesPoints(int w, int h, int amplitude, double density, int offset, bool fsin) {
#ifdef __clang__
#pragma clang fp contract(off)
#endif
    std::vector<std::pair<int, int>> pts;
    if (w <= 0 || h <= 0) return pts;
    pts.reserve((size_t)w * h);
    for (int row = 0; row < h; row++)
        for (int col = 0; col < w; col++) {
            // fild col; fmul density; _CIsin; fimul amplitude; _ftol2. riwc 0x10032350 = ric 0x1002d9a0 (fsin): the
            // fsin instruction on the register, then fimul and msvcrt's _ftol (the low half of a qword fistp)
            const double arg = objects::x87::fmul((double)col, density);
            const objects::x87::DD s =
                fsin ? engine::fsinFcos(arg, false)
                     : objects::msvcr80::sinEntry(arg, objects::x87::nowMxcsr(), objects::x87::nowCw());
            const objects::x87::DD m = objects::x87::atPrecision(objects::x87::mul(s, {(double)amplitude, 0.0}),
                                                                 objects::x87::nowCw());
            pts.push_back({offset, fsin ? riwc::crt::ftol(m.h + m.l) : objects::x87::ftol(m.h + m.l)});
        }
    return pts;
}

bool pointsPastArray(int32_t boxW, int32_t boxH, int32_t w, int32_t h) {
    const uint32_t count = (uint32_t)wrap32::mul32(boxH, boxW);
    return wrap32::newArrayOverflows(count, 8) || wrap32::loopCount(h, w) > (int64_t)count;
}

Rotated scaleFilter(const formats::Bitmap& src, double fx, double fy, bool byCenter) {
#ifdef __clang__
#pragma clang fp contract(off)
#endif
    using objects::x87::fdiv;
    using objects::x87::fmul;
    using objects::x87::ftol;
    const int w = src.w, h = src.h;
    const int nw = ftol(fmul((double)w, fx)), nh = ftol(fmul(fy, (double)h));
    Rotated out;
    out.bmp.w = nw;
    out.bmp.h = nh;
    const size_t n = (size_t)std::max(0, nw) * (size_t)std::max(0, nh);
    out.bmp.px.assign(n, 0);
    out.bmp.alpha.assign(n, 0);
    size_t o = 0;
    for (int y = 0; y < nh; y++) {
        const int sy = ftol(fdiv((double)y, fy));
        for (int x = 0; x < nw; x++, o++) {
            const int sx = ftol(fdiv((double)x, fx));
            // imul by the width, add, 32 bit (N 0x100c11e4)
            const int32_t si = wrap32::add32(wrap32::mul32(sy, w), sx);
            if (si < 0 || (size_t)si >= src.px.size()) {
                if (objects::strictMode()) objects::strictCrash("SCALE filter 0x100c10b0 (source past the image)");
                continue;
            }
            out.bmp.px[o] = src.px[(size_t)si];
            // the alpha is read without a null test
            if (!src.hasAlpha()) {
                if (objects::strictMode()) objects::strictCrash("SCALE filter 0x100c10b0 (no alpha)");
                continue;
            }
            out.bmp.alpha[o] = src.alpha[(size_t)si];
        }
    }
    if (byCenter) {
        out.moveX = (w - nw) / 2;
        out.moveY = (h - nh) / 2;
    }
    return out;
}

// SCALE's SMOOTH >= 1 branch of 0x100c10b0: the same sizes, 0x100c0dc0 (gfx/ilu.cpp) for the pixels, its alpha null
// when the image has none, then the same BYCENTER move
Rotated scaleSmoothFilter(const formats::Bitmap& src, double fx, double fy, bool byCenter, int smooth) {
#ifdef __clang__
#pragma clang fp contract(off)
#endif
    using objects::x87::fmul;
    using objects::x87::ftol;
    const int w = src.w, h = src.h;
    const int nw = ftol(fmul((double)w, fx)), nh = ftol(fmul(fy, (double)h));
    Rotated out;
    out.bmp = ilu::smoothScale(src, nw, nh, smooth);
    if (byCenter) {
        out.moveX = (w - nw) / 2;
        out.moveY = (h - nh) / 2;
    }
    return out;
}

Rotated rotateFilter(const formats::Bitmap& src, double degrees, int smooth) {
#ifdef __clang__
#pragma clang fp contract(off)
#endif
    Rotated out;
    const int w = src.w, h = src.h;
    // angle * -3.141582 / 180 (0x1019c5a0 is the dll's own pi)
    // at 24 bits under a newton step: ANNRAKIETA's ONSIGNAL^TRANSFORM links FLTROT (BFITMP105) inside one. the sine and
    // cosine are _CIsin and _CIcos, stored as doubles whatever the precision. the game profile has each game's
    using objects::x87::fadd;
    using objects::x87::fdiv;
    using objects::x87::fmul;
    using objects::x87::fsub;
    double r = fmul(degrees, -3.141582);
    r = fdiv(r, 180.0);
    // msvcr80's _CIsin and _CIcos through the thunks, each stored as a double: rikn 0x100c0713 and
    // 0x100c0720, rikwa 0x100c0793 and 0x100c07a0, the argument made a double by the fst before them
    const double s = objects::msvcr80::fstDouble(objects::msvcr80::sinEntry(r, objects::x87::nowMxcsr(), objects::x87::nowCw()));
    const double c = objects::msvcr80::fstDouble(objects::msvcr80::cosEntry(r, objects::x87::nowMxcsr(), objects::x87::nowCw()));
    const int cx = w / 2, cy = h / 2;  // getCenterPoint 0x100035a3
    const double ncx = (double)-cx, ncy = (double)-cy;
    const double x1 = (double)(w - cx), y1 = (double)(h - cy);
    // the corners about the centre: x' = x c - y s, y' = x s + y c
    const double ncxc = fmul(ncx, c), ncys = fmul(ncy, s), ncyc = fmul(ncy, c), ncxs = fmul(ncx, s);
    const double a = fsub(ncxc, ncys);
    const double b = fadd(ncxs, ncyc);
    const double x1c = fmul(x1, c), y1s = fmul(y1, s), y1c = fmul(y1, c), x1s = fmul(x1, s);
    const double cc = fsub(x1c, y1s);
    const double d = fadd(x1s, y1c);
    const double e = fsub(x1c, ncys);
    const double f = fadd(ncyc, x1s);
    const double g = fsub(ncxc, y1s);
    const double hh = fadd(ncxs, y1c);
    const int t1 = std::abs((int)fsub(g, e)), t2 = std::abs((int)fsub(cc, a));
    const int W = t2 > t1 ? t2 : t1;
    const int t3 = std::abs((int)fsub(hh, f)), t4 = std::abs((int)fsub(d, b));
    const int H = t4 > t3 ? t4 : t3;
    const bool alpha = src.hasAlpha();
    out.bmp.w = W;
    out.bmp.h = H;
    out.bmp.px.assign((size_t)W * (size_t)H, 0);
    if (alpha) out.bmp.alpha.assign(out.bmp.px.size(), 0);
    const int w2 = w / 2, h2 = h / 2, W2 = W / 2, H2 = H / 2;
    // column by column, top to bottom
    for (int ix = 0; ix < W; ix++) {
        const double x0 = (double)(ix - W2);
        const double cx0 = fmul(c, x0), sx0 = fmul(x0, s);
        for (int iy = 0; iy < H; iy++) {
            const double y = (double)(iy - H2);
            const int sx = (int)fadd(fsub(cx0, fmul(y, s)), (double)w2);
            const int sy = (int)fadd(fadd(fmul(y, c), sx0), (double)h2);
            if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
            const size_t si = (size_t)sy * w + sx;
            if (alpha && src.alpha[si] == 0) continue;
            const size_t di = (size_t)iy * W + ix;
            out.bmp.px[di] = src.px[si];
            if (alpha) out.bmp.alpha[di] = src.alpha[si];
        }
    }
    if (smooth == 1) {
        // in place: each pixel becomes the truncated mean of itself and its right, lower and
        // lower right neighbours. without an alpha channel the dll reads one through null
        if (!alpha && objects::strictMode()) objects::strictCrash("ROTATE filter FUN_100c06d0 (SMOOTH without alpha)");
        for (int row = 0; row + 1 < H; row++) {
            uint16_t* cur = &out.bmp.px[(size_t)row * W];
            const uint16_t* nxt = cur + W;
            for (int col = 0; col + 1 < W; col++) {
                const unsigned p[4] = {cur[col], cur[col + 1], nxt[col], nxt[col + 1]};
                unsigned blue = 0, red = 0, green = 0;
                for (unsigned q : p) {
                    blue += q & 0x1f;
                    red += (q >> 2) & 0x3e00;
                    green += (q >> 2) & 0x1f8;
                }
                cur[col] = (uint16_t)((blue >> 2) | (red & 0xf800) | (green & ~0x1fu));
                if (alpha) {
                    uint8_t* ac = &out.bmp.alpha[(size_t)row * W];
                    const uint8_t* an = ac + W;
                    ac[col] = (uint8_t)((an[col + 1] + an[col] + ac[col] + ac[col + 1]) >> 2);
                }
            }
        }
    }
    out.moveX = cx - W2;
    out.moveY = cy - H2;
    return out;
}

// RiKN's __copy_alpha16 blend, also what rikwa's blit (surface_blit.inl) and CImage's redraw take: built for
// every game, so a build without rikn has it too
// one channel of __copy_alpha16 0x10001249 (RiKN): ((dst*256 + (src-dst)*a) >> 8) + 1, clamped
static inline unsigned chanAlpha(unsigned d, unsigned s, unsigned a, unsigned max) {
    uint16_t sum = (uint16_t)(mulTerm((int)s - (int)d, (int)a) + (uint16_t)(d * 256));
    unsigned v = (unsigned)(sum >> 8) + 1;
    return v > max ? max : v;
}

uint16_t blendAlpha16Rikn(uint16_t d, uint16_t s, uint8_t a) {
    if (a == 0) return d;
    if (a == 0xff) return s;
    unsigned b = chanAlpha(d & 0x1f, s & 0x1f, a, 0x1f);
    unsigned g = chanAlpha((d & 0x7e0) >> 5, (s & 0x7e0) >> 5, a, 0x3f);
    unsigned r = chanAlpha(d >> 11, s >> 11, a, 0x1f);
    return (uint16_t)(r << 11 | (b & 0x1f) | (g & 0x3f) << 5);
}

}

// ---- riwc and ric (PIKLIB8 decompiles the same as riwc's), from surface_riwc.cpp ----
// riwc's __copy_alpha16 0x1002ab60 and the blends (RiWC-Patched/BlooMooDLL.dll, decompile and listing read);
// CGraphicsObject::Scale, ric's too, is gfx/scale_riwc_ric.cpp

namespace bloomoo::gfx {

// __copy_alpha16 0x1002ab60 of RiWC's dll: 0 leaves the pixel, 0xff copies it, otherwise each channel
// goes through the mul table (row (src - dst) + 0x100, the table of __initialize_mul_array 0x1002fd20
// being (row - 256) * alpha as a word): ((table + dst * 256) & 0xffff) >> 8, no +1 and no clamp as
// RiKN's has. green is read with 0x7e0 >> 6 and written << 6 & 0x7e0, red with 0xf700 >> 0xb and
// written << 0xb & 0xf700 (0x1002ad06..0x1002ad87), so their low bits are lost
static inline unsigned chanRiwc(unsigned d, unsigned s, unsigned a) {
    uint16_t term = (uint16_t)(((int)s - (int)d) * (int)a);
    return (uint16_t)(term + (uint16_t)(d << 8)) >> 8;
}

uint16_t blendAlpha16Riwc(uint16_t d, uint16_t s, uint8_t a) {
    if (a == 0) return d;
    if (a == 0xff) return s;
    unsigned b = chanRiwc(d & 0x1f, s & 0x1f, a) & 0x1f;
    unsigned g = chanRiwc((d & 0x7e0) >> 6, (s & 0x7e0) >> 6, a) << 6 & 0x7e0;
    unsigned r = chanRiwc((d & 0xf700) >> 0xb, (s & 0xf700) >> 0xb, a) << 0xb & 0xf700;
    return (uint16_t)(r | b | g);
}

// __copy_blend16 0x1002b620 / __copy_alpha_blend16 0x1002b3d0 (the opacity, or alpha * opacity >> 8, as a): blue
// and green as rikn's (green 0x7e0 >> 5 and back << 5 & 0x7e0), red read with 0xf700 >> 0xb and written << 0xb &
// 0xf700 (0x1002b7c7..0x1002b7fe, 0x1002b5ab..0x1002b5e2): red's low bit is lost. rikn reads red as >> 0xb.
// reached in riwc through CGraphicsObject::redraw 0x1002f230 at an opacity below 0xff (blitRiwc, below)
uint16_t blendOpacity16Riwc(uint16_t d, uint16_t s, uint8_t a) {
    if (a == 0) return d;
    unsigned b = chanRiwc(d & 0x1f, s & 0x1f, a) & 0x1f;
    unsigned g = chanRiwc((d & 0x7e0) >> 5, (s & 0x7e0) >> 5, a) << 5 & 0x7e0;
    unsigned r = chanRiwc((d & 0xf700) >> 0xb, (s & 0xf700) >> 0xb, a) << 0xb & 0xf700;
    return (uint16_t)(r | b | g);
}

// CGraphicsObject::ToGrayScale 0x10030200: rikn's (from the last pixel down to index 1, the mean of the three
// channels into all three), but a 16 bit pixel's red read as (p & 0xf700) >> 0xb, its low bit dropped; rikn takes
// p >> 0xb. unreachable in riwc (no reached function names it)
void toGrayScaleRiwc(Surface& s, int bpp) {
    if (s.px.empty() || (bpp != 15 && bpp != 16)) return;
    int i = (int)s.px.size() - 1;
    if (i < 1) {
        if (objects::strictMode()) objects::strictCrash("CGraphicsObject::ToGrayScale 0x10030200");
        return;
    }
    do {
        uint16_t p = s.px[(size_t)i];
        uint16_t g;
        if (bpp == 15) {
            g = (uint16_t)(((p & 0x1f) + ((p & 0x3e0) >> 5) + ((p & 0x7c00) >> 10)) / 3);
            s.px[(size_t)i] = (uint16_t)(g | g << 5 | g << 10);
        } else {
            g = (uint16_t)(((p & 0x1f) + ((p & 0x7e0) >> 6) + ((p & 0xf700) >> 0xb)) / 3);
            s.px[(size_t)i] = (uint16_t)(g | g << 6 | g << 0xb);
        }
        i--;
    } while (i != 0);
}


}

// ---- riwc and ric (PIKLIB8 decompiles the same as riwc's), from blit_riwc.cpp ----
// riwc's blit: what CGraphicsObject::redraw(CGraphicsObject*) 0x1002f230 of RiWC-Patched/BlooMooDLL.dll
// picks for a 16 bit picture (decompiles read with rea ghidra):
//   +0xf8 opacity 0xff, the target without alpha (+0xb0 0): __copy 0x1002a8c0 -> __copy_bpp15_16 0x1002a1f0
//     (a plain copy) without a source alpha, __copy_alpha 0x1002af40 -> __copy_alpha16 0x1002ab60 with one
//     (__copy_alpha_as_mask 0x1002add0 with +0xb4 set is objects/image.cpp's, the same as rikn's)
//   opacity 0xff, a target with alpha: copyToCanvas 0x1002a350
//   any other opacity: __copy_blend 0x1002b830 -> __copy_blend16 0x1002b620 without a source alpha,
//     __copy_alpha_blend16 0x1002b3d0 with one
// the mul table is __initialize_mul_array 0x1002fd20's, (row - 256) * alpha as a word, as rikn's
// the pixel steps are the canvas kernels' own: __copy_alpha16's blendAlpha16Riwc and __copy_blend16 /
// __copy_alpha_blend16's blendOpacity16Riwc (above), copyToCanvas's copyToCanvasPixelRiwc
// (kernels.cpp)

namespace bloomoo::gfx {

void blitRiwc(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip) {
    if (src.px.empty()) return;
    Rect area{0, 0, src.w, src.h};
    if (clip && !clip->empty()) area = area.intersect(*clip);
    Rect onDst{dx + area.x0, dy + area.y0, dx + area.x1, dy + area.y1};
    onDst = onDst.intersect(Rect{0, 0, dst.w, dst.h});
    if (onDst.empty()) return;
    const bool alpha = src.hasAlpha();
    for (int y = onDst.y0; y < onDst.y1; y++) {
        const int sy = y - dy;
        const uint16_t* sp = &src.px[(size_t)sy * src.w];
        const uint8_t* ap = alpha ? &src.alpha[(size_t)sy * src.w] : nullptr;
        uint16_t* dp = &dst.px[(size_t)y * dst.w];
        uint8_t* dap = dst.alpha.empty() ? nullptr : &dst.alpha[(size_t)y * dst.w];
        if (opacity == 0xff && !alpha) {
            // __copy_bpp15_16, and copyToCanvas's no-alpha loop, which then sets the target's alpha to 0xff
            std::memcpy(dp + onDst.x0, sp + (onDst.x0 - dx), (size_t)(onDst.x1 - onDst.x0) * 2);
            if (dap) std::memset(dap + onDst.x0, 0xff, (size_t)(onDst.x1 - onDst.x0));
            continue;
        }
        for (int x = onDst.x0; x < onDst.x1; x++) {
            const int sx = x - dx;
            if (opacity == 0xff && !dap) {
                // __copy_alpha16 0x1002ab60: 0 leaves, 0xff copies, else the blend
                dp[x] = blendAlpha16Riwc(dp[x], sp[sx], ap[sx]);
            } else if (opacity == 0xff) {
                // copyToCanvas 0x1002a350, the 16 bit loop: 0 skips; 0xff copies and the target alpha
                // becomes 0xff; else __copy_alpha16's blend (green 0x7e0 >> 6, red 0xf700 >> 0xb, written
                // back & 0x1f << 6 and & 0x1e << 0xb) and the alphas added, clamped at 0xff. no branch for a
                // target alpha of 0 (rikn copies there with the source alpha)
                const uint8_t a = ap[sx];
                if (a == 0) continue;
                kernels::copyToCanvasPixelRiwc(dp[x], dap[x], sp[sx], a, 16);
            } else if (!alpha) {
                // __copy_blend16 0x1002b620
                dp[x] = blendOpacity16Riwc(dp[x], sp[sx], opacity);
            } else {
                // __copy_alpha_blend16 0x1002b3d0: the byte (alpha * opacity) >> 8
                dp[x] = blendOpacity16Riwc(dp[x], sp[sx], (uint8_t)(((unsigned)ap[sx] * opacity) >> 8));
            }
        }
    }
}

}
