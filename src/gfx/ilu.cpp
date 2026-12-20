#include "gfx/ilu.h"
#include "engine/rvecstatics.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include "objects/behaviour.h"
#include "objects/msvcr80_atan.h"
#include "objects/msvcr80_sincos.h"
#include "objects/x87_math.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

// the x87 arithmetic of the listings: every operation at the control word's precision (53 bits outside a newton
// step, 24 inside one, the helpers of x87_math.h), every fistp with the rounding control set to chop (or 0xc00)
namespace bloomoo::gfx::ilu {

namespace x87 = objects::x87;
namespace msvcr80 = objects::msvcr80;
using x87::fadd;
using x87::fdiv;
using x87::fmul;
using x87::fsub;

const uint32_t kSmoothTable[10] = {0x2601, 0x2602, 0x2603, 0x2604, 0x2605, 0x2606, 0x2607, 0x2608, 0x2609, 0};

namespace {

uint32_t gFilter = kNearest;   // 0x10235d14
uint32_t gPlacement = 0x705;   // 0x10235d18
uint32_t gError = 0;           // ilSetError 0x10109760, the last code

void setError(uint32_t code) { gError = code; }

[[noreturn]] void notPorted(const char* what) { objects::strictCrash(what); }

// fild of an unsigned: the signed load, 2^32 added (0x101a4838 / 0x101a48a4) when it was negative
double u2d(uint32_t v) { return v < 0x80000000u ? (double)v : fadd((double)(int32_t)v, 4294967296.0); }
// fild of a signed dword
double i2d(int32_t v) { return (double)v; }
// fistp qword with chop, the low dword kept: the indefinite 0x8000000000000000 for a nan or past the range
uint32_t chop64(double v) {
    if (v != v || v >= 9223372036854775808.0 || v < -9223372036854775808.0) return 0;
    return (uint32_t)(uint64_t)(int64_t)v;
}
// fistp dword with chop, the low byte stored
uint8_t chopByte(double v) { return (uint8_t)x87::ftol(v); }

// 1 - st0 (fld1, fsubrp) for a register from msvcr80
double oneMinus(x87::DD c) {
    if (c.l == 0.0) return fsub(1.0, c.h);
    return x87::atPrecision(x87::add({1.0, 0.0}, x87::neg(c)), x87::nowCw()).h;
}
double reg(x87::DD v) { return x87::atPrecision(v, x87::nowCw()).h; }

// _CIcos 0x1015b272 (msvcr80) of st0, kept in the register
x87::DD ciCos(double a) { return msvcr80::cosEntry(a, x87::nowMxcsr(), x87::nowCw()); }
x87::DD ciSin(double a) { return msvcr80::sinEntry(a, x87::nowMxcsr(), x87::nowCw()); }

// 0x10235d20: ilu's init 0x1013f610 (called by the CWindow ctor at 0x10102adc, outside any newton step) stores
// _CIatan(1) * 4.0 as a double over the same value in the file
double iluPi() {
    static const double pi = msvcr80::fstDouble(
        x87::atPrecision(x87::mul(msvcr80::atanEntry(1.0, 0x1f80u, 0x27fu), {4.0, 0.0}), 0x27fu));
    return pi;
}

// the weight of (1 - cos(frac * pi)) * 0.5, from t2 = (x / n) * n
double cosWeight(double t2) {
    const uint32_t k = chop64(t2);
    const double frac = fsub(t2, u2d(k));
    const double arg = fmul(frac, iluPi());
    return fmul(oneMinus(ciCos(arg)), 0.5);
}

// a byte of an image; past its data the dll reads the heap. the value there counts only through a factor that is
// not 0 (every byte is finite, so b * 0 is 0 exactly): then it stops in strict mode and reads 0
struct Reader {
    const Image& im;
    const char* fn;
    double get(uint32_t idx, double factor) const {
        if (idx < im.data.size()) return (double)im.data[idx];
        if (factor != 0.0 && objects::strictMode()) objects::strictCrash(fn);
        return 0.0;
    }
    double getAlways(uint32_t idx) const {
        if (idx < im.data.size()) return (double)im.data[idx];
        if (objects::strictMode()) objects::strictCrash(fn);
        return 0.0;
    }
};
void put(Image& im, uint32_t idx, uint8_t v, const char* fn) {
    if (idx < im.data.size()) {
        im.data[idx] = v;
        return;
    }
    if (objects::strictMode()) objects::strictCrash(fn);
}

// ilGetBpcType 0x1010df50
uint8_t bpcType(uint32_t type) {
    switch (type) {
    case 0x1400: case 0x1401: return 1;
    case 0x1402: case 0x1403: return 2;
    case 0x1404: case 0x1405: case 0x1406: return 4;
    case 0x140a: return 8;
    default: return 0;
    }
}

}  // namespace

uint32_t filter() { return gFilter; }
void setFilterState(uint32_t f) { gFilter = f; }
uint32_t lastError() { return gError; }

void imageParameter(uint32_t pname, uint32_t param) {
    if (pname == kPlacement) {
        if (param > 0x700 && param < 0x706) return void(gPlacement = param);
    } else if (pname == kFilter && param > 0x2600 && param < 0x260a) {
        return void(gFilter = param);
    }
    setError(0x501);
}

bool newImage(Image& im, uint32_t w, uint32_t h, uint32_t d, uint8_t bpp, uint8_t bpc) {
    im = Image{};
    im.w = w ? w : 1;
    im.h = h ? h : 1;
    im.d = d ? d : 1;
    im.bpp = bpp;
    im.bpc = bpc;
    im.bps = (uint32_t)bpc * bpp * w;
    im.sizeOfPlane = im.bps * h;
    im.sizeOfData = im.sizeOfPlane * d;
    im.type = 0x1401;
    im.origin = 0x601;
    im.palType = 0x400;
    switch (bpp) {
    case 1: im.format = 0x1909; break;
    case 2: im.format = 0x190a; break;
    case 3: im.format = 0x1907; break;
    case 4: im.format = 0x1908; break;
    default: setError(0x509); return false;
    }
    // ialloc: malloc, the bytes left as they are (zero here; every caller writes them all)
    im.data.assign(im.sizeOfData, 0);
    return true;
}

bool copyImageAttr(Image& dst, const Image& src) {
    // the palette, layers, mipmaps, animation and profile pointers are freed and copied; none is set on these images
    dst.palType = src.palType;
    dst.w = src.w;
    dst.h = src.h;
    dst.d = src.d;
    dst.bpp = src.bpp;
    dst.bpc = src.bpc;
    dst.bps = src.bps;
    dst.sizeOfPlane = src.sizeOfPlane;
    dst.sizeOfData = src.sizeOfData;
    dst.format = src.format;
    dst.type = src.type;
    dst.origin = src.origin;
    return true;
}

bool resizeImage(Image& im, uint32_t w, uint32_t h, uint32_t d, uint8_t bpp, uint8_t bpc) {
    im.bpp = bpp;
    im.bpc = bpc;
    im.bps = (uint32_t)bpp * bpc * w;
    im.sizeOfPlane = im.bps * h;
    im.sizeOfData = im.sizeOfPlane * d;
    im.d = d;
    im.w = w;
    im.h = h;
    im.data.assign(im.sizeOfData, 0);
    return true;
}

bool texImage(Image& im, uint32_t w, uint32_t h, uint32_t d, uint8_t bpp, uint32_t format, uint32_t type,
              const uint8_t* data) {
    const uint8_t bpc = bpcType(type);
    if (bpc == 0) {
        setError(0x509);
        return false;
    }
    im.w = w ? w : 1;
    im.h = h ? h : 1;
    im.bpc = bpc;
    im.d = d ? d : 1;
    im.bpp = bpp;
    im.bps = (uint32_t)bpc * bpp * w;
    im.sizeOfPlane = im.bps * h;
    im.sizeOfData = im.sizeOfPlane * d;
    im.type = type;
    im.format = format;
    im.origin = 0x601;
    im.palType = 0x400;
    im.data.assign(im.sizeOfData, 0);
    if (data) std::copy(data, data + im.sizeOfData, im.data.begin());
    return true;
}

// 0x1013eb40, bpc 1, a filter other than nearest (linear and bilinear both take the cosine weight)
void scale1D(const Image& src, Image& dst, uint32_t nw) {
    const double nwD = u2d(nw);
    const double scale = fdiv(nwD, u2d(src.w));
    if (gFilter == kNearest || src.bpc != 1) {
        // the nearest copy and the bpc 2 and 4 branches: 0x100c0dc0 never reaches them (filter >= 0x2602, type 0x1401)
        if (src.bpc == 1 || src.bpc == 2 || src.bpc == 4) notPorted("iluScale1D 0x1013eb40 (nearest, bpc 2 or 4)");
        return;
    }
    const Reader rd{src, "iluScale1D 0x1013eb40 (read past the image)"};
    uint32_t dstAcc = 0;
    for (uint32_t x = 0; x < nw; x++) {
        const double t = fdiv(u2d(x), nwD);
        const double t2 = fmul(nwD, t);
        const double w = cosWeight(t2);
        const uint32_t sx = chop64(fdiv(t2, scale));
        const uint32_t x0 = src.bpp * sx, x1 = (sx + 1) * src.bpp;
        const double omw = fsub(1.0, w);
        for (uint32_t c = 0; c < dst.bpp; c++) {
            const double a = rd.get(c + x0, omw), b = rd.get(c + x1, w);
            put(dst, dstAcc + c, chopByte(fadd(fmul(a, omw), fmul(b, w))), "iluScale1D 0x1013eb40 (write past the image)");
        }
        dstAcc += dst.bpp;
    }
}

// 0x10140c00 bpc 1 (0x1014112f)
void scale2DLinear(const Image& src, Image& dst, uint32_t nw, uint32_t nh, double scaleX, double scaleY) {
    const uint32_t srcBps = src.bps / src.bpc, dstBps = dst.bps / dst.bpc;
    if (src.bpc != 1) {
        if (src.bpc == 2 || src.bpc == 4) notPorted("iluScale2DLinear_ 0x10140c00 (bpc 2 or 4)");
        return;
    }
    const Reader rd{src, "iluScale2DLinear_ 0x10140c00 (read past the image)"};
    uint32_t rowAcc = 0;
    for (uint32_t y = 0; y < nh; y++) {
        const uint32_t rowOff = chop64(fdiv(u2d(y), scaleY)) * srcBps;
        if (nw != 0) {
            const double nwD = u2d(nw);
            for (uint32_t x = 0; x < nw; x++) {
                const double t = fdiv(u2d(x), nwD);
                const double t2 = fmul(nwD, t);
                const double w = cosWeight(t2);
                const uint32_t sx = chop64(fdiv(t2, scaleX));
                const uint32_t x0 = src.bpp * sx, x1 = (sx + 1) * src.bpp;
                const uint32_t di = dst.bpp * x + rowAcc;
                const double omw = fsub(1.0, w);
                for (uint32_t c = 0; c < dst.bpp; c++) {
                    const double a = rd.get(c + x0 + rowOff, omw), b = rd.get(c + x1 + rowOff, w);
                    put(dst, c + di, chopByte(fadd(fmul(a, omw), fmul(b, w))),
                        "iluScale2DLinear_ 0x10140c00 (write past the image)");
                }
            }
        }
        rowAcc += dstBps;
    }
}

// 0x101413b0 bpc 1 (0x10142479)
void scale2DBilinear(const Image& src, Image& dst, uint32_t nw, uint32_t nh, double scaleX, double scaleY) {
    const uint32_t srcBps = src.bps / src.bpc, dstBps = dst.bps / dst.bpc;
    if (src.bpc != 1) {
        if (src.bpc == 2 || src.bpc == 4) notPorted("iluScale2DBilinear_ 0x101413b0 (bpc 2 or 4)");
        return;
    }
    const char* past = "iluScale2DBilinear_ 0x101413b0 (read past the image)";
    const char* wpast = "iluScale2DBilinear_ 0x101413b0 (write past the image)";
    const Reader rd{src, past};
    const uint32_t nh1 = nh - 1;
    if (nh == 0 && nw != 0) {
        // nh - 1 wraps: 2^32 - 1 rows into an image of none
        if (objects::strictMode()) objects::strictCrash(wpast);
        return;
    }
    if (nh == 0) return;  // 2^32 - 1 rows of no column: nothing is written
    double A[4] = {}, B[4] = {};  // 0x1046a1e0, 0x1046a200
    uint32_t rowAcc = 0;
    for (uint32_t y = 0; y < nh1; y++) {
        const double yd = u2d(y);
        const uint32_t row0 = chop64(fdiv(yd, scaleY)) * srcBps;
        const uint32_t row1 = chop64(fdiv(u2d(y + 1), scaleY)) * srcBps;
        if (nw != 0) {
            const double nwD = u2d(nw);
            const double r = fdiv(nwD, scaleX);
            const double fy = fdiv(yd, u2d(nh1 + 1));
            for (uint32_t x = 0; x < nw; x++) {
                const double t = fdiv(u2d(x), nwD);
                const double t2 = fmul(nwD, t);
                const double fx = fsub(t2, u2d(chop64(t2)));
                const double omfx = fsub(1.0, fx);
                const double xs = fmul(t, r);
                const uint32_t x0 = chop64(xs) * src.bpp;
                const uint32_t x1 = chop64(fadd(xs, 1.0)) * src.bpp;
                const double omfy = fsub(1.0, fy);
                for (uint32_t c = 0; c < dst.bpp && c < 4; c++) {
                    // a row's byte counts through its x factor and the row's y factor
                    const double b1 = rd.get(c + x1 + row0, fx * omfy), a1 = rd.get(c + x0 + row0, omfx * omfy);
                    A[c] = fadd(fmul(b1, fx), fmul(a1, omfx));
                    const double b2 = rd.get(c + x1 + row1, fx * fy), a2 = rd.get(c + x0 + row1, omfx * fy);
                    B[c] = fadd(fmul(b2, fx), fmul(a2, omfx));
                }
                const uint32_t di = dst.bpp * x + rowAcc;
                for (uint32_t c = 0; c < dst.bpp && c < 4; c++)
                    put(dst, di + c, chopByte(fadd(fmul(A[c], omfy), fmul(B[c], fy))), wpast);
            }
        }
        rowAcc += dstBps;
    }
    // the last row (y = nh - 1, the only one when nh is 1): the linear weight
    const uint32_t sy = chop64(fdiv(u2d(nh1), scaleY)) * srcBps;
    if (nw == 0) return;
    const double nwD = u2d(nw);
    const uint32_t dstRow = dstBps * nh1;
    const double r = fdiv(nwD, scaleX);
    for (uint32_t x = 0; x < nw; x++) {
        const double t = fdiv(u2d(x), nwD);
        const double t2 = fmul(nwD, t);
        const double w = cosWeight(t2);
        const double xs = fmul(t, r);
        const uint32_t x0 = chop64(xs) * src.bpp;
        const uint32_t x1 = chop64(fadd(xs, 1.0)) * src.bpp;
        // the destination column by the source's bpp (ecx at 0x101428b4)
        const uint32_t di = src.bpp * x + dstRow;
        const double omw = fsub(1.0, w);
        for (uint32_t c = 0; c < dst.bpp; c++) {
            const double b = rd.get(c + x1 + sy, w), a = rd.get(c + x0 + sy, omw);
            put(dst, di + c, chopByte(fadd(fmul(b, w), fmul(a, omw))), wpast);
        }
    }
}

void scale2DLinear(const Image& src, Image& dst, uint32_t nw, uint32_t nh) {
    scale2DLinear(src, dst, nw, nh, fdiv(u2d(nw), u2d(src.w)), fdiv(u2d(nh), u2d(src.h)));
}
void scale2DBilinear(const Image& src, Image& dst, uint32_t nw, uint32_t nh) {
    scale2DBilinear(src, dst, nw, nh, fdiv(u2d(nw), u2d(src.w)), fdiv(u2d(nh), u2d(src.h)));
}

// 0x101429f0: the scales 0x1046a198, 0x1046a1a0 as doubles, then by the filter
void scale2D(const Image& src, Image& dst, uint32_t nw, uint32_t nh) {
    const double scaleX = fdiv(u2d(nw), u2d(src.w));
    const double scaleY = fdiv(u2d(nh), u2d(src.h));
    // the nearest kernel 0x10140750 (W 0x10140ff0): library, unused, not ported: 0x100c0dc0, the only
    // caller of iluScale, runs only for SMOOTH >= 1, whose table entries start at 0x2602
    if (gFilter == kNearest) notPorted("iluScale2DNear_ 0x10140750 (library, unused, not ported)");
    if (gFilter == kLinear) return scale2DLinear(src, dst, nw, nh, scaleX, scaleY);
    scale2DBilinear(src, dst, nw, nh, scaleX, scaleY);
}

// the zoom's filters (np4's walk of 0x10142ab0 .. 0x10142dc0; constants 3.0 0x101a48e0, -0.5 0x101a4a10, 0.75
// 0x10199138, 1.5 0x101a49c0, 2.0 0x1019c510, 7.0 0x101a4988, 1/6 .. -12 0x101a9c58 .. 0x101a9c98)
namespace {
// fcom against 0, jp: a negative one changes sign (a nan and -0.0 stay)
double absOf(double t) { return t < 0.0 ? -t : t; }
}  // namespace
double filterBox(double t) {
    if (!(t > -0.5)) return 0.0;
    return t <= 0.5 ? 1.0 : 0.0;
}
double filterTriangle(double t) {
    const double x = absOf(t);
    if (!(x < 1.0)) return 0.0;
    return fsub(1.0, x);
}
double filterBell(double t) {
    const double x = absOf(t);
    if (x < 0.5) return fsub(0.75, fmul(x, x));
    if (!(x < 1.5)) return 0.0;
    const double d = fsub(x, 1.5);
    return fmul(0.5, fmul(d, d));
}
double filterBSpline(double t) {
    const double x = absOf(t);
    if (x < 1.0) {
        const double tt = fmul(x, x);
        return fadd(fsub(fmul(x, fmul(0.5, tt)), tt), 0x1.5555555555555p-1);
    }
    if (!(x < 2.0)) return 0.0;
    const double d = fsub(2.0, x);
    return fmul(fmul(d, fmul(d, d)), 0x1.5555555555555p-3);
}
double filterLanczos3(double t) {
    const double x = absOf(t);
    if (!(x < 3.0)) return 0.0;
    const double px = fmul(iluPi(), x);
    double s1 = 1.0;
    // fucomp with 0: equal takes 1.0, unordered takes the sine
    if (!(px == 0.0)) {
        const x87::DD s = ciSin(px);
        s1 = s.l == 0.0 ? fdiv(s.h, px) : reg(x87::div(s, {px, 0.0}));
    }
    const double q = fmul(fdiv(x, 3.0), iluPi());
    if (q == 0.0) return fmul(1.0, s1);
    const x87::DD s = ciSin(q);
    const double sq = s.l == 0.0 ? fdiv(s.h, q) : reg(x87::div(s, {q, 0.0}));
    return fmul(sq, s1);
}
double filterMitchell(double t) {
    const double tt = fmul(t, t);
    const double x = t < 0.0 ? -t : t;
    if (x < 1.0) {
        const double a = fmul(fmul(x, tt), 7.0);
        const double b = fmul(tt, -12.0);
        return fdiv(fadd(fadd(a, b), 0x1.5555555555555p+2), 6.0);
    }
    if (!(x < 2.0)) return 0.0;
    const double a = fmul(fmul(tt, x), -0x1.2aaaaaaaaaaabp+1);
    const double s = fadd(a, fmul(tt, 12.0));
    return fdiv(fadd(fadd(s, fmul(x, -20.0)), 0x1.5555555555555p+3), 6.0);
}

namespace {
// the mirror past an edge of size n, and the contributions of center over [ceil(c - w), floor(c + w)]
int32_t mirror(int32_t j, int32_t n) {
    if (j < 0) return -j;
    if (j >= n) return n * 2 - j - 1;
    return j;
}
void addContrib(ContribList& l, int32_t pixel, double weight, const char* fn) {
    if ((size_t)l.n >= l.p.size()) {
        // calloc'd for trunc(2 * width + 1): one more is written past the block
        if (objects::strictMode()) objects::strictCrash(fn);
        l.p.resize((size_t)l.n + 1);
    }
    l.p[(size_t)l.n] = {pixel, weight};
    l.n++;
}
void contribs(ContribList& l, double center, double width, double fscale, bool minify, int32_t size, FilterFn f,
              const char* fn) {
    const double right = std::floor(fadd(center, width));
    const int32_t left = x87::ftol(std::ceil(fsub(center, width)));
    for (int32_t j = left; i2d(j) <= right; j++) {
        double wgt;
        if (minify) wgt = fdiv(f(fdiv(fsub(center, i2d(j)), fscale)), fscale);
        else wgt = f(fsub(center, i2d(j)));
        addContrib(l, mirror(j, size), wgt, fn);
    }
}
// the weighted sum of a pixel's contributions: the first one's byte when all are the same, else the sum rounded
// half away from zero (_ftol2, the difference to it against 0.5) and held to 0..255
uint8_t weighted(const ContribList& l, const std::function<double(int32_t)>& byteAt) {
    if (l.p.empty()) {
        // calloc(0): the first entry read is no entry
        if (objects::strictMode()) objects::strictCrash("zoom 0x10143000 (no contribution block)");
        return 0;
    }
    const double b0 = byteAt(l.p[0].pixel);
    double acc = 0.0;
    bool differ = false;
    for (int32_t j = 0; j < l.n; j++) {
        const double v = byteAt(l.p[(size_t)j].pixel);
        if (v != b0) differ = true;
        acc = fadd(acc, fmul(v, l.p[(size_t)j].weight));
    }
    int32_t r;
    if (!differ) {
        r = (int32_t)b0;
    } else {
        r = x87::ftol(acc);
        double d = fsub(acc, i2d(r));
        if (d < 0.0) d = -d;
        if (!(d < 0.5)) r = acc >= 0.0 ? r + 1 : r - 1;
    }
    double rv = i2d(r);
    if (rv < 0.0) rv = 0.0;
    else if (!(rv <= 255.0)) rv = 255.0;
    return chopByte(rv);
}
}  // namespace

int calcXContrib(ContribList& out, double xscale, double support, int dstw, int srcw, FilterFn f, int i) {
    (void)dstw;
    out.n = 0;
    const char* fn = "calc_x_contrib 0x10142dc0 (a contribution past the block)";
    if (xscale < 1.0) {
        const double width = fdiv(support, xscale);
        const double fscale = fdiv(1.0, xscale);
        out.p.assign(chop64(fadd(1.0, fadd(width, width))), Contrib{});
        const double center = fdiv(i2d(i), xscale);
        contribs(out, center, width, fscale, true, srcw, f, fn);
    } else {
        out.p.assign(chop64(fadd(1.0, fadd(support, support))), Contrib{});
        const double center = fdiv(i2d(i), xscale);
        contribs(out, center, support, 1.0, false, srcw, f, fn);
    }
    return 0;
}

int zoomChannel(Image& dst, const Image& src, FilterFn f, double support, int channel) {
    const char* rpast = "zoom 0x10143000 (read past an image)";
    const char* wpast = "zoom 0x10143000 (write past the image)";
    std::vector<uint8_t> tmp(src.h, 0);  // malloc(src h), every byte written by the column pass
    const double xscale = fdiv(u2d(dst.w), u2d(src.w));
    std::vector<ContribList> contribY(dst.h);  // calloc(dst h, 8)
    const double yscale = fdiv(u2d(dst.h), u2d(src.h));
    const char* fn = "zoom 0x10143000 (a contribution past the block)";
    if (yscale < 1.0) {
        const double width = fdiv(support, yscale);
        const double fscale = fdiv(1.0, yscale);
        const uint32_t n = chop64(fadd(1.0, fadd(width, width)));
        for (int32_t i = 0; i < (int32_t)dst.h; i++) {
            contribY[(size_t)i].p.assign(n, Contrib{});
            contribs(contribY[(size_t)i], fdiv(i2d(i), yscale), width, fscale, true, (int32_t)src.h, f, fn);
        }
    } else {
        const uint32_t n = chop64(fadd(1.0, fadd(support, support)));
        for (int32_t i = 0; i < (int32_t)dst.h; i++) {
            contribY[(size_t)i].p.assign(n, Contrib{});
            contribs(contribY[(size_t)i], fdiv(i2d(i), yscale), support, 1.0, false, (int32_t)src.h, f, fn);
        }
    }
    const Reader rd{src, rpast};
    for (int32_t k = 0; k < (int32_t)dst.w; k++) {
        ContribList cx;
        if (calcXContrib(cx, xscale, support, (int)dst.w, (int)src.w, f, k) != 0) return -1;
        for (int32_t i = 0; i < (int32_t)src.h; i++) {
            const uint32_t rowOff = src.bps * (uint32_t)i + (uint32_t)channel;
            tmp[(size_t)i] = weighted(cx, [&](int32_t pix) { return rd.getAlways((uint32_t)pix * src.bpp + rowOff); });
        }
        for (int32_t i = 0; i < (int32_t)dst.h; i++) {
            const uint8_t v = weighted(contribY[(size_t)i], [&](int32_t pix) {
                if ((uint32_t)pix < tmp.size()) return (double)tmp[(size_t)pix];
                if (objects::strictMode()) objects::strictCrash(rpast);
                return 0.0;
            });
            put(dst, dst.bpp * (uint32_t)k + dst.bps * (uint32_t)i + (uint32_t)channel, v, wpast);
        }
    }
    return 0;
}

bool zoom(Image& cur, uint32_t nw, uint32_t nh, uint32_t filt) {
    if (cur.type != 0x1401 || cur.format == 0x1900 || cur.d > 1) {
        setError(0x501);
        return false;
    }
    FilterFn f = nullptr;
    double support = 1.0;
    switch (filt) {
    case kBox: f = filterBox, support = 0.5; break;
    case kTriangle: f = filterTriangle, support = 1.0; break;
    case kBell: f = filterBell, support = 1.5; break;
    case kBSpline: f = filterBSpline, support = 2.0; break;
    case kLanczos3: f = filterLanczos3, support = 3.0; break;
    case kMitchell: f = filterMitchell, support = 2.0; break;
    default:
        // the default filter 0x10142ab0 (support 1): library, unused, not ported: iluScale enters the
        // zoom only for 0x2604 .. 0x2609, each with its own filter
        notPorted("the zoom default filter 0x10142ab0 (library, unused, not ported)");
    }
    Image dst;
    newImage(dst, nw, nh, 1, cur.bpp, 1);
    dst.origin = cur.origin;
    for (int ch = 0; ch < cur.bpp; ch++)
        if (zoomChannel(dst, cur, f, support, ch) != 0) return false;
    texImage(cur, nw, nh, 1, cur.bpp, cur.format, cur.type, dst.data.data());
    cur.origin = dst.origin;
    return true;
}

// 0x1013f1d0: a new image of the attributes, resized; the 1D scale first for one row, then the 2D
static bool scaleInternal(const Image& cur, Image& out, uint32_t nw, uint32_t nh, uint32_t nd) {
    if (cur.format == 0x1900) notPorted("iluScale_ 0x1013f1d0 (a colour index image: 0x100c0dc0 makes RGB or RGBA)");
    out = Image{};
    copyImageAttr(out, cur);
    resizeImage(out, nw, nh, nd, cur.bpp, cur.bpc);
    if (nh < 2 && cur.h < 2) scale1D(cur, out, nw);
    if (nd < 2 && cur.d < 2) scale2D(cur, out, nw, nh);
    else notPorted("iluScale3D_ 0x10140690 (0x100c0dc0 scales to depth 1)");
    return true;
}

bool scale(Image& cur, uint32_t nw, uint32_t nh, uint32_t nd) {
    if (cur.w == nw && cur.h == nh && cur.d == nd) return true;
    if (gFilter - kBox < 6) return zoom(cur, nw, nh, gFilter);
    const uint32_t format = cur.format, origin = cur.origin;
    Image tmp;
    if (!scaleInternal(cur, tmp, nw, nh, nd)) return false;
    texImage(cur, tmp.w, tmp.h, tmp.d, tmp.bpp, tmp.format, tmp.type, tmp.data.data());
    cur.origin = origin;
    if (format == 0x1900) notPorted("iluScale 0x1013f310 (back to a colour index)");
    return true;
}

formats::Bitmap smoothScale(const formats::Bitmap& src, int nw, int nh, int smooth) {
    // devil's image stack around the scale, with random_vector's writes over its statics (engine/rvecstatics.h)
    engine::rvec::devilSmoothScale();
    if (smooth > 8) smooth = 8;
    const bool alpha = src.hasAlpha();
    const uint8_t bpp = (uint8_t)(3 + (alpha ? 1 : 0));
    formats::Bitmap out;
    out.w = nw;
    out.h = nh;
    if (nw < 0 || nh < 0) {
        // the sizes wrap in ilResizeImage and the uninitialised new[] of nw * nh comes back
        if (objects::strictMode()) objects::strictCrash("0x100c0dc0 (SCALE SMOOTH to a negative size)");
        return out;
    }
    // ilGenImages 0x10106f70 and ilBindImage 0x10107080: a fresh 1x1 image
    Image im;
    newImage(im, 1, 1, 1, 1, 1);
    texImage(im, (uint32_t)src.w, (uint32_t)src.h, 1, bpp, 0x1907u + (alpha ? 1 : 0), 0x1401, nullptr);
    for (int y = 0, o = 0; y < src.h; y++)
        for (int x = 0; x < src.w; x++, o++) {
            const uint16_t p = src.px[(size_t)o];
            const size_t b = (size_t)o * bpp;
            im.data[b] = (uint8_t)(p * 8);
            im.data[b + 1] = (uint8_t)((p >> 5) * 4);
            im.data[b + 2] = (uint8_t)((p >> 8) & 0xf8);
            if (alpha) im.data[b + 3] = src.alpha[(size_t)o];
        }
    imageParameter(kFilter, kSmoothTable[smooth]);
    scale(im, (uint32_t)nw, (uint32_t)nh, 1);
    const size_t n = (size_t)nw * (size_t)nh;
    out.px.assign(n, 0);
    if (alpha) out.alpha.assign(n, 0);
    const Reader rd{im, "0x100c0dc0 (the scaled image is smaller)"};
    for (int y = 0, o = 0; y < nh; y++)
        for (int x = 0; x < nw; x++, o++) {
            const uint32_t b = (uint32_t)o * bpp;
            const unsigned b0 = (unsigned)rd.getAlways(b), b1 = (unsigned)rd.getAlways(b + 1),
                           b2 = (unsigned)rd.getAlways(b + 2);
            out.px[(size_t)o] = (uint16_t)((((b2 & 0xfff8) << 5 | (b1 & 0xfffc)) * 8) | (b0 >> 3));
            if (alpha) out.alpha[(size_t)o] = (uint8_t)rd.getAlways(b + 3);
        }
    // ilDeleteImages 0x10106b60
    return out;
}

}  // namespace bloomoo::gfx::ilu
