#pragma once
#include <cstring>
// what the x87's fsin, fcos and fpatan leave on its stack: 64 bits of mantissa whatever the precision control
// says, so that only the fmul or fst after them rounds to 24. libm's doubles have too few bits for that and
// differ between platforms, so these are worked out in double-double and rounded to 64 bits. the inputs here
// are small floats, far from where the real instructions lose accuracy
#include <cmath>
#include <cstdint>

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::objects::x87 {

// the default nan a float operation makes has its sign set on x86, clear on arm64 and unspecified in wasm. where the
// port reads a nan's bits it first takes the default nan as x86's. the float operations themselves are not wrapped
inline uint32_t x86Nan(uint32_t bits) { return (bits & 0x7fffffffu) == 0x7fc00000u ? 0xffc00000u : bits; }

// the sign of a - b: a nan operand keeps its own (a first, as x86 does), a new nan has it set
inline bool signAfterSub(float a, float b) {
    if (a != a) return std::signbit(a);
    if (b != b) return std::signbit(b);
    const float r = a - b;
    return r != r ? true : std::signbit(r);
}

struct DD {
    double h = 0, l = 0;
};

inline DD quick(double a, double b) {
    double s = a + b;
    return {s, b - (s - a)};
}
inline DD two(double a, double b) {
    double s = a + b, v = s - a;
    return {s, (a - (s - v)) + (b - v)};
}
inline DD prod(double a, double b) {
    const double c = 134217729.0;
    double p = a * b;
    double t = c * a, ah = t - (t - a), al = a - ah;
    t = c * b;
    double bh = t - (t - b), bl = b - bh;
    return {p, ((ah * bh - p) + ah * bl + al * bh) + al * bl};
}
inline DD add(DD a, DD b) {
    DD s = two(a.h, b.h), t = two(a.l, b.l);
    s.l += t.h;
    s = quick(s.h, s.l);
    s.l += t.l;
    return quick(s.h, s.l);
}
inline DD neg(DD a) { return {-a.h, -a.l}; }
inline DD mul(DD a, DD b) {
    DD p = prod(a.h, b.h);
    p.l += a.h * b.l + a.l * b.h;
    return quick(p.h, p.l);
}
inline DD divd(DD a, double b) {
    double q = a.h / b;
    DD r = add(a, neg(prod(q, b)));
    double q2 = r.h / b;
    return quick(q, q2);
}
inline DD div(DD a, DD b) {
    double q = a.h / b.h;
    DD r = add(a, neg(mul({q, 0}, b)));
    double q2 = r.h / b.h;
    r = add(r, neg(mul({q2, 0}, b)));
    double q3 = r.h / b.h;
    DD s = quick(q, q2);
    return add(s, {q3, 0});
}

// taylor series for |x| up to pi/4
inline void sinCosSmall(DD x, DD& s, DD& c) {
    const DD x2 = mul(x, x);
    DD ts = x, tc = {1.0, 0.0};
    s = x;
    c = tc;
    for (int n = 1; n < 16; n++) {
        tc = neg(divd(mul(tc, x2), (double)((2 * n - 1) * (2 * n))));
        ts = neg(divd(mul(ts, x2), (double)((2 * n) * (2 * n + 1))));
        c = add(c, tc);
        s = add(s, ts);
    }
}

inline void sinCos(DD x, DD& s, DD& c) {
    const DD halfPi = {1.5707963267948966, 6.123233995736766e-17};
    const double k = std::nearbyint(x.h / halfPi.h);
    DD r = add(x, neg(mul({k, 0}, halfPi)));
    DD a, b;
    sinCosSmall(r, a, b);
    // (a nan or a huge x: quadrant 0, as every host's conversion gave here before, x86's 0x80000000 and arm64's 0 alike;
    // a cast of it is undefined, wasm's could trap)
    const int q = k == k && std::fabs(k) < 2147483648.0 ? (int)k : 0;
    switch ((q % 4 + 4) % 4) {
        case 0: s = a; c = b; break;
        case 1: s = b; c = neg(a); break;
        case 2: s = neg(a); c = neg(b); break;
        default: s = neg(b); c = a; break;
    }
}

// keeps 64 bits of the mantissa, to nearest
inline DD round64(DD v) {
    if (v.h == 0.0 || !std::isfinite(v.h)) return v;
    const double q = std::ldexp(1.0, std::ilogb(v.h) - 63);
    return quick(v.h, std::nearbyint(v.l / q) * q);
}

// fst to a float: to nearest, ties to even, from all the bits
inline float toFloat(DD v) {
    float f = (float)v.h;
    if (!std::isfinite(f)) return f;
    double d = (v.h - (double)f) + v.l;
    if (d == 0.0) return f;
    float g = std::nextafter(f, d > 0 ? HUGE_VALF : -HUGE_VALF);
    double half = std::fabs((double)g - (double)f) * 0.5;
    double m = std::fabs(d);
    if (m < half) return f;
    if (m > half) return g;
    uint32_t bits;
    __builtin_memcpy(&bits, &f, 4);
    return (bits & 1u) ? g : f;
}

inline DD fsin(double a) {
    DD s, c;
    sinCos({a, 0}, s, c);
    return round64(s);
}
inline DD fcos(double a) {
    DD s, c;
    sinCos({a, 0}, s, c);
    return round64(c);
}
inline DD fsin(float a) { return fsin((double)a); }
inline DD fcos(float a) { return fcos((double)a); }
inline DD fpatan(double y, double x) {
    // one newton step from libm's guess doubles the bits, and leaves nothing of libm's last digit
    DD a = {std::atan2(y, x), 0};
    // an exact zero keeps its sign; the sums below would lose it
    if (y == 0.0 && x > 0.0) return a;
    // the products below overflow or underflow from here out, so both go near 1 first, and an angle
    // this small is the quotient, past what the sums can hold
    if (std::fabs(a.h) < 1e-290) return a;
    if (std::fabs(y) > 1e150 || std::fabs(x) > 1e150 || (y != 0.0 && std::fabs(y) < 1e-150) ||
        (x != 0.0 && std::fabs(x) < 1e-150)) {
        int ey = 0, ex = 0;
        std::frexp(y, &ey);
        std::frexp(x, &ex);
        const int e = ey > ex ? ey : ex;
        y = std::ldexp(y, -e);
        x = std::ldexp(x, -e);
    }
    for (int i = 0; i < 2; i++) {
        DD s, c;
        sinCos(a, s, c);
        DD num = add(mul({y, 0}, c), neg(mul({x, 0}, s)));
        DD den = add(mul({x, 0}, c), mul({y, 0}, s));
        if (den.h == 0.0) break;
        a = add(a, div(num, den));
    }
    return round64(a);
}
// fmul by a float with the precision control at 24 bits
inline float fmul24(DD v, float m) { return toFloat(mul(v, {(double)m, 0})); }

// a register rounded to 24 bits, with the register's exponent range, not a float's
inline double round24(DD v) {
    if (v.h == 0.0 || !std::isfinite(v.h)) return v.h;
    int e = 0;
    const double m = std::frexp(v.h, &e);
    return std::ldexp((double)toFloat({m, std::ldexp(v.l, -e)}), e);
}
// a register rounded to the precision bits of a control word: 0 is 24 bits, 2 is 53, 3 is 64
inline DD atPrecision(DD v, unsigned cw) {
    switch (cw & 0x300) {
        case 0x000: return {round24(v), 0.0};
        case 0x300: return round64(v);
        default: return {v.h + v.l, 0.0};
    }
}

// fyl2x's log2 of an integer: atanh's series around the nearest power of two, past 64 bits
inline DD log2(int x) {
    const DD ln2 = {0.6931471805599453, 2.3190468138462996e-17};
    int e = 0;
    double m = std::frexp((double)x, &e);
    if (m < 0.7071067811865476) {
        m *= 2.0;
        e -= 1;
    }
    const DD z = div(add({m, 0}, {-1.0, 0}), add({m, 0}, {1.0, 0}));
    const DD z2 = mul(z, z);
    DD t = z, sum = z;
    for (int n = 3; n < 60; n += 2) {
        t = mul(t, z2);
        sum = add(sum, divd(t, (double)n));
    }
    return add({(double)e, 0}, div(add(sum, sum), ln2));
}
// f2xm1 for |x| up to 1: 2^x - 1, by exp's series
inline DD expm1Ln2(DD x) {
    const DD ln2 = {0.6931471805599453, 2.3190468138462996e-17};
    const DD a = mul(x, ln2);
    DD t = a, sum = a;
    for (int n = 2; n < 30; n++) {
        t = divd(mul(t, a), (double)n);
        sum = add(sum, t);
    }
    return sum;
}

// the step's control word and mxcsr: 0x10006923 sets the precision to 24 bits and nothing else, 0x1003568c sets flush
// to zero, and nothing in the game touches the masks: Rex5's and the dlls' imports show no other _control87 or
// _controlfp caller than the startup and this. true while a step runs, for what scripts do from inside one
inline bool inStep = false;
inline constexpr unsigned kStepCw = 0x7f;
inline constexpr unsigned kStepMxcsr = 0x9f80;
// the flush to zero is narrower than the precision: 0x10035540 sets it at its start and restores what it found before
// 0x10038e10, so a script run from the broadphase 0x1001efb0 (ONSIGNAL^COLLISION, ONSIGNAL^TRIGGER) has 24 bits and no
// flush, and one run from the island (ONSIGNAL^TRANSFORM) has both
inline bool flushing = false;
inline unsigned nowCw() { return inStep ? kStepCw : 0x27fu; }
inline unsigned nowMxcsr() { return flushing ? kStepMxcsr : 0x1f80u; }

// script doubles, operands of 53 bits: exact when outside a step, the same operation at 24 bits inside one
// _ftol2 sse2 path: cvttsd2si, 0x80000000 outside the int range and for a nan
inline int ftol(double x) {
    if (x != x || x >= 2147483648.0 || x <= -2147483649.0) return (int)0x80000000u;
    return (int)x;
}
// the nan an x87 operation leaves: an invalid one (0 / 0, inf - inf, 0 * inf, inf / inf) gives the
// indefinite, x86's negative quiet nan 0xfff8000000000000 (msvcr80 prints it 1.#IND); a nan operand is
// passed on quieted, of two the one with the larger significand. the host (arm64) would give a positive nan
inline double nanOf(double r, double a, double b) {
    if (r == r) return r;
    auto bits = [](double v) { uint64_t u; std::memcpy(&u, &v, 8); return u; };
    auto quiet = [&](double v) { uint64_t u = bits(v) | 0x0008000000000000ull; double d; std::memcpy(&d, &u, 8); return d; };
    const bool an = a != a, bn = b != b;
    if (an && bn) return (bits(a) & 0x000fffffffffffffull) >= (bits(b) & 0x000fffffffffffffull) ? quiet(a) : quiet(b);
    if (an) return quiet(a);
    if (bn) return quiet(b);
    uint64_t u = 0xfff8000000000000ull;
    double d;
    std::memcpy(&d, &u, 8);
    return d;
}
inline double fadd(double a, double b) { return nanOf(inStep ? round24(two(a, b)) : a + b, a, b); }
inline double fsub(double a, double b) { return nanOf(inStep ? round24(two(a, -b)) : a - b, a, b); }
inline double fmul(double a, double b) {
    if (!inStep) return nanOf(a * b, a, b);
    const DD p = prod(a, b);
    return nanOf(std::isfinite(p.h) && std::isfinite(p.l) ? round24(p) : p.h, a, b);
}
inline double fdiv(double a, double b) {
    if (!inStep) return nanOf(a / b, a, b);
    const double q = a / b;
    if (q == 0.0 || !std::isfinite(q)) return nanOf(q, a, b);
    return round24(div({a, 0}, {b, 0}));
}

}
