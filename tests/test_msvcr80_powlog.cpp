// the port of msvcr80's _CIpow and _CIlog in objects/msvcr80_powlog.h. no value here is from running the dll; what is
// pinned is the port of the listings: within an ulp of libm where both are plain, and each special arm
#include <doctest.h>

#include "engine/crt.h"
#include "objects/msvcr80_powlog.h"

#include <climits>
#include <cmath>
#include <cstdint>
#include <random>

using namespace bloomoo::objects;
using namespace bloomoo::objects::msvcr80;
using namespace bloomoo::objects::msvcr80::powlog;

namespace {
uint64_t ulpsApart(double a, double b) {
    if (a == b || (std::isnan(a) && std::isnan(b))) return 0;
    const auto order = [](double v) {
        const int64_t i = (int64_t)bits(v);
        return i < 0 ? INT64_MIN - i : i;
    };
    const int64_t x = order(a), y = order(b);
    return x > y ? (uint64_t)x - (uint64_t)y : (uint64_t)y - (uint64_t)x;
}
double p(double x, double y) { return powSse2(x, y, false); }
double px(double x, double y) { return toDouble(powX87(x, y, 0x27f)); }
}  // namespace

TEST_CASE("msvcr80 pow and log, sse2 and x87: within one ulp of libm away from the special arms") {
    std::mt19937_64 r(7);
    std::uniform_real_distribution<double> lx(-40.0, 40.0), ly(-6.0, 6.0);
    for (int i = 0; i < 20000; i++) {
        const double x = std::exp(lx(r)), y = ly(r) * (i % 4 ? 1.0 : 30.0);
        const double want = std::pow(x, y);
        CHECK(ulpsApart(p(x, y), want) <= 1);
        CHECK(ulpsApart(px(x, y), want) <= 1);
        CHECK(ulpsApart(logSse2(x, false), std::log(x)) <= 1);
        CHECK(ulpsApart(toDouble(logX87(x, 0x27f)), std::log(x)) <= 1);
    }
}

TEST_CASE("msvcr80 pow, sse2: the special arms") {
    const double inf = HUGE_VAL;
    CHECK(p(0.0, 0.0) == 1.0);  // code 0x1a, 1.0 from ___libm_error_support
    CHECK(p(0.0, -1.0) == inf);
    CHECK(p(-0.0, -3.0) == -inf);
    CHECK(bits(p(-0.0, 3.0)) == 0x8000000000000000ull);
    CHECK(p(-2.0, 3.0) == -8.0);
    CHECK(p(-2.0, 2.0) == 4.0);
    CHECK(std::isnan(p(-2.0, 0.5)));
    CHECK(p(1.0, inf) == 1.0);
    CHECK(p(1.0, -inf) == 1.0);
    CHECK(p(2.0, inf) == inf);
    CHECK(p(0.5, -inf) == inf);
    CHECK(p(0.5, inf) == 0.0);
    CHECK(p(inf, 2.0) == inf);
    CHECK(p(-inf, 3.0) == -inf);
    CHECK(bits(p(-inf, -3.0)) == 0x8000000000000000ull);
    // a nan x with a zero y, and 1 to a nan: nan here, where c99 gives 1
    CHECK(std::isnan(p(NAN, 0.0)));
    CHECK(std::isnan(p(1.0, NAN)));
    CHECK(p(2.0, 1e10) == inf);
    CHECK(p(2.0, -1e10) == 0.0);
    CHECK(p(2.0, -1074.0) == 0x1p-1074);
    CHECK(p(10.0, 2.0) == 100.0);
}

TEST_CASE("msvcr80 pow, x87: the special arms") {
    const double inf = HUGE_VAL;
    CHECK(px(0.0, 0.0) == 1.0);
    CHECK(px(0.0, -1.0) == inf);
    CHECK(px(-0.0, -3.0) == -inf);
    CHECK(bits(px(-0.0, 3.0)) == 0x8000000000000000ull);
    CHECK(px(-2.0, 3.0) == -8.0);
    CHECK(std::isnan(px(-2.0, 0.5)));
    CHECK(px(1.0, inf) == 1.0);
    // 0x7818e0b0: |x| = 1 and y = -inf is the default nan with a domain error
    CHECK(bits(px(1.0, -inf)) == 0xfff8000000000000ull);
    CHECK(px(0.5, -inf) == inf);
    CHECK(px(inf, -2.0) == 0.0);
    CHECK(px(-inf, 3.0) == -inf);
    CHECK(bits(px(-inf, -3.0)) == 0x8000000000000000ull);
    CHECK(std::isnan(px(NAN, 0.0)));
    // the underflow arm cuts the denormal, no rounding: 2^-1074.4 is under 2^-1074 and goes to 0
    CHECK(px(2.0, -1074.0) == 0x1p-1074);
    CHECK(px(2.0, -1074.4) == 0.0);
    CHECK(px(2.0, 1e10) == inf);
    // the faddp rounds to the precision bits, 53 at 0x27f; any other control word with the precision mask stores an
    // inexact result to a double (code 8), so what comes back is a double either way
    CHECK(powX87(10.0, 0.5, 0x27f).l == 0.0);
    CHECK(powX87(10.0, 0.5, 0x37f).l == 0.0);
    // 24 bits inside a step: f and 1 + f are rounded to them
    CHECK(px(3.0, 6.0 / 7.0) != toDouble(powX87(3.0, 6.0 / 7.0, 0x7f)));
}

TEST_CASE("msvcr80 log: the special arms of both paths") {
    for (int x87path = 0; x87path < 2; x87path++) {
        const auto l = [&](double x) { return x87path ? toDouble(logX87(x, 0x27f)) : logSse2(x, false); };
        CHECK(l(0.0) == -HUGE_VAL);
        CHECK(l(-0.0) == -HUGE_VAL);
        CHECK(std::isnan(l(-1.0)));
        CHECK(l(1.0) == 0.0);
        CHECK(l(HUGE_VAL) == HUGE_VAL);
        CHECK(std::isnan(l(-HUGE_VAL)));
        CHECK(std::isnan(l(NAN)));
        CHECK(l(1e-310) == std::log(1e-310));
    }
}

TEST_CASE("msvcr80 _CIpow, _CIlog: the path the entry tests pick") {
    // sse2 at the usual masks, x87 with the flag clear
    // 3^(6/7) is one ulp apart in the two paths
    const double x = 3.0, y = 6.0 / 7.0;
    CHECK(p(x, y) != px(x, y));
    CHECK(ciPow(x, y, 0x1f80, 0x27f).h == p(x, y));
    sse2Flag = false;
    CHECK(ciPow(x, y, 0x1f80, 0x27f).h == px(x, y));
    sse2Flag = true;
    // an unmasked exception in mxcsr, or a control word not masking all, takes the x87 path too
    CHECK(ciPow(x, y, 0x1f00, 0x27f).h == px(x, y));
    CHECK(ciPow(x, y, 0x1f80, 0x27e).h == toDouble(powX87(x, y, 0x27e)));
    CHECK(bloomoo::engine::crtMsvcr80.ciLog(2.0, 0x1f80, 0x27f).h == std::log(2.0));
    // flush to zero inside a step: a denormal result is 0
    CHECK(ciPow(2.0, -1060.0, 0x9f80, 0x7f).h == 0.0);
    CHECK(ciPow(2.0, -1060.0, 0x1f80, 0x27f).h == 0x1p-1060);
}
