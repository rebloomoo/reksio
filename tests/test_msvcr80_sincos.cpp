// the port of msvcr80's sin and cos in objects/msvcr80_sincos.h. no value here is from running the dll: the sse2 paths
// were compared with their listing run text line by line by a small interpreter over the dll's own tables, separately
// from the port. what is pinned is the port's result
#include <doctest.h>

#include "msvcr80_sincos_sweep.h"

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
const uint64_t kOutside = 0x1f80, kInside = 0x9f80;
double sinOut(double x) { return fstDouble(sinEntry(x, kOutside, 0x27f)); }
double cosOut(double x) { return fstDouble(cosEntry(x, kOutside, 0x27f)); }
}  // namespace

TEST_CASE("msvcr80 sin and cos: within one double ulp of libm, sin odd, cos even") {
    for (int i = -60000; i <= 60000; i++) {
        const double x = i * 0.000733;
        const double s = sinOut(x), c = cosOut(x);
        // the windows 7 build's libm is msvcrt.dll's: wine's msvcrt.dll was 2 to 4 ulps off here (microsoft's not
        // measured), no reference. the port is the same code on every target, checked against the others' libm
#if !defined(_WIN32) || defined(_UCRT)
        CHECK(ulpsApart(s, std::sin(x)) <= 1);
        CHECK(ulpsApart(c, std::cos(x)) <= 1);
#endif
        CHECK(sinOut(-x) == -s);
        CHECK(cosOut(-x) == c);
    }
}

TEST_CASE("msvcr80 sin and cos: the entries' tests and the small arms") {
    CHECK(bits(sinOut(0.0)) == bits(0.0));
    CHECK(bits(sinOut(-0.0)) == bits(-0.0));
    CHECK(cosOut(0.0) == 1.0);
    // under 2^-252: x as it is, a denormal times the constant under 1, flushed only in a step
    CHECK(sinOut(0x1p-300) == 0x1p-300);
    CHECK(bits(sinOut(real(1))) == 1);
    CHECK(bits(fstDouble(sinEntry(real(1), kInside, 0x7f))) == 0);
    CHECK(bits(fstDouble(sinEntry(real(0x8000000000000001ull), kInside, 0x7f))) == 0x8000000000000000ull);
    CHECK(cosOut(0x1p-300) == 1.0);
    // 2^16 * 1.375 sends the sse2 path to the x87's, which reduces with 66 bits of pi
    CHECK(sinCosRange(0x1.5fffffffffffp+16) == 0);
    CHECK(sinCosRange(0x1.6p+16) == 1);
    CHECK(sinCosRange(0x1p-252) == 0);
    CHECK(sinCosRange(0x1.fffffffffffffp-253) == -1);
    CHECK(fstDouble(sinEntry(0x1.6p+16, kOutside, 0x27f)) == fstDouble(sinX87(0x1.6p+16, 0x27f)));
    // masks that fail the tests, or a clear flag, go to the x87 too
    CHECK(fstDouble(sinEntry(M_PI, 0x1f00, 0x27f)) == 1.2246063538223773e-16);
    CHECK(fstDouble(sinEntry(M_PI, 0x1f80, 0x27e)) == 1.2246063538223773e-16);
    sse2Flag = false;
    CHECK(fstDouble(sinEntry(M_PI, 0x1f80, 0x27f)) == 1.2246063538223773e-16);
    sse2Flag = true;
    CHECK(fstDouble(sinEntry(M_PI, 0x1f80, 0x27f)) == 1.2246467991473532e-16);
}

TEST_CASE("msvcr80 x87 sin and cos: intel's figure for sin(pi), and the special values") {
    // 1.2246063538223773e-16, what intel gives for this double
    CHECK(fstDouble(sinX87(M_PI, 0x27f)) == 1.2246063538223773e-16);
    CHECK(fstDouble(sinX87(0x1p-1000, 0x27f)) == 0x1p-1000);
    CHECK(fstDouble(cosX87(0x1p-1000, 0x27f)) == 1.0);
    // a control word other than 0x27f comes back as a double, 0x7818ba57
    CHECK(sinX87(0.3, 0x7f).l == 0.0);
    CHECK(sinX87(0.3, 0x27f).l != 0.0);
    // the same magnitudes at both signs, from 2^63 up by the fprem1
    CHECK(sinX87(-1e30, 0x7f).h == -sinX87(1e30, 0x7f).h);
    CHECK(cosX87(-1e30, 0x7f).h == cosX87(1e30, 0x7f).h);
    CHECK(bits(sinOut(real(0x7ff0000000000000ull))) == 0xfff8000000000000ull);
    CHECK(bits(cosOut(real(0xfff0000000000000ull))) == 0xfff8000000000000ull);
    CHECK(bits(sinOut(real(0x7ff0000000000001ull))) == 0x7ff8000000000001ull);
    CHECK(bits(cosOut(real(0xfff8000000000123ull))) == 0xfff8000000000123ull);
}

TEST_CASE("msvcr80 sin and cos: the sweep's digest") {
    CHECK(sweepDigest() == kSweepDigest);
}
