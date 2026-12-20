#pragma once
// the nan an x87 operation leaves, worked out from the operands' bits, so that every host gives the same bits
// (arm64 makes a positive default nan and picks the first nan operand, wasm leaves a nan's bits unspecified).
// the rules, measured with every instruction form the vc6 code uses (fadd/fsub/fsubr/fmul/fdiv/fdivr with a
// m64 or m32 operand, "op st, st(i)" and "opp st(i), st"), at precision control 53 and 24, by a probe under wine
// and rosetta, the same as intel's sdm vol 1 4.8.3.5 table 4-7:
//  - an invalid operation of numbers (0 * inf, inf - inf, 0 / 0, inf / inf, fsqrt of a negative, fsin/fcos of an
//    infinity) gives the real indefinite, the negative quiet nan 0xfff8000000000000 (0xffc00000 as a float)
//  - one nan operand: that nan, quieted, sign and payload kept
//  - two nans: a quiet one before a signalling one, else the larger significand; of equal significands the
//    positive one. no operand order counts, so fsub and fsubr, st0 and the memory operand pick alike
//  - fld of a signalling nan quiets it; fchs flips a nan's sign, fabs clears it
//  - fld m32 / fstp m64 keep the payload as the top bits; fstp m32 keeps the top 23 bits, quieted
// a register significand is 64 bits with the integer bit: a double's 52 bits go to bits 62..11, a float's 23 to
// 62..40, so a float and a double nan compare as the x87 holds them
#include <type_traits>
#include <cstdint>
#include <cstring>

namespace bloomoo::objects::nan87 {

inline uint64_t bits(double v) {
    uint64_t u;
    std::memcpy(&u, &v, 8);
    return u;
}
inline uint32_t bits(float v) {
    uint32_t u;
    std::memcpy(&u, &v, 4);
    return u;
}
inline double dOf(uint64_t u) {
    double v;
    std::memcpy(&v, &u, 8);
    return v;
}
inline float fOf(uint32_t u) {
    float v;
    std::memcpy(&v, &u, 4);
    return v;
}

// a nan as the register holds it: the sign, the 64 bit significand, quiet or signalling
struct Reg {
    bool neg = false;
    uint64_t sig = 0;
    bool quiet = true;
};

inline constexpr Reg kIndefinite{true, 0xc000000000000000ull, true};

inline bool isNan(double v) { return v != v; }
inline bool isNan(float v) { return v != v; }
template <class T>
inline bool isNan(T) {
    return false;  // integers
}

inline Reg reg(double v) {
    const uint64_t u = bits(v);
    return {(u >> 63) != 0, (1ull << 63) | ((u & 0x000fffffffffffffull) << 11), ((u >> 51) & 1) != 0};
}
inline Reg reg(float v) {
    const uint32_t u = bits(v);
    return {(u >> 31) != 0, (1ull << 63) | ((uint64_t)(u & 0x7fffffu) << 40), ((u >> 22) & 1) != 0};
}

// two nan operands, or one (the other not a nan)
inline Reg pick(bool an, Reg a, bool bn, Reg b) {
    if (an && bn) {
        if (a.quiet != b.quiet) return a.quiet ? a : b;
        if (a.sig != b.sig) return a.sig > b.sig ? a : b;
        return a.neg ? b : a;
    }
    return an ? a : b;
}

// the register stored as a double or a float: quieted, the significand cut to the format's bits
inline double toDouble(Reg r) {
    return dOf((r.neg ? 1ull << 63 : 0) | 0x7ff8000000000000ull | ((r.sig >> 11) & 0x000fffffffffffffull));
}
inline float toFloat(Reg r) {
    return fOf((r.neg ? 1u << 31 : 0) | 0x7fc00000u | (uint32_t)((r.sig >> 40) & 0x7fffffu));
}

template <class R>
inline R store(Reg r) {
    if constexpr (sizeof(R) == 8)
        return toDouble(r);
    else
        return toFloat(r);
}

// the nan of a two operand operation whose host result r is a nan, from the operands (double, float or an integer)
template <class R, class A, class B>
[[gnu::noinline]] R binary(A a, B b) {
    const bool an = isNan(a), bn = isNan(b);
    if (!an && !bn) return store<R>(kIndefinite);
    Reg ra{}, rb{};
    if constexpr (!std::is_integral_v<A>) ra = reg(a);
    if constexpr (!std::is_integral_v<B>) rb = reg(b);
    return store<R>(pick(an, ra, bn, rb));
}
// one operand (fsqrt, fsin, fcos): its nan quieted, else the indefinite
template <class R, class A>
[[gnu::noinline]] R unary(A a) {
    return isNan(a) ? store<R>(reg(a)) : store<R>(kIndefinite);
}
// a float widened (fld m32) or a double narrowed (fstp m32): a nan keeps its sign and top payload bits, quieted
inline double widen(float f) { return isNan(f) ? toDouble(reg(f)) : (double)f; }
inline float narrow(double d) { return isNan(d) ? toFloat(reg(d)) : (float)d; }

}  // namespace bloomoo::objects::nan87
