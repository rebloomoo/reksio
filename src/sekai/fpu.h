#pragma once
#include "sekai/num.h"
#include "crt/msvcrt_xp.h"
// the x87 as Sekai.dll uses it. sekai never loads the control word (no fldcw at any instruction start), so
// add, sub, mul, div and fsqrt round to whatever precision the host left: 53 bits under the vc6 crt's
// default, 24 if something like a direct3d device without fpu-preserve set it. a register is a double here;
// 24 bits is worked out exactly from the double-double helpers, 64 bits is not modelled (no riwc code sets it).
// fpatan keeps 64 bits whatever the precision control says, so only the fmul after it rounds.
// a nan comes out as the x87's at both precisions (x87::nanOf): the indefinite for an invalid one, an operand's passed on
// a float store (fst/fstp m32) rounds to nearest from the register; a double store at 53 bits is exact
#include "objects/x87_math.h"

#include <cmath>
#include <cstdint>

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::sekai::fpu {
BLOOMOO_NUM_BEGIN

namespace x87 = bloomoo::objects::x87;

enum class Pc { p24, p53 };
// the host's precision control while sekai code runs; 53 bits until the world port knows better
inline Pc pc = Pc::p53;

#ifndef BLOOMOO_X87NAN
inline double nanOf(double r, double a, double b) { return x87::nanOf(r, a, b); }
#else
// the x87 nan build: the rule of objects/x87_nan.h (of two nans with equal significands the positive one)
inline double nanOf(double r, double a, double b) { return r != r ? objects::nan87::binary<double>(a, b) : r; }
#endif

inline double addD(double a, double b) {
    if (pc == Pc::p53) return nanOf(a + b, a, b);
    return nanOf(x87::round24(x87::two(a, b)), a, b);
}
inline double subD(double a, double b) {
    if (pc == Pc::p53) return nanOf(a - b, a, b);
    return nanOf(x87::round24(x87::two(a, -b)), a, b);
}
inline double mulD(double a, double b) {
    if (pc == Pc::p53) return nanOf(a * b, a, b);
    const x87::DD p = x87::prod(a, b);
    return nanOf(std::isfinite(p.h) && std::isfinite(p.l) ? x87::round24(p) : p.h, a, b);
}
inline double divD(double a, double b) {
    if (pc == Pc::p53) return nanOf(a / b, a, b);
    const double q = a / b;
    if (q == 0.0 || !std::isfinite(q)) return nanOf(q, a, b);
    return x87::round24(x87::div({a, 0}, {b, 0}));
}
inline double sqrtD(double a) {
    // fsqrt of a negative: the indefinite (x87::nanOf), on every host
    const double s = nanOf(std::sqrt(a), a, a);
    if (pc == Pc::p53 || s == 0.0 || !std::isfinite(s)) return s;
    const x87::DD p = x87::prod(s, s);
    const double r = (a - p.h) - p.l;
    return x87::round24(x87::quick(s, r / (2.0 * s)));
}
inline dR add(dR a, dR b) { return addD(num::raw(a), num::raw(b)); }
inline dR sub(dR a, dR b) { return subD(num::raw(a), num::raw(b)); }
inline dR mul(dR a, dR b) { return mulD(num::raw(a), num::raw(b)); }
inline dR div(dR a, dR b) { return divD(num::raw(a), num::raw(b)); }
inline dR sqrt(dR a) { return sqrtD(num::raw(a)); }
inline dR chs(dR a) { return -a; }
inline dR abs(dR a) { return num::fabs(a); }

// fpatan(st1 = y, st0 = x), then fmul by a float constant at the precision control
inline dR fpatanMul(dR y, dR x, fR c) {
#ifdef BLOOMOO_X87NAN
    // a nan operand: the x87's of the two, the fmul by the constant keeps it
    if (y != y || x != x) return dR(objects::nan87::binary<double>(y.v, x.v));
#endif
    const x87::DD a = x87::fpatan(num::raw(y), num::raw(x));
    const x87::DD m = x87::mul(a, {num::raw(num::widen(c)), 0.0});
    if (pc == Pc::p53) return m.h + m.l;
    return x87::round24(m);
}

// the flags of fcom/fcomp/fcompp as the code tests them. unordered sets c0, c2 and c3 together
// test ah,0x01: st0 < src, or unordered
inline bool c0(dR st0, dR src) { return !(st0 >= src); }
// test ah,0x40: st0 == src, or unordered
inline bool c3(dR st0, dR src) { return !(st0 < src || st0 > src); }
// test ah,0x41: st0 <= src, or unordered
inline bool c0c3(dR st0, dR src) { return !(st0 > src); }

// msvcrt's _ftol: windows xp msvcrt's (crt/msvcrt_xp.h), fistp qword with the rounding set to chop, eax is
// the low dword. out of the int64 range and a nan give the integer indefinite 0x8000000000000000, whose low dword is 0
inline int32_t ftol(dR x) { return crt::ftol(num::raw(x)); }

BLOOMOO_NUM_END
}
