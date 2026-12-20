#include "engine/mathwrap_rikn_rikwa.h"

#include <bit>
#include <cmath>
#include <cstdint>

#include "engine/crt.h"
#include "engine/game.h"
#include "objects/msvcr80_atan.h"
#include "objects/msvcr80_expfloor.h"
#include "objects/msvcr80_sincos.h"
#include "objects/x87_math.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::engine::mathwrap {

namespace x87 = objects::x87;
namespace msvcr80 = objects::msvcr80;

namespace {
// fld float [esp + 4]: exact, a signalling nan comes out quiet
double fldF(float x) {
    if (std::isnan(x)) return (double)std::bit_cast<float>(std::bit_cast<uint32_t>(x) | 0x00400000u);
    return (double)x;
}
// fstp float [esp + 4]; fld float [esp + 4]
float fstF(x87::DD v) { return x87::toFloat(v); }
}  // namespace

float cosF(float x) { return fstF(msvcr80::cosEntry(fldF(x), x87::nowMxcsr(), x87::nowCw())); }
float sinF(float x) { return fstF(msvcr80::sinEntry(fldF(x), x87::nowMxcsr(), x87::nowCw())); }
float logF(float x) { return fstF(game().crt->ciLog(fldF(x), x87::nowMxcsr(), x87::nowCw())); }
float powF(float x, float y) { return fstF(game().crt->ciPow(fldF(x), fldF(y), x87::nowMxcsr(), x87::nowCw())); }
float sqrtF(float x) { return fstF({msvcr80::sqrtEntry(fldF(x), x87::nowCw()), 0.0}); }
float expF(float x) { return fstF(msvcr80::expEntry(fldF(x), x87::nowMxcsr(), x87::nowCw())); }
// fld float, fstp double [esp] (exact), call floor, fstp float
float floorF(float x) { return fstF({msvcr80::floorEntry(fldF(x), x87::nowMxcsr(), x87::nowCw()), 0.0}); }
float fabsF(float x) {
    const double v = fldF(x);
    return fstF({std::bit_cast<double>(std::bit_cast<uint64_t>(v) & 0x7fffffffffffffffull), 0.0});
}

double powInt(double x, int n) {
    // N 0x1009e0a0: neg the count when it is negative, fld1, fld st0, fld the double
    unsigned u = n < 0 ? 0u - (unsigned)n : (unsigned)n;
    double sq = x, r = 1.0;
    for (;;) {
        if (u & 1) r = x87::fmul(r, sq);  // 0x1009e0b8
        u >>= 1;
        if (!u) break;
        sq = x87::fmul(sq, sq);  // 0x1009e0be
    }
    // 0x1009e0c8 fdivp: 1 / r
    return n < 0 ? x87::fdiv(1.0, r) : r;
}

}  // namespace bloomoo::engine::mathwrap
