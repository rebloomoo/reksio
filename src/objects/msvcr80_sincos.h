#pragma once
// msvcr80.dll's sin and cos, the ones the game ships, one line per instruction. the sse2 paths are 0x7818e178 and
// 0x7818c7e8, the _CI entries 0x7818e160 and 0x7818c7d0 only move st0 to the stack first. the entries 0x781841e0 (sin),
// 0x78184220 (_CIsin), 0x78183a80 (cos), 0x78183ac0 (_CIcos) take them when the flag at 0x781c5944 is set, mxcsr &
// 0x1f80 == 0x1f80 and the control word & 0x7f == 0x7f. neither test looks at flush to zero or at the precision bits,
// so both hold outside a step (0x1f80, 0x27f) and inside one (0x9f80, 0x7f, see x87_math.h), and the sse2 path runs in
// both, flushing only inside. the x87 paths are reached with the flag clear, and from the sse2 paths themselves for an
// infinity, a nan or |x| from 2^16 * 1.375 up (0x7818e322, 0x7818c974)
// the two sse2 paths are the same code with cos's addresses 0x1990 below sin's, and 0x781aab00 and 0x781b0410 hold the
// same table byte for byte, as do the constants at 0x781ab300 and 0x781b0c10. they differ in the index's 16, and for a
// small |x|. the addresses below are sin's
#include <cstdint>
#include "engine/int128.h"
#include "objects/msvcr80_asin.h"
#include "objects/x87_math.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::objects::msvcr80 {

// 0x781b0c10 and on, 0x781ab300 and on
inline constexpr uint64_t SC10 = 0xbfc5555555555555ull;   // 0x781b0c10
inline constexpr uint64_t SC18 = 0xbfe0000000000000ull;   // 0x781b0c18
inline constexpr uint64_t SC20 = 0x3f81111111111111ull;   // 0x781b0c20
inline constexpr uint64_t SC28 = 0x3fa5555555555555ull;   // 0x781b0c28
inline constexpr uint64_t SC30 = 0xbf2a01a01a01a01aull;   // 0x781b0c30
inline constexpr uint64_t SC38 = 0xbf56c16c16c16c17ull;   // 0x781b0c38
inline constexpr uint64_t SC40 = 0x3ec71de3a556c734ull;   // 0x781b0c40
inline constexpr uint64_t SC48 = 0x3efa01a01a01a01aull;   // 0x781b0c48
inline constexpr uint64_t SC50 = 0x40245f306dc9c883ull;   // 0x781b0c50, 32 / pi
inline constexpr uint64_t SC58 = 0x4338000000000000ull;   // 0x781b0c58, 2^52 + 2^51
inline constexpr uint64_t SC60 = 0x3d90b4611a600000ull;   // 0x781b0c60, both lanes
inline constexpr uint64_t SC70 = 0x3fb921fb54400000ull;   // 0x781b0c70
inline constexpr uint64_t SC78 = 0x3b63198a2e037073ull;   // 0x781b0c78
inline constexpr uint64_t SC90 = 0x3fefffffffffffffull;   // 0x781b0c90
inline constexpr uint64_t SC_ONE = 0x3ff0000000000000ull;  // 0x781ab390

// 0x781b0410 and 0x781aab00: 64 entries of 0x20 bytes
inline constexpr uint64_t TBL_SINCOS[64][4] = {
    {0x0000000000000000ull, 0x0000000000000000ull, 0x0000000000000000ull, 0x3ff0000000000000ull},
    {0xbf73b92e176d6d31ull, 0x3fb917a6bc29b42cull, 0xbc3e2718e0000000ull, 0x3ff0000000000000ull},
    {0xbf93ad06011469fbull, 0x3fc8f8b83c69a60bull, 0xbc626d19c0000000ull, 0x3ff0000000000000ull},
    {0xbfa60bea939d225aull, 0x3fd294062ed59f06ull, 0xbc75d28da0000000ull, 0x3ff0000000000000ull},
    {0xbfb37ca1866b95cfull, 0x3fd87de2a6aea963ull, 0xbc672cede0000000ull, 0x3ff0000000000000ull},
    {0xbfbe3a6873fa1279ull, 0x3fde2b5d3806f63bull, 0x3c5e0d8920000000ull, 0x3ff0000000000000ull},
    {0xbfc592675bc57974ull, 0x3fe1c73b39ae68c8ull, 0x3c8b25dd20000000ull, 0x3ff0000000000000ull},
    {0xbfcd0dfe53aba2fdull, 0x3fe44cf325091dd6ull, 0x3c68076a20000000ull, 0x3ff0000000000000ull},
    {0x3fca827999fcef32ull, 0x3fe6a09e667f3bcdull, 0xbc8bdd3420000000ull, 0x3fe0000000000000ull},
    {0x3fc133cc94247758ull, 0x3fe8bc806b151741ull, 0xbc82c5e120000000ull, 0x3fe0000000000000ull},
    {0x3fac73b39ae68c87ull, 0x3fea9b66290ea1a3ull, 0x3c39f630e0000000ull, 0x3fe0000000000000ull},
    {0xbf9d4a2c7f909c4eull, 0x3fec38b2f180bdb1ull, 0xbc76e0b180000000ull, 0x3fe0000000000000ull},
    {0xbfbe087565455a75ull, 0x3fed906bcf328d46ull, 0x3c7457e620000000ull, 0x3fe0000000000000ull},
    {0x3fa4a03176acf82dull, 0x3fee9f4156c62ddaull, 0x3c8760b1e0000000ull, 0x3fd0000000000000ull},
    {0xbfac1d1f0e5967d5ull, 0x3fef6297cff75cb0ull, 0x3c75621720000000ull, 0x3fd0000000000000ull},
    {0xbf9ba1650f592f50ull, 0x3fefd88da3d12526ull, 0xbc887df640000000ull, 0x3fc0000000000000ull},
    {0x0000000000000000ull, 0x3ff0000000000000ull, 0x0000000000000000ull, 0x0000000000000000ull},
    {0x3f9ba1650f592f50ull, 0x3fefd88da3d12526ull, 0xbc887df640000000ull, 0xbfc0000000000000ull},
    {0x3fac1d1f0e5967d5ull, 0x3fef6297cff75cb0ull, 0x3c75621720000000ull, 0xbfd0000000000000ull},
    {0xbfa4a03176acf82dull, 0x3fee9f4156c62ddaull, 0x3c8760b1e0000000ull, 0xbfd0000000000000ull},
    {0x3fbe087565455a75ull, 0x3fed906bcf328d46ull, 0x3c7457e620000000ull, 0xbfe0000000000000ull},
    {0x3f9d4a2c7f909c4eull, 0x3fec38b2f180bdb1ull, 0xbc76e0b180000000ull, 0xbfe0000000000000ull},
    {0xbfac73b39ae68c87ull, 0x3fea9b66290ea1a3ull, 0x3c39f630e0000000ull, 0xbfe0000000000000ull},
    {0xbfc133cc94247758ull, 0x3fe8bc806b151741ull, 0xbc82c5e120000000ull, 0xbfe0000000000000ull},
    {0xbfca827999fcef32ull, 0x3fe6a09e667f3bcdull, 0xbc8bdd3420000000ull, 0xbfe0000000000000ull},
    {0x3fcd0dfe53aba2fdull, 0x3fe44cf325091dd6ull, 0x3c68076a20000000ull, 0xbff0000000000000ull},
    {0x3fc592675bc57974ull, 0x3fe1c73b39ae68c8ull, 0x3c8b25dd20000000ull, 0xbff0000000000000ull},
    {0x3fbe3a6873fa1279ull, 0x3fde2b5d3806f63bull, 0x3c5e0d8920000000ull, 0xbff0000000000000ull},
    {0x3fb37ca1866b95cfull, 0x3fd87de2a6aea963ull, 0xbc672cede0000000ull, 0xbff0000000000000ull},
    {0x3fa60bea939d225aull, 0x3fd294062ed59f06ull, 0xbc75d28da0000000ull, 0xbff0000000000000ull},
    {0x3f93ad06011469fbull, 0x3fc8f8b83c69a60bull, 0xbc626d19c0000000ull, 0xbff0000000000000ull},
    {0x3f73b92e176d6d31ull, 0x3fb917a6bc29b42cull, 0xbc3e2718e0000000ull, 0xbff0000000000000ull},
    {0x0000000000000000ull, 0x0000000000000000ull, 0x0000000000000000ull, 0xbff0000000000000ull},
    {0x3f73b92e176d6d31ull, 0xbfb917a6bc29b42cull, 0x3c3e2718e0000000ull, 0xbff0000000000000ull},
    {0x3f93ad06011469fbull, 0xbfc8f8b83c69a60bull, 0x3c626d19c0000000ull, 0xbff0000000000000ull},
    {0x3fa60bea939d225aull, 0xbfd294062ed59f06ull, 0x3c75d28da0000000ull, 0xbff0000000000000ull},
    {0x3fb37ca1866b95cfull, 0xbfd87de2a6aea963ull, 0x3c672cede0000000ull, 0xbff0000000000000ull},
    {0x3fbe3a6873fa1279ull, 0xbfde2b5d3806f63bull, 0xbc5e0d8920000000ull, 0xbff0000000000000ull},
    {0x3fc592675bc57974ull, 0xbfe1c73b39ae68c8ull, 0xbc8b25dd20000000ull, 0xbff0000000000000ull},
    {0x3fcd0dfe53aba2fdull, 0xbfe44cf325091dd6ull, 0xbc68076a20000000ull, 0xbff0000000000000ull},
    {0xbfca827999fcef32ull, 0xbfe6a09e667f3bcdull, 0x3c8bdd3420000000ull, 0xbfe0000000000000ull},
    {0xbfc133cc94247758ull, 0xbfe8bc806b151741ull, 0x3c82c5e120000000ull, 0xbfe0000000000000ull},
    {0xbfac73b39ae68c87ull, 0xbfea9b66290ea1a3ull, 0xbc39f630e0000000ull, 0xbfe0000000000000ull},
    {0x3f9d4a2c7f909c4eull, 0xbfec38b2f180bdb1ull, 0x3c76e0b180000000ull, 0xbfe0000000000000ull},
    {0x3fbe087565455a75ull, 0xbfed906bcf328d46ull, 0xbc7457e620000000ull, 0xbfe0000000000000ull},
    {0xbfa4a03176acf82dull, 0xbfee9f4156c62ddaull, 0xbc8760b1e0000000ull, 0xbfd0000000000000ull},
    {0x3fac1d1f0e5967d5ull, 0xbfef6297cff75cb0ull, 0xbc75621720000000ull, 0xbfd0000000000000ull},
    {0x3f9ba1650f592f50ull, 0xbfefd88da3d12526ull, 0x3c887df640000000ull, 0xbfc0000000000000ull},
    {0x0000000000000000ull, 0xbff0000000000000ull, 0x0000000000000000ull, 0x0000000000000000ull},
    {0xbf9ba1650f592f50ull, 0xbfefd88da3d12526ull, 0x3c887df640000000ull, 0x3fc0000000000000ull},
    {0xbfac1d1f0e5967d5ull, 0xbfef6297cff75cb0ull, 0xbc75621720000000ull, 0x3fd0000000000000ull},
    {0x3fa4a03176acf82dull, 0xbfee9f4156c62ddaull, 0xbc8760b1e0000000ull, 0x3fd0000000000000ull},
    {0xbfbe087565455a75ull, 0xbfed906bcf328d46ull, 0xbc7457e620000000ull, 0x3fe0000000000000ull},
    {0xbf9d4a2c7f909c4eull, 0xbfec38b2f180bdb1ull, 0x3c76e0b180000000ull, 0x3fe0000000000000ull},
    {0x3fac73b39ae68c87ull, 0xbfea9b66290ea1a3ull, 0xbc39f630e0000000ull, 0x3fe0000000000000ull},
    {0x3fc133cc94247758ull, 0xbfe8bc806b151741ull, 0x3c82c5e120000000ull, 0x3fe0000000000000ull},
    {0x3fca827999fcef32ull, 0xbfe6a09e667f3bcdull, 0x3c8bdd3420000000ull, 0x3fe0000000000000ull},
    {0xbfcd0dfe53aba2fdull, 0xbfe44cf325091dd6ull, 0xbc68076a20000000ull, 0x3ff0000000000000ull},
    {0xbfc592675bc57974ull, 0xbfe1c73b39ae68c8ull, 0xbc8b25dd20000000ull, 0x3ff0000000000000ull},
    {0xbfbe3a6873fa1279ull, 0xbfde2b5d3806f63bull, 0xbc5e0d8920000000ull, 0x3ff0000000000000ull},
    {0xbfb37ca1866b95cfull, 0xbfd87de2a6aea963ull, 0x3c672cede0000000ull, 0x3ff0000000000000ull},
    {0xbfa60bea939d225aull, 0xbfd294062ed59f06ull, 0x3c75d28da0000000ull, 0x3ff0000000000000ull},
    {0xbf93ad06011469fbull, 0xbfc8f8b83c69a60bull, 0x3c626d19c0000000ull, 0x3ff0000000000000ull},
    {0xbf73b92e176d6d31ull, 0xbfb917a6bc29b42cull, 0x3c3e2718e0000000ull, 0x3ff0000000000000ull},
};

// flush to zero: asin's fzd when the mxcsr has it. a sum here is exact whenever it goes denormal, so only a product can
// land where the x86's test, on the result rounded to 53 bits with no lower bound on the exponent, differs from fzd's,
// on the result as rounded here: a product rounding up to the smallest normal is looked at again, scaled clear of the
// bottom. no denormals are zero, the operands count as they are
template <bool Ftz>
inline double scFlush(double v) {
    return Ftz ? fzd(v) : v;
}
template <bool Ftz>
inline double scAdd(double a, double b) {
    return scFlush<Ftz>(a + b);
}
template <bool Ftz>
inline double scSub(double a, double b) {
    return scFlush<Ftz>(a - b);
}
template <bool Ftz>
inline double scMul(double a, double b) {
    const double r = a * b;
    if (Ftz && (bits(r) & ABS) == 0x0010000000000000ull && std::fabs(a * 0x1p200 * b) < 0x1p-822) return real(bits(r) & SIGN);
    return scFlush<Ftz>(r);
}
template <bool Ftz>
inline Xmm scAddP(Xmm a, Xmm b) {
    return {scAdd<Ftz>(a.lo, b.lo), scAdd<Ftz>(a.hi, b.hi)};
}
template <bool Ftz>
inline Xmm scSubP(Xmm a, Xmm b) {
    return {scSub<Ftz>(a.lo, b.lo), scSub<Ftz>(a.hi, b.hi)};
}
template <bool Ftz>
inline Xmm scMulP(Xmm a, Xmm b) {
    return {scMul<Ftz>(a.lo, b.lo), scMul<Ftz>(a.hi, b.hi)};
}

// 0x7818e195 to 0x7818e2c5, 0x7818c805 to 0x7818c935: the index's base is the one difference. x1's high lane holds k
// and gets a product at 0x7818e280 with a lane of xmm7 the code never sets; nothing reads it after, so it is left out
template <bool Ftz>
inline double sinCosCore(double arg, uint32_t base) {
    double x0l = arg;
    double x1 = scMul<Ftz>(real(SC50), x0l);  // 0x7818e195, 0x7818e19d
    const double x2s = real(SC58);            // 0x7818e1a1
    // 0x7818e1a9's cvtsd2si rounds as this add and subtract do: to nearest, ties to even, and x1 is under 2^21. it is
    // computed from them, since the platform's conversions truncate
    x1 = scAdd<Ftz>(x1, x2s);                 // 0x7818e1ad
    x1 = scSub<Ftz>(x1, x2s);                 // 0x7818e1b9
    uint32_t edx = (uint32_t)(int32_t)x1;     // 0x7818e1a9
    double x3 = real(SC70);                   // 0x7818e1b1
    Xmm x2 = loadApd(SC60, SC60);             // 0x7818e1bd
    x3 = scMul<Ftz>(x3, x1);                  // 0x7818e1c5
    const double k = x1;                      // 0x7818e1c9
    edx += base;                              // 0x7818e1cd
    double x4 = x0l;                          // 0x7818e1d3
    edx &= 0x3f;                              // 0x7818e1d7
    Xmm x5 = loadApd(SC40, SC48);             // 0x7818e1da
    const uint64_t* t = TBL_SINCOS[edx];      // 0x7818e1e2, 0x7818e1e8, 0x7818e1eb
    x2 = scMulP<Ftz>(x2, {k, k});             // 0x7818e1ed
    x0l = scSub<Ftz>(x0l, x3);                // 0x7818e1f1
    x1 = scMul<Ftz>(x1, real(SC78));          // 0x7818e1f5
    x4 = scSub<Ftz>(x4, x3);                  // 0x7818e1fd
    double x7 = real(t[1]);                   // 0x7818e201
    Xmm x0 = {x0l, x0l};                      // 0x7818e206
    x3 = x4;                                  // 0x7818e20a
    x4 = scSub<Ftz>(x4, x2.lo);               // 0x7818e20e
    x5 = scMulP<Ftz>(x5, x0);                 // 0x7818e212
    x0 = scSubP<Ftz>(x0, x2);                 // 0x7818e216
    Xmm x6 = loadApd(SC20, SC28);             // 0x7818e21a
    x7 = scMul<Ftz>(x7, x4);                  // 0x7818e222
    x3 = scSub<Ftz>(x3, x4);                  // 0x7818e226
    x5 = scMulP<Ftz>(x5, x0);                 // 0x7818e22a
    x0 = scMulP<Ftz>(x0, x0);                 // 0x7818e22e
    x3 = scSub<Ftz>(x3, x2.lo);               // 0x7818e232
    x2 = loadApd(t[0], t[1]);                 // 0x7818e236
    x1 = scSub<Ftz>(x1, x3);                  // 0x7818e23a
    x3 = real(t[3]);                          // 0x7818e23e
    x2.lo = scAdd<Ftz>(x2.lo, x3);            // 0x7818e243
    x7 = scSub<Ftz>(x7, x2.lo);               // 0x7818e247
    x2.lo = scMul<Ftz>(x2.lo, x4);            // 0x7818e24b
    x6 = scMulP<Ftz>(x6, x0);                 // 0x7818e24f
    x3 = scMul<Ftz>(x3, x4);                  // 0x7818e253
    x2 = scMulP<Ftz>(x2, x0);                 // 0x7818e257
    x0 = scMulP<Ftz>(x0, x0);                 // 0x7818e25b
    x5 = scAddP<Ftz>(x5, loadApd(SC30, SC38));  // 0x7818e25f
    x4 = scMul<Ftz>(x4, real(t[0]));          // 0x7818e267
    x6 = scAddP<Ftz>(x6, loadApd(SC10, SC18));  // 0x7818e26b
    x5 = scMulP<Ftz>(x5, x0);                 // 0x7818e273
    x0.lo = x3;                               // 0x7818e277
    x3 = scAdd<Ftz>(x3, real(t[1]));          // 0x7818e27b
    x1 = scMul<Ftz>(x1, x7);                  // 0x7818e280
    x7 = x4;                                  // 0x7818e284
    x4 = scAdd<Ftz>(x4, x3);                  // 0x7818e288
    x6 = scAddP<Ftz>(x6, x5);                 // 0x7818e28c
    double x5l = real(t[1]);                  // 0x7818e290
    x5l = scSub<Ftz>(x5l, x3);                // 0x7818e295
    x3 = scSub<Ftz>(x3, x4);                  // 0x7818e299
    x1 = scAdd<Ftz>(x1, real(t[2]));          // 0x7818e29d
    x6 = scMulP<Ftz>(x6, x2);                 // 0x7818e2a2
    x5l = scAdd<Ftz>(x5l, x0.lo);             // 0x7818e2a6
    x3 = scAdd<Ftz>(x3, x7);                  // 0x7818e2aa
    x1 = scAdd<Ftz>(x1, x5l);                 // 0x7818e2ae
    x1 = scAdd<Ftz>(x1, x3);                  // 0x7818e2b2
    x1 = scAdd<Ftz>(x1, x6.lo);               // 0x7818e2b6
    x1 = scAdd<Ftz>(x1, x6.hi);               // 0x7818e2ba, 0x7818e2be
    return scAdd<Ftz>(x4, x1);                // 0x7818e2c5
}

// 0x7818e17e to 0x7818e18f, 0x7818c7ee to 0x7818c7ff: the word that sorts x, its exponent and top mantissa bits less
// 0x3030. what comes back: 0 the core, -1 under it, 1 over it, for the x87 path
inline int sinCosRange(double arg) {
    const uint16_t ax = (uint16_t)(((uint32_t)(bits(arg) >> 48) & 0x7fff) - 0x3030);
    if (ax <= 0x10c5) return 0;
    return (int16_t)ax > 0x10c5 ? 1 : -1;
}

// 0x7818e2d9 to 0x7818e31e: under 2^-252. a zero or a denormal is multiplied by the constant under 1 and the rest stay
// as they are. 0x7818e2fc's three operations end in a register nothing reads, the result is xmm0
template <bool Ftz>
inline double sinUnder(double arg) {
    const uint16_t ax = (uint16_t)(((uint32_t)(bits(arg) >> 48) & 0x7fff) - 0x3030);
    if ((ax >> 4) == 0xcfd) return scMul<Ftz>(arg, real(SC90));  // 0x7818e2dc to 0x7818e2e6
    return arg;
}

// 0x7818c949 to 0x7818c96c: 1 less |x|
template <bool Ftz>
inline double cosUnder(double arg) {
    return scSub<Ftz>(real(SC_ONE), real(bits(arg) & ABS));
}

// the two sse2 paths. x87's result for the arguments that go there comes from sinX87 and cosX87
template <bool Ftz>
inline double sinSse2(double arg) {
    return sinCosRange(arg) == 0 ? sinCosCore<Ftz>(arg, 0x1c7600u) : sinUnder<Ftz>(arg);
}
template <bool Ftz>
inline double cosSse2(double arg) {
    return sinCosRange(arg) == 0 ? sinCosCore<Ftz>(arg, 0x1c7610u) : cosUnder<Ftz>(arg);
}

// fsin's and fcos's reduction. the instructions take x modulo pi / 2 with 66 bits of pi, 0xc90fdaa22168c234c at 2^-66,
// so that near a multiple of pi / 2 the result is not the true sine. here that is long division on the exact integer:
// the magnitude's bits, then that many zeros, over pi / 2 at 2^-67. the quadrant is the quotient's low two bits, to
// nearest. |x| under pi / 4 is not reduced. what intel documents is the 66 bits: that the microcode's last bit agrees
// with a result worked out to 64 bits from this remainder is not proven, and other makers' x87s may differ
inline void x87ReducedSinCos(u128 mag, int zeros, x87::DD& s, x87::DD& c) {
    const u128 q = (u128(0xcull) << 64) | u128(0x90fdaa22168c234cull);
    u128 r = 0;
    unsigned k = 0;
    for (int i = 127; i >= -zeros; i--) {
        const unsigned bit = i >= 0 ? (unsigned)(uint64_t)(mag >> i) & 1u : 0u;
        r = (r << 1) | u128(bit);
        k <<= 1;
        if (r >= q) {
            r -= q;
            k |= 1u;
        }
    }
    bool negative = false;
    if (r * u128(2) > q || (r * u128(2) == q && (k & 1u))) {
        r = q - r;
        negative = true;
        k++;
    }
    x87::DD a = x87::quick(std::ldexp((double)(uint64_t)(r >> 34), -33), std::ldexp((double)(uint64_t)(r & u128(0x3ffffffffull)), -67));
    if (negative) a = x87::neg(a);
    x87::DD ss, cc;
    x87::sinCosSmall(a, ss, cc);
    switch (k & 3u) {
        case 0: s = ss; c = cc; break;
        case 1: s = cc; c = x87::neg(ss); break;
        case 2: s = x87::neg(ss); c = x87::neg(cc); break;
        default: s = x87::neg(cc); c = ss; break;
    }
}

// the x87's fsin and fcos of a finite double, 64 bits out. from 2^63 up they set c2 and do nothing: 0x781842b2 takes an
// fprem1 by the tbyte at 0x781a915a, 0xc90fdaa22168c235 as an integer, pi * 2^62, and goes again. fprem1 is exact, and
// here long division again, ties to the even quotient
inline void x87SinCos(double arg, x87::DD& s, x87::DD& c) {
    const uint64_t b = bits(arg);
    const double mag = real(b & ABS);
    const bool negative = (b >> 63) != 0;
    if (mag < 0x1p-60) {
        // 64 bits cannot hold what the series adds, and a denormal would not get through round64
        s = {mag, 0.0};
        c = {1.0, 0.0};
        if (negative) s = x87::neg(s);
        return;
    }
    if (mag < 0x1.921fb54442d18p-1) {
        x87::sinCosSmall({mag, 0.0}, s, c);
    } else {
        const int ex = (int)((b >> 52) & 0x7ff) - 1075;
        const uint64_t m = (b & 0x000fffffffffffffull) | 0x0010000000000000ull;
        if (ex + 52 < 63) {
            x87ReducedSinCos(m, ex + 67, s, c);  // |x| from pi / 4 is at least 2^-1, so the zeros are not negative
        } else {
            const u128 d = 0xc90fdaa22168c235ull;
            u128 r = m;
            unsigned odd = 0;
            for (int i = 0; i < ex; i++) {
                r <<= 1;
                odd = 0;
                if (r >= d) {
                    r -= d;
                    odd = 1;
                }
            }
            bool flip = false;
            if (r * u128(2) > d || (r * u128(2) == d && odd)) {
                r = d - r;
                flip = true;
            }
            x87ReducedSinCos(r, 67, s, c);
            if (flip) s = x87::neg(s);
        }
    }
    if (negative) s = x87::neg(s);
    s = x87::round64(s);
    c = x87::round64(c);
}

// the fsin or fcos and what 0x7818bb4b does after: at 0x27f it returns the register. another control word with the
// inexact masked sees the inexact flag up, fsin of a nonzero always leaves it, and goes through 0x7818ba57 with code 8:
// 0x7818ba60 stores to a double and 0x7818ba83 loads it back, and code 8 skips the matherr at 0x78190a68. no code
// stores to 0x781c44b0 by its address, so the arm it guards, 0x7818bb3e, is not taken
inline x87::DD x87Out(x87::DD v, unsigned cw) {
    if (cw == 0x27f || v.h == 0.0) return v;
    return {v.l == 0.0 ? v.h : v.h + v.l, 0.0};
}

// 0x7818426f on, 0x78183b0f on: fldcw to 0x27f is 0x78184287, the rest above
inline x87::DD sinX87(double arg, unsigned cw) {
    const uint64_t b = bits(arg);
    if ((b >> 52 & 0x7ff) == 0x7ff) {
        // 0x781842cf: a nan is quieted by the fadd at 0x7818bad9 or is quiet already. an infinity gets the indefinite at
        // 0x781c3170, both through 0x7818ba57 as a double
        if ((b & 0x000fffffffffffffull) != 0) return {real(b | 0x0008000000000000ull), 0.0};
        return {real(0xfff8000000000000ull), 0.0};
    }
    x87::DD s, c;
    x87SinCos(arg, s, c);
    return x87Out(s, cw);
}
inline x87::DD cosX87(double arg, unsigned cw) {
    const uint64_t b = bits(arg);
    if ((b >> 52 & 0x7ff) == 0x7ff) {
        if ((b & 0x000fffffffffffffull) != 0) return {real(b | 0x0008000000000000ull), 0.0};  // 0x78183b6f
        return {real(0xfff8000000000000ull), 0.0};
    }
    x87::DD s, c;
    x87SinCos(arg, s, c);
    return x87Out(c, cw);
}

// 0x781841e0, 0x78184220
inline x87::DD sinEntry(double arg, unsigned mxcsr, unsigned cw) {
    if (sse2Flag && (mxcsr & 0x1f80) == 0x1f80 && (cw & 0x7f) == 0x7f && sinCosRange(arg) <= 0) {
        return {(mxcsr & 0x8000) ? sinSse2<true>(arg) : sinSse2<false>(arg), 0.0};
    }
    return sinX87(arg, cw);
}
// 0x78183a80, 0x78183ac0
inline x87::DD cosEntry(double arg, unsigned mxcsr, unsigned cw) {
    if (sse2Flag && (mxcsr & 0x1f80) == 0x1f80 && (cw & 0x7f) == 0x7f && sinCosRange(arg) <= 0) {
        return {(mxcsr & 0x8000) ? cosSse2<true>(arg) : cosSse2<false>(arg), 0.0};
    }
    return cosX87(arg, cw);
}

// what st0 becomes at an fstp to a double
inline double fstDouble(x87::DD v) { return v.l == 0.0 ? v.h : v.h + v.l; }

}  // namespace bloomoo::objects::msvcr80
