#pragma once
#include "sekai/num.h"
#include "crt/msvcrt_xp.h"
// the x87 behaviour Sekai's ode code runs with. Sekai never loads the control word, so it runs at the
// game's 0x27f: 53 bit precision, round to nearest. every add, mul, div and fsqrt then rounds as a
// double does, so plain double maths (no contraction) is the same; what differs is below.
#include <cmath>
#include <cstdint>

#include "objects/x87_math.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::ode::x87 {
BLOOMOO_NUM_BEGIN

// fcom st0, src then fnstsw/test ah: a nan operand sets c0, c2 and c3 together. the decompile
// prints these tests as ordered compares; the port keeps the hardware's answer.
// c0|c3 (test ah,0x41): st0 <= src, or unordered
inline bool le(dR st0, dR src) { return !(st0 > src); }
// c0 (test ah,0x01): st0 < src, or unordered
inline bool lt(dR st0, dR src) { return !(st0 >= src); }
// c3 (test ah,0x40): st0 == src, or unordered
inline bool eq(dR st0, dR src) { return !(st0 < src || st0 > src); }

// fsin, fcos, fpatan leave 64 bits on the stack whatever the precision control; the next operation
// rounds. these give the register as two doubles
using objects::x87::DD;
#ifndef BLOOMOO_X87NAN
inline DD fsin(dR a) { return objects::x87::fsin(a); }
inline DD fcos(dR a) { return objects::x87::fcos(a); }
inline DD fpatan(dR y, dR x) { return objects::x87::fpatan(y, x); }
// a 64 bit register stored to a double (fst qword), or used by a 53 bit operation
inline dR st(DD v) { return v.h + v.l; }
inline dR mul(DD a, dR b) { return st(objects::x87::mul(a, {b, 0.0})); }
inline dR mul(dR a, DD b) { return mul(b, a); }
inline dR add(DD a, dR b) { return st(objects::x87::add(a, {b, 0.0})); }
inline dR div(DD a, dR b) { return st(objects::x87::divd(a, b)); }
inline dR div(dR a, DD b) { return st(objects::x87::div({a, 0.0}, b)); }
inline DD neg(DD a) { return objects::x87::neg(a); }

// msvcrt's _ftol: windows xp msvcrt's (crt/msvcrt_xp.h), fistp with the rounding set to chop, the low dword
// of the 64 bit result; the indefinite's low dword (0) out of range
inline int32_t ftol(dR v) { return crt::ftol(v); }
#else
// the x87 nan build: a register that holds a nan has it in h, exactly (objects/x87_nan.h); fsin and fcos of an
// infinity are the indefinite, of a nan the nan
inline DD fsin(dR a) {
    if (!std::isfinite(a.v)) return {objects::nan87::unary<double>(a.v), 0.0};
    return objects::x87::fsin(a.v);
}
inline DD fcos(dR a) {
    if (!std::isfinite(a.v)) return {objects::nan87::unary<double>(a.v), 0.0};
    return objects::x87::fcos(a.v);
}
inline DD fpatan(dR y, dR x) {
    if (y.v != y.v || x.v != x.v) return {objects::nan87::binary<double>(y.v, x.v), 0.0};
    return objects::x87::fpatan(y.v, x.v);
}
inline dR st(DD v) { return dR(v.h != v.h ? v.h : v.h + v.l); }
namespace detail {
inline dR fix(double r, double a, double b) { return dR(r != r ? objects::nan87::binary<double>(a, b) : r); }
}  // namespace detail
inline dR mul(DD a, dR b) { return detail::fix(st(objects::x87::mul(a, {b.v, 0.0})).v, a.h, b.v); }
inline dR mul(dR a, DD b) { return mul(b, a); }
inline dR add(DD a, dR b) { return detail::fix(st(objects::x87::add(a, {b.v, 0.0})).v, a.h, b.v); }
inline dR div(DD a, dR b) { return detail::fix(st(objects::x87::divd(a, b.v)).v, a.h, b.v); }
inline dR div(dR a, DD b) { return detail::fix(st(objects::x87::div({a.v, 0.0}, b)).v, a.v, b.h); }
// fchs: the sign flipped, a nan's too
inline DD neg(DD a) { return objects::x87::neg(a); }
inline int32_t ftol(dR v) { return crt::ftol(v.v); }
#endif

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode::x87
