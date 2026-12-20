#pragma once
// msvcr80.dll's exp and floor, the ones rikn and rikwa ship, as far as the dlls' float wrappers call them (_CIexp
// through the import thunks N 0x1015b4d2 / W 0x1015bd72, floor through N 0x1015b4d8 / W 0x1015bd78; see
// engine/mathwrap_rikn_rikwa.h). read with REA ghidra (the crt job server): _CIexp 0x78183c1c,
// its sse2 path 0x7818ca80 (fstp st0 to the stack, movq to xmm0) -> 0x7818ca9e, floor 0x7818ae10. both take the sse2
// path when the flag at 0x781c5944 is set, mxcsr & 0x1f80 == 0x1f80 and the control word & 0x7f == 0x7f, which holds
// for every control word and mxcsr the dlls run with (0x27f, and 0x7f / 0x9f80 inside a newton step). the error exits
// call ___libm_error_support 0x78190443 (codes 0xe, 0xf, 0x3ea, 0x3ed): with no user matherr it sets errno and gives
// the value back as it was
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "objects/msvcr80_asin.h"
#include "objects/msvcr80_sincos.h"
#include "objects/x87_math.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::objects::msvcr80 {

// 0x781ab3c0 .. 0x781ab450: each the same in both lanes unless two are given (low lane, high lane)
inline constexpr uint64_t EX_EXPMASK = 0xfff0000000000000ull;  // 0x781ab3c0
inline constexpr uint64_t EX_KMASK = 0x00000000ffffffc0ull;    // 0x781ab3d0
inline constexpr uint64_t EX_BIAS = 0x000000000000ffc0ull;     // 0x781ab3e0
inline constexpr uint64_t EX_SHIFT = 0x4338000000000000ull;    // 0x781ab3f0, 2^52 + 2^51
inline constexpr uint64_t EX_K = 0x40571547652b82feull;        // 0x781ab410, 64 / ln 2
inline constexpr uint64_t EX_L1 = 0x3f862e42fefa0000ull;       // 0x781ab420, ln 2 / 64, the high part
inline constexpr uint64_t EX_L2 = 0x3d1cf79abc9e3b3aull;       // 0x781ab430, the low part
inline constexpr uint64_t EX_A0 = 0x3f811074b1d108e5ull, EX_A1 = 0x3fc555555566a45aull;  // 0x781ab440
inline constexpr uint64_t EX_B0 = 0x3fa5555726eced80ull, EX_B1 = 0x3fdfffffffffe17bull;  // 0x781ab450
inline constexpr uint64_t EX_ONE = 0x3ff0000000000000ull;      // 0x781ab860
inline constexpr uint64_t EX_INF = 0x7ff0000000000000ull;      // 0x781ab880
inline constexpr uint64_t EX_ZERO = 0x0000000000000000ull;     // 0x781ab888
inline constexpr uint64_t EX_MAX = 0x7fefffffffffffffull;      // 0x781ab890
inline constexpr uint64_t EX_MIN = 0x0010000000000000ull;      // 0x781ab898
// 0x781ab460: 2^(j / 64) as a correction (low qword) and its mantissa bits (high qword)
inline constexpr uint64_t EX_TBL[64][2] = {
    {0x0000000000000000ull, 0x0000000000000000ull},
    {0x3cad7bbf0e03754dull, 0x00002c9a3e778060ull},
    {0x3c8cd2523567f613ull, 0x000059b0d3158574ull},
    {0x3c60f74e61e6c861ull, 0x0000874518759bc8ull},
    {0x3c979aa65d837b6cull, 0x0000b5586cf9890full},
    {0x3c3ebe3d702f9cd1ull, 0x0000e3ec32d3d1a2ull},
    {0x3ca3516e1e63bcd8ull, 0x00011301d0125b50ull},
    {0x3ca4c55426f0387bull, 0x0001429aaea92ddfull},
    {0x3ca9515362523fb6ull, 0x000172b83c7d517aull},
    {0x3c8b898c3f1353bfull, 0x0001a35beb6fcb75ull},
    {0x3c9aecf73e3a2f5full, 0x0001d4873168b9aaull},
    {0x3c8a6f4144a6c38dull, 0x0002063b88628cd6ull},
    {0x3c968efde3a8a894ull, 0x0002387a6e756238ull},
    {0x3c80472b981fe7f2ull, 0x00026b4565e27cddull},
    {0x3c82f7e16d09ab31ull, 0x00029e9df51fdee1ull},
    {0x3c8b3782720c0ab3ull, 0x0002d285a6e4030bull},
    {0x3c834d754db0abb6ull, 0x000306fe0a31b715ull},
    {0x3c8fdd395dd3f84aull, 0x00033c08b26416ffull},
    {0x3ca12f8ccc187d29ull, 0x000371a7373aa9caull},
    {0x3ca7d229738b5e8bull, 0x0003a7db34e59ff6ull},
    {0x3c859f48a72a4c6dull, 0x0003dea64c123422ull},
    {0x3ca8b846259d9205ull, 0x0004160a21f72e29ull},
    {0x3c4363ed60c2ac12ull, 0x00044e086061892dull},
    {0x3c6ecce1daa10379ull, 0x000486a2b5c13cd0ull},
    {0x3c7690cebb7aafb0ull, 0x0004bfdad5362a27ull},
    {0x3ca083cc9b282a09ull, 0x0004f9b2769d2ca6ull},
    {0x3ca509b0c1aae707ull, 0x0005342b569d4f81ull},
    {0x3c93350518fdd78eull, 0x00056f4736b527daull},
    {0x3c9063e1e21c5409ull, 0x0005ab07dd485429ull},
    {0x3c9432e62b64c035ull, 0x0005e76f15ad2148ull},
    {0x3ca0128499f08c0aull, 0x0006247eb03a5584ull},
    {0x3c99f0870073dc06ull, 0x0006623882552224ull},
    {0x3c998d4d0da05571ull, 0x0006a09e667f3bccull},
    {0x3ca52bb986ce4786ull, 0x0006dfb23c651a2eull},
    {0x3ca32092206f0dabull, 0x00071f75e8ec5f73ull},
    {0x3ca061228e17a7a6ull, 0x00075feb564267c8ull},
    {0x3ca244ac461e9f86ull, 0x0007a11473eb0186ull},
    {0x3c65ebe1abd66c55ull, 0x0007e2f336cf4e62ull},
    {0x3c96fe9fbbff67d0ull, 0x00082589994cce12ull},
    {0x3c951f1414c801dfull, 0x000868d99b4492ecull},
    {0x3c8db72fc1f0eab4ull, 0x0008ace5422aa0dbull},
    {0x3c7bf68359f35f44ull, 0x0008f1ae99157736ull},
    {0x3ca360ba9c06283cull, 0x00093737b0cdc5e4ull},
    {0x3c95e8d120f962aaull, 0x00097d829fde4e4full},
    {0x3c71affc2b91ce27ull, 0x0009c49182a3f090ull},
    {0x3c9b6d34589a2ebdull, 0x000a0c667b5de564ull},
    {0x3c95277c9ab89880ull, 0x000a5503b23e255cull},
    {0x3c8469846e735ab3ull, 0x000a9e6b5579fdbfull},
    {0x3c8c1a7792cb3387ull, 0x000ae89f995ad3adull},
    {0x3ca22466dc2d1d96ull, 0x000b33a2b84f15faull},
    {0x3ca1112eb19505aeull, 0x000b7f76f2fb5e46ull},
    {0x3c74ffd70a5fddcdull, 0x000bcc1e904bc1d2ull},
    {0x3c736eae30af0cb3ull, 0x000c199bdd85529cull},
    {0x3c84e08fd10959acull, 0x000c67f12e57d14bull},
    {0x3c676b2c6c921968ull, 0x000cb720dcef9069ull},
    {0x3c93700936df99b3ull, 0x000d072d4a07897bull},
    {0x3c74a385a63d07a7ull, 0x000d5818dcfba487ull},
    {0x3c8e5a50d5c192acull, 0x000da9e603db3285ull},
    {0x3c98bb731c4a9792ull, 0x000dfc97337b9b5eull},
    {0x3c74b604603a88d3ull, 0x000e502ee78b3ff6ull},
    {0x3c916f2792094926ull, 0x000ea4afa2a490d9ull},
    {0x3c8ec3bc41aa2008ull, 0x000efa1bee615a27ull},
    {0x3c8a64a931d185eeull, 0x000f50765b6e4540ull},
    {0x3c77893b4d91cd9dull, 0x000fa7c1819e90d8ull},
};

// the fstp to a double of what the x87 holds (64 bits of mantissa, an exponent range wider than a double's) times
// 2^e: to nearest, ties to even, a denormal rounded once from all the bits
inline double stDoubleScaled(x87::DD v, int e) {
    if (v.h == 0.0 || !std::isfinite(v.h)) return std::ldexp(v.h, e);
    int eh = 0;
    i128 m = (i128)(int64_t)std::ldexp(std::frexp(v.h, &eh), 53);
    int ex = eh - 53;
    if (v.l != 0.0) {
        int el = 0;
        const i128 ml = (i128)(int64_t)std::ldexp(std::frexp(v.l, &el), 53);
        const int exl = el - 53;
        if (exl < ex) {
            m *= i128(1) << (ex - exl);
            ex = exl;
        }
        m += ml * (i128(1) << (exl - ex));
    }
    ex += e;
    const bool neg = m < i128(0);
    u128 a = neg ? (u128)(-m) : (u128)m;
    int nb = 0;
    for (u128 t = a; (bool)t; t >>= 1) nb++;
    const int lsb = std::max(ex + nb - 1 - 52, -1074);
    const int sh = lsb - ex;
    if (sh > 0) {
        if (sh >= 127) {
            a = 0;
        } else {
            const u128 one = 1, rem = a & ((one << sh) - one), half = one << (sh - 1);
            a >>= sh;
            if (rem > half || (rem == half && (bool)(a & one))) a++;
        }
        ex = lsb;
    }
    const double r = std::ldexp((double)(uint64_t)a, ex);
    return neg ? -r : r;
}

// 0x7818ca9e (from 0x7818ca80: st0 stored as a double and taken into xmm0); every exit flds a double
template <bool Ftz>
inline double expSse2(double x) {
    const uint64_t xb = bits(x);
    const uint32_t e16 = (uint32_t)(xb >> 48) & 0x7fff;         // 0x7818cac2
    if ((int32_t)((0x408fu - e16) | (e16 - 0x3c90u)) >= 0) {  // 0x7818cada: 2^-54 <= |x| < 1024
        const double t = scAdd<Ftz>(scMul<Ftz>(real(EX_K), x), real(EX_SHIFT));     // 0x7818cae6, 0x7818caea
        const double n = scSub<Ftz>(t, real(EX_SHIFT));                             // 0x7818caf2
        const double a = scMul<Ftz>(real(EX_L1), n), c = scMul<Ftz>(real(EX_L2), n);  // 0x7818caf6, 0x7818cb02
        const uint32_t m = (uint32_t)bits(t);                                       // 0x7818cb12
        const uint32_t j = m & 0x3f;                                                // 0x7818cb18
        const int32_t k = (int32_t)m >> 6;                                          // 0x7818cb1e
        const double r = scSub<Ftz>(scSub<Ftz>(x, a), c);                           // 0x7818cb0e, 0x7818cb23
        const double p0 = scMul<Ftz>(real(EX_A0), r), p1 = scMul<Ftz>(real(EX_A1), r);  // 0x7818cb2f
        const double r2 = scMul<Ftz>(r, r);                                         // 0x7818cb37, both lanes
        const double q0 = scAdd<Ftz>(real(EX_B0), p0), q1 = scAdd<Ftz>(real(EX_B1), p1);  // 0x7818cb3b
        const double r4 = scMul<Ftz>(r2, r2);                                       // 0x7818cb3f, the low lane
        double s = scAdd<Ftz>(r, real(EX_TBL[j][0]));                                // 0x7818cb43
        const uint64_t m7 = ((bits(t) & EX_KMASK) + EX_BIAS) << 46;                 // 0x7818cb53 .. 0x7818cb63
        const double h0 = scMul<Ftz>(r4, q0), h1 = scMul<Ftz>(r2, q1);              // 0x7818cb68
        s = scAdd<Ftz>(s, h0);                                                      // 0x7818cb6c
        const double scale = real(EX_TBL[j][1] | m7);                               // 0x7818cb70
        const double res = scAdd<Ftz>(h1, s);                                       // 0x7818cb74, 0x7818cb78
        if ((uint32_t)(k + 0x37e) <= 0x77cu) return scAdd<Ftz>(scMul<Ftz>(res, scale), scale);  // 0x7818cb8a, 0x7818cb91
        // 0x7818cba3: the scale split in two, the product and the sum on the x87 with the precision at 64 bits
        // (cw | 0x300)
        const int32_t k1 = k >> 1, k2 = k - k1;
        const double s1 = real((bits(scale) & ~EX_EXPMASK) | ((uint64_t)(uint32_t)(k1 + 0x3ff) << 52));  // 0x7818cbc2 .. 0x7818cbdc
        const x87::DD pr = x87::round64(x87::prod(res, s1));        // 0x7818cc01
        const x87::DD sum = x87::round64(x87::add({s1, 0.0}, pr));  // 0x7818cc03
        // 0x7818cc0d: times 2^k2, exact in the x87's range; 0x7818cc0f the fstp to a double. an infinity (0xe) or a
        // denormal / zero (0xf) goes through ___libm_error_support and comes back unchanged
        return stDoubleScaled(sum, k2);
    }
    const uint32_t hi = (uint32_t)(xb >> 32) & 0x7fffffffu;  // 0x7818cd0e
    if (hi < 0x40900000u) return scAdd<Ftz>(x, real(EX_ONE));  // 0x7818cd1e: |x| < 2^-54
    if (hi < 0x7ff00000u) {
        // 0x7818ccb5 / 0x7818ccc8: dbl_max squared (0xe) or dbl_min squared (0xf), the value back unchanged
        return (xb >> 63) ? scMul<Ftz>(real(EX_MIN), real(EX_MIN)) : scMul<Ftz>(real(EX_MAX), real(EX_MAX));
    }
    if (hi == 0x7ff00000u && (uint32_t)xb == 0) return (xb >> 63) ? real(EX_ZERO) : real(EX_INF);  // 0x7818ccf6
    // 0x7818cd04: a nan, code 0x3ea, the value as it was; the fld of a signalling nan quiets it
    return real(xb | 0x0008000000000000ull);
}

// _CIexp 0x78183c1c: st0 in, st0 out
inline x87::DD expEntry(double arg, unsigned mxcsr, unsigned cw) {
    if (sse2Flag && (mxcsr & 0x1f80) == 0x1f80 && (cw & 0x7f) == 0x7f)
        return {(mxcsr & 0x8000) ? expSse2<true>(arg) : expSse2<false>(arg), 0.0};
    // 0x78183c61: __cintrindisp1 to the x87 exp. not reached: every control word and mxcsr of the dlls has all the
    // exceptions masked, and the flag is the cpuid's sse2 bit (set here)
    return {std::exp(arg), 0.0};
}

// floor 0x7818ae10 (cdecl, a double on the stack, the result in st0)
inline double floorEntry(double x, unsigned mxcsr, unsigned cw) {
    const uint64_t xb = bits(x);
    if (sse2Flag && (mxcsr & 0x1f80) == 0x1f80 && (cw & 0x7f) == 0x7f) {
        const uint32_t se = (uint32_t)(xb >> 52);  // the sign and the exponent
        const uint32_t sh = 0x433 - (se & 0x7ff);
        const auto cut = [&] { return real(sh >= 64 ? 0 : (xb >> sh) << sh); };
        if ((se & 0x800) == 0) {
            if (se < 0x3ff) return 0.0;
            if (se < 0x433) return cut();
        } else {
            // 0x781a78d0 holds -0.0: a -0 stays -0, anything below it in (-1, 0) is -1
            if (se < 0xbff) return real(((x < -0.0) ? ~0ull : 0x8000000000000000ull) & 0xbff0000000000000ull);
            if (se < 0xc33) {
                const double t = cut();
                return t - real(x < t ? EX_ONE : 0);
            }
        }
        // an integer already, an infinity, or a nan (code 0x3ed, the value unchanged); the fld quiets a signalling nan
        return (xb & ABS) > EX_INF ? real(xb | 0x0008000000000000ull) : x;
    }
    // the x87 path (__frnd with the rounding down, the nan arms): not reached, for the reason in expEntry
    if (std::isnan(x)) return real(xb | 0x0008000000000000ull);
    return std::floor(x);
}

}  // namespace bloomoo::objects::msvcr80
