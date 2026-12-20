// todolast: the dlls' out of line <math.h> float wrappers and _Pow_int (engine/mathwrap_rikn_rikwa), with msvcr80's
// exp and floor under them (objects/msvcr80_expfloor.h)
#include <doctest.h>

#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

#include "engine/game.h"
#include "engine/mathwrap_rikn_rikwa.h"
#include "objects/msvcr80_expfloor.h"

using namespace bloomoo;
namespace mw = engine::mathwrap;
namespace m80 = objects::msvcr80;

namespace {
uint64_t ub(double d) { return std::bit_cast<uint64_t>(d); }
uint32_t ub(float f) { return std::bit_cast<uint32_t>(f); }
// how many doubles apart two finite values of one sign are
uint64_t ulps(double a, double b) {
    const uint64_t x = ub(a), y = ub(b);
    return x > y ? x - y : y - x;
}
}  // namespace

TEST_CASE("msvcr80 exp 0x7818ca9e: within an ulp of the exact value over the range, the edges as the listing has them") {
    // the main path, 2^-54 <= |x| < 1024, and the x87 scaled arm past k 1022 / below -894
    for (double x = -745.0; x < 710.0; x += 0.37) {
        const double e = m80::expSse2<false>(x), want = std::exp(x);
        if (want > 1e-300) CHECK(ulps(e, want) <= 1);
        else CHECK(std::fabs(e - want) <= 4.9406564584124654e-324);
    }
    CHECK(m80::expSse2<false>(0.0) == 1.0);
    CHECK(m80::expSse2<false>(1e-300) == 1.0);
    CHECK(std::isinf(m80::expSse2<false>(710.0)));
    CHECK(m80::expSse2<false>(-746.0) == 0.0);
    CHECK(std::isinf(m80::expSse2<false>(2000.0)));
    CHECK(m80::expSse2<false>(-2000.0) == 0.0);
    CHECK(ub(m80::expSse2<false>(-INFINITY)) == 0);
    CHECK(std::isinf(m80::expSse2<false>(INFINITY)));
    // a signalling nan comes back quiet, with its payload
    const double snan = std::bit_cast<double>(0x7ff0000000000123ull);
    CHECK(ub(m80::expSse2<false>(snan)) == 0x7ff8000000000123ull);
    // a denormal result keeps its bits (one rounding, from the x87's 64)
    const double d = m80::expSse2<false>(-740.0);
    CHECK(d > 0.0);
    CHECK(d < 2.2250738585072014e-308);
}

TEST_CASE("msvcr80 floor 0x7818ae10: the sse2 arms") {
    const unsigned mx = 0x1f80, cw = 0x27f;
    CHECK(m80::floorEntry(2.5, mx, cw) == 2.0);
    CHECK(m80::floorEntry(-2.5, mx, cw) == -3.0);
    CHECK(m80::floorEntry(-2.0, mx, cw) == -2.0);
    CHECK(m80::floorEntry(0.75, mx, cw) == 0.0);
    CHECK(ub(m80::floorEntry(-0.75, mx, cw)) == ub(-1.0));
    CHECK(ub(m80::floorEntry(-0.0, mx, cw)) == ub(-0.0));
    CHECK(ub(m80::floorEntry(0x1p60, mx, cw)) == ub(0x1p60));
    CHECK(ub(m80::floorEntry(-0x1p60 - 0x1p8, mx, cw)) == ub(-0x1p60 - 0x1p8));
    CHECK(std::isinf(m80::floorEntry(-INFINITY, mx, cw)));
    for (double x = -100.3; x < 100; x += 0.71) CHECK(m80::floorEntry(x, mx, cw) == std::floor(x));
}

TEST_CASE("the float wrappers (N 0x1005af00 .. 0x100e97d0, W twins): fld float, the msvcr80 call, fstp float") {
    engine::setGame("rikn");
    CHECK(mw::expF(0.0f) == 1.0f);
    CHECK(mw::expF(1.0f) == (float)std::exp(1.0));
    CHECK(mw::floorF(-1.5f) == -2.0f);
    CHECK(mw::floorF(3.99f) == 3.0f);
    CHECK(ub(mw::fabsF(-0.0f)) == 0u);
    CHECK(mw::fabsF(-2.5f) == 2.5f);
    // fabs clears a nan's sign; the fld quiets a signalling one
    CHECK(ub(mw::fabsF(std::bit_cast<float>(0xff800001u))) == 0x7fc00001u);
    CHECK(mw::sqrtF(16.0f) == 4.0f);
    CHECK(mw::sinF(0.0f) == 0.0f);
    CHECK(mw::cosF(0.0f) == 1.0f);
    CHECK(mw::logF(1.0f) == 0.0f);
    CHECK(mw::powF(2.0f, 10.0f) == 1024.0f);
    CHECK(std::fabs(mw::sinF(1.0f) - (float)std::sin(1.0)) <= 1e-7f);
}

TEST_CASE("_Pow_int (N 0x1009e0a0 / 0x1009e0e0): square and multiply, 1 / r for a negative power") {
    CHECK(mw::powInt(2.0, 10) == 1024.0);
    CHECK(mw::powInt(2.0, -2) == 0.25);
    CHECK(mw::powInt(3.0, 0) == 1.0);
    CHECK(mw::powInt(-1.5, 3) == -3.375);
    CHECK(mw::powInt(10.0, -1) == 0.1);
}
