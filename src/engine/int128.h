#pragma once
// 128 bit integers for the crt ports' wide arithmetic (msvcr80's fsin / fcos reduction, the fstp of a wide value, the
// 96 bit mantissas of ___mtold12 and _fltout): the compiler's own where it has one (gcc and clang on 64 bit targets and
// wasm32), else these, which give the same bits (32 bit x86: the windows i686 build; BLOOMOO_SOFT_INT128 forces them,
// tests/test_int128.cpp compares the two). only what the ports use is here
#include <cstdint>

namespace bloomoo {

struct U128Soft {
    uint64_t lo = 0, hi = 0;
    constexpr U128Soft() = default;
    constexpr U128Soft(uint64_t v) : lo(v) {}
    constexpr U128Soft(uint64_t h, uint64_t l) : lo(l), hi(h) {}
    constexpr explicit operator uint64_t() const { return lo; }
    constexpr explicit operator bool() const { return lo || hi; }

    friend constexpr U128Soft operator|(U128Soft a, U128Soft b) { return {a.hi | b.hi, a.lo | b.lo}; }
    friend constexpr U128Soft operator&(U128Soft a, U128Soft b) { return {a.hi & b.hi, a.lo & b.lo}; }
    friend constexpr U128Soft operator~(U128Soft a) { return {~a.hi, ~a.lo}; }
    friend constexpr U128Soft operator+(U128Soft a, U128Soft b) {
        const uint64_t l = a.lo + b.lo;
        return {a.hi + b.hi + (l < a.lo ? 1u : 0u), l};
    }
    friend constexpr U128Soft operator-(U128Soft a, U128Soft b) {
        const uint64_t l = a.lo - b.lo;
        return {a.hi - b.hi - (a.lo < b.lo ? 1u : 0u), l};
    }
    // the low 128 bits of the product
    friend constexpr U128Soft operator*(U128Soft a, U128Soft b) {
        const uint64_t a0 = a.lo & 0xffffffffu, a1 = a.lo >> 32, b0 = b.lo & 0xffffffffu, b1 = b.lo >> 32;
        const uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
        const uint64_t mid = (p00 >> 32) + (p01 & 0xffffffffu) + (p10 & 0xffffffffu);
        const uint64_t lo = (mid << 32) | (p00 & 0xffffffffu);
        const uint64_t hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32) + a.lo * b.hi + a.hi * b.lo;
        return {hi, lo};
    }
    friend constexpr U128Soft operator<<(U128Soft a, int n) {
        if (n <= 0) return a;
        if (n >= 128) return {};
        if (n >= 64) return {a.lo << (n - 64), 0};
        return {(a.hi << n) | (a.lo >> (64 - n)), a.lo << n};
    }
    friend constexpr U128Soft operator>>(U128Soft a, int n) {
        if (n <= 0) return a;
        if (n >= 128) return {};
        if (n >= 64) return {0, a.hi >> (n - 64)};
        return {a.hi >> n, (a.lo >> n) | (a.hi << (64 - n))};
    }
    friend constexpr bool operator==(U128Soft a, U128Soft b) { return a.hi == b.hi && a.lo == b.lo; }
    friend constexpr bool operator!=(U128Soft a, U128Soft b) { return !(a == b); }
    friend constexpr bool operator<(U128Soft a, U128Soft b) { return a.hi < b.hi || (a.hi == b.hi && a.lo < b.lo); }
    friend constexpr bool operator>(U128Soft a, U128Soft b) { return b < a; }
    friend constexpr bool operator<=(U128Soft a, U128Soft b) { return !(b < a); }
    friend constexpr bool operator>=(U128Soft a, U128Soft b) { return !(a < b); }
    U128Soft& operator<<=(int n) { return *this = *this << n; }
    U128Soft& operator>>=(int n) { return *this = *this >> n; }
    U128Soft& operator-=(U128Soft b) { return *this = *this - b; }
    U128Soft& operator+=(U128Soft b) { return *this = *this + b; }
    U128Soft& operator&=(U128Soft b) { return *this = *this & b; }
    U128Soft& operator++() { return *this = *this + 1; }
    U128Soft operator++(int) {
        const U128Soft t = *this;
        ++*this;
        return t;
    }
};

// two's complement in 128 bits: what stDoubleScaled needs (a signed mantissa, shifts by powers of two, its sign)
struct I128Soft {
    U128Soft u;
    constexpr I128Soft() = default;
    constexpr I128Soft(int64_t v) : u(v < 0 ? ~0ull : 0ull, (uint64_t)v) {}
    constexpr explicit I128Soft(U128Soft v) : u(v) {}
    constexpr explicit operator U128Soft() const { return u; }
    friend constexpr I128Soft operator+(I128Soft a, I128Soft b) { return I128Soft(a.u + b.u); }
    friend constexpr I128Soft operator*(I128Soft a, I128Soft b) { return I128Soft(a.u * b.u); }
    friend constexpr I128Soft operator-(I128Soft a) { return I128Soft(~a.u + 1); }
    friend constexpr I128Soft operator<<(I128Soft a, int n) { return I128Soft(a.u << n); }
    friend constexpr bool operator<(I128Soft a, I128Soft b) {
        const bool na = (a.u.hi >> 63) != 0, nb = (b.u.hi >> 63) != 0;
        return na != nb ? na : a.u < b.u;
    }
    I128Soft& operator*=(I128Soft b) { return *this = *this * b; }
    I128Soft& operator+=(I128Soft b) { return *this = *this + b; }
};

#if defined(__SIZEOF_INT128__) && !defined(BLOOMOO_SOFT_INT128)
using u128 = unsigned __int128;
using i128 = __int128;
#else
using u128 = U128Soft;
using i128 = I128Soft;
#endif

}
