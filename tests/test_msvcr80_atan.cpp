// the port of msvcr80's atan and sqrt in objects/msvcr80_atan.h. no value here is from running the dll; what is pinned
// is the port's result and each arm of the listing
#include <doctest.h>

#include "objects/msvcr80_atan.h"

#include <cmath>
#include <cstdint>

using namespace bloomoo::objects;
using namespace bloomoo::objects::msvcr80;

namespace {
uint64_t ulpsApart(double a, double b) {
    const auto order = [](double v) {
        const int64_t i = (int64_t)bits(v);
        return i < 0 ? INT64_MIN - i : i;
    };
    const int64_t x = order(a), y = order(b);
    return x > y ? (uint64_t)x - (uint64_t)y : (uint64_t)y - (uint64_t)x;
}
double out(double x) { return fstDouble(atanEntry(x, 0x1f80, 0x27f)); }
}  // namespace

TEST_CASE("msvcr80 atan: within one double ulp of libm in every table arm, odd") {
    double x = 1e-9;
    while (x < 1e20) {
        CHECK(ulpsApart(out(x), std::atan(x)) <= 1);
        CHECK(out(-x) == -out(x));
        x *= 1.0007;
    }
}

TEST_CASE("msvcr80 atan: the arms that leave through the x87") {
    CHECK(bits(out(0.0)) == bits(0.0));
    CHECK(bits(out(-0.0)) == bits(-0.0));
    // under 2^-27 x itself, at the precision in force
    CHECK(out(1e-10) == 1e-10);
    CHECK(out(5e-320) == 5e-320);
    CHECK(fstDouble(atanEntry(1.0000000001e-10, 0x9f80, 0x7f)) != 1.0000000001e-10);
    // from 0x434d02967c31cdb5 up +-pi / 2, 24 bits inside a step
    CHECK(bits(out(1e300)) == 0x3ff921fb54442d18ull);
    CHECK(bits(out(-std::numeric_limits<double>::infinity())) == 0xbff921fb54442d18ull);
    CHECK(fstDouble(atanEntry(1e300, 0x9f80, 0x7f)) == (double)(float)1.5707963267948966);
    // a nan comes back as it went in, quiet
    CHECK(bits(out(real(0xfff8000000000001ull))) == 0xfff8000000000001ull);
    CHECK(bits(out(real(0x7ff0000000000001ull))) == 0x7ff8000000000001ull);
    // from the smallest normal up the tiny added breaks a tie by the sign of x, at 24 bits
    CHECK(bits(fstDouble(atanEntry(real(0x3e00000010000000ull), 0x9f80, 0x7f))) == 0x3e00000020000000ull);
    CHECK(bits(fstDouble(atanEntry(real(0xbe00000010000000ull), 0x9f80, 0x7f))) == 0xbe00000000000000ull);
    // the x87 path's infinity
    CHECK(fstDouble(atanEntry(std::numeric_limits<double>::infinity(), 0x1f00, 0x27f)) == 1.5707963267948966);
    // fpatan's sums keep out of range and a zero's sign
    CHECK(x87::fpatan(-0.0, 1.0).h == 0.0);
    CHECK(std::signbit(x87::fpatan(-0.0, 1.0).h));
    CHECK(x87::fpatan(1e308, 1.0).h == 1.5707963267948966);
    CHECK(x87::fpatan(1.0, -1e308).h == 3.141592653589793);
    CHECK(x87::fpatan(1e-320, 1.0).h == 1e-320);
    // the entry test: a masked exception or other masks take the x87 path
    CHECK(ulpsApart(fstDouble(atanEntry(0.5, 0x1f00, 0x27f)), std::atan(0.5)) <= 1);
}

TEST_CASE("msvcr80 atan2: the class table") {
    const double inf = std::numeric_limits<double>::infinity();
    CHECK(atan2Entry(1.0, 1.0).h == std::atan2(1.0, 1.0));
    CHECK(atan2Entry(1.0, -1.0).h == std::atan2(1.0, -1.0));
    CHECK(atan2Entry(-1.0, -1.0).h == std::atan2(-1.0, -1.0));
    CHECK(bits(atan2Entry(-0.0, 1.0).h) == bits(-0.0));
    CHECK(bits(atan2Entry(0.0, 0.0).h) == bits(0.0));
    CHECK(bits(atan2Entry(-0.0, 0.0).h) == bits(-0.0));
    CHECK(atan2Entry(0.0, -0.0).h == 3.141592653589793);
    CHECK(atan2Entry(-0.0, -5.0).h == -3.141592653589793);
    CHECK(atan2Entry(2.0, 0.0).h == 1.5707963267948966);
    CHECK(atan2Entry(-inf, 3.0).h == -1.5707963267948966);
    CHECK(bits(atan2Entry(3.0, inf).h) == bits(0.0));
    CHECK(atan2Entry(3.0, -inf).h == 3.141592653589793);
    // both infinite is the indefinite, not libm's quarter turn
    CHECK(bits(atan2Entry(inf, inf).h) == 0xfff8000000000000ull);
    CHECK(bits(atan2Entry(real(0x7ff8000000000001ull), 1.0).h) == 0x7ff8000000000001ull);
    CHECK(bits(atan2Entry(real(0x7ff8000000000001ull), real(0xfff8000000000002ull)).h) == 0xfff8000000000002ull);
}

TEST_CASE("msvcr80 sqrt: fsqrt at 53 bits, and the indefinite for a negative") {
    CHECK(sqrtEntry(2.0, 0x27f) == std::sqrt(2.0));
    CHECK(bits(sqrtEntry(-0.0, 0x27f)) == bits(-0.0));
    CHECK(bits(sqrtEntry(-1.0, 0x27f)) == 0xfff8000000000000ull);
    CHECK(bits(sqrtEntry(-std::numeric_limits<double>::infinity(), 0x27f)) == 0xfff8000000000000ull);
    CHECK(sqrtEntry(std::numeric_limits<double>::infinity(), 0x27f) == std::numeric_limits<double>::infinity());
    CHECK(bits(sqrtEntry(real(0x7ff0000000000001ull), 0x27f)) == 0x7ff8000000000001ull);
    // 0x7818bab5 keeps the precision: 24 bits in a newton step
    CHECK(sqrtEntry(2.0, 0x7f) == (double)std::sqrt(2.0f));
}
