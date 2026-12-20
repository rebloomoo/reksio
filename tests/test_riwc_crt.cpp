// windows xp's msvcrt (src/crt) against msvcr80 as the port has it, one case per function that differs, through the
// crt hook's two rows (engine/crt.h). the values are what the xp listings give, none from a run
#include <doctest.h>

#include "engine/crt.h"
#include "engine/crt_msvcr80.h"
#include "engine/game.h"
#include "crt/msvcrt_xp.h"
#include "crt/msvcrt_xp_pow.h"

#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <random>
#include <string>

using namespace bloomoo;

namespace {
const engine::Crt& xp = engine::crtMsvcrtXp;
const engine::Crt& m80 = engine::crtMsvcr80;
double real(uint64_t u) {
    double v;
    std::memcpy(&v, &u, 8);
    return v;
}
uint64_t bits(double v) {
    uint64_t u;
    std::memcpy(&u, &v, 8);
    return u;
}
}  // namespace

TEST_CASE("riwc crt: the rows the games name") {
    CHECK(engine::gameRikn.crt == &m80);
    CHECK(engine::gameRikwa.crt == &m80);
    CHECK(std::string(xp.name) == "msvcrt-xp");
}

TEST_CASE("riwc crt: _ftol 0x77c4fa30 against msvcr80's _ftol2") {
    // in the int range and the rounding: the same chop
    for (double v : {0.0, -0.0, 0.5, -0.5, 1.9999999, -1.9999999, 2147483647.0, -2147483648.0, 123456.75})
        CHECK(xp.ftol(v) == m80.ftol(v));
    // past the int range xp keeps the low dword of the 64 bit chop, msvcr80 gives the indefinite
    CHECK(xp.ftol(2147483648.0) == INT_MIN);
    CHECK(m80.ftol(2147483648.0) == INT_MIN);
    CHECK(xp.ftol(3000000000.0) == -1294967296);
    CHECK(m80.ftol(3000000000.0) == INT_MIN);
    CHECK(xp.ftol(4294967301.5) == 5);
    CHECK(m80.ftol(4294967301.5) == INT_MIN);
    CHECK(xp.ftol(-4294967297.0) == -1);
    CHECK(m80.ftol(-4294967297.0) == INT_MIN);
    // past the int64 range, the infinities and a nan: the 64 bit indefinite's low dword
    CHECK(xp.ftol(1e19) == 0);
    CHECK(m80.ftol(1e19) == INT_MIN);
    CHECK(xp.ftol(-9223372036854775808.0) == 0);
    CHECK(xp.ftol(HUGE_VAL) == 0);
    CHECK(xp.ftol(-HUGE_VAL) == 0);
    CHECK(xp.ftol(std::nan("")) == 0);
    CHECK(m80.ftol(std::nan("")) == INT_MIN);
}

TEST_CASE("riwc crt: atoi 0x77c1bf18 (atol) wraps where msvcr80's strtoxl holds") {
    for (const char* s : {"0", "12", "-12", "  \t+34x", "\n\v\f\r 7", "+-3", "", "abc", "2147483647", "-2147483648"})
        CHECK(xp.atoi(s) == m80.atoi(s));
    CHECK(xp.atoi("2147483648") == INT_MIN);
    CHECK(m80.atoi("2147483648") == INT_MAX);
    CHECK(xp.atoi("4294967297") == 1);
    CHECK(m80.atoi("4294967297") == INT_MAX);
    CHECK(xp.atoi("-2147483649") == INT_MAX);
    CHECK(m80.atoi("-2147483649") == INT_MIN);
    CHECK(xp.atoi("99999999999999999999") == 1661992959);
    CHECK(m80.atoi("99999999999999999999") == INT_MAX);
    CHECK(riwc::crt::atoi(nullptr) == 0);
}

TEST_CASE("riwc crt: rand 0x77c371d3 and srand: msvcr80's sequence") {
    xp.srand(1);
    CHECK(xp.rand() == 41);
    CHECK(xp.rand() == 18467);
    CHECK(xp.rand() == 6334);
    for (uint32_t seed : {0u, 1u, 12345u, 0xffffffffu}) {
        xp.srand(seed);
        int a[64];
        for (int& v : a) v = xp.rand();
        m80.srand(seed);
        for (int v : a) CHECK(m80.rand() == v);
    }
}

TEST_CASE("riwc crt: _fcvt 0x77c1c054: -0 has no sign") {
    int dx = 0, sx = 0, dm = 0, sm = 0;
    CHECK(xp.fcvt(-0.0, 5, &dx, &sx) == m80.fcvt(-0.0, 5, &dm, &sm));
    CHECK(sx == 0);
    CHECK(sm == 1);
    CHECK(dx == dm);
    // the rest as msvcr80: the 17 digit cut, the second rounding, the infinities and nans, negatives
    for (double v : {123.456, -0.5, 0.00123, 0.000004, 0.000006, 1.000065, 1e12, -1e-300, 1e300, 0.1, 2.0 / 3.0,
                     HUGE_VAL, -HUGE_VAL, real(0x7ff8000000000000ull), real(0xfff8000000000000ull),
                     real(0x7ff0000000000001ull), 4.9e-324}) {
        const std::string a = xp.fcvt(v, 5, &dx, &sx), b = m80.fcvt(v, 5, &dm, &sm);
        CHECK(a == b);
        CHECK(dx == dm);
        CHECK(sx == sm);
    }
    std::mt19937_64 g(7);
    for (int i = 0; i < 20000; i++) {
        const double v = real(g());
        if (v == 0.0) continue;
        CHECK(xp.fcvt(v, 5, &dx, &sx) == m80.fcvt(v, 5, &dm, &sm));
        CHECK(dx == dm);
        CHECK(sx == sm);
    }
}

TEST_CASE("riwc crt: atof 0x77c1cf90 is msvcr80's") {
    for (const char* s : {"0", "-0", "1.5", "  -2.25e3", "9007199254740993", "9007199254740995", "1e400", "1e-400",
                          "123456789012345678901234567890", "0.1", ".5", "5.", "-.e1", "1d2", "4.9e-324",
                          "2.4703282292062328e-324", "x", ""}) {
        CHECK(bits(xp.atof(s)) == bits(m80.atof(s)));
    }
    // _RoundMan rounds up only with a bit below the half: the tie goes down, not to even
    CHECK(xp.atof("9007199254740995") == 9007199254740994.0);
}

TEST_CASE("riwc crt: _CIpow 0x77c4d200: pow(+-1, +-inf) is the indefinite") {
    const double nan = real(0xfff8000000000000ull);
    for (double x : {1.0, -1.0})
        for (double y : {HUGE_VAL, -HUGE_VAL}) {
            CHECK(bits(xp.ciPow(x, y, 0x1f80, 0x27f).h) == bits(nan));
            CHECK(m80.ciPow(x, y, 0x1f80, 0x27f).h == 1.0);
        }
    // the x87 path (no sse2): only y = +inf; -inf was the indefinite in msvcr80's too
    objects::msvcr80::sse2Flag = false;
    CHECK(bits(xp.ciPow(1.0, HUGE_VAL, 0x1f80, 0x27f).h) == bits(nan));
    CHECK(m80.ciPow(1.0, HUGE_VAL, 0x1f80, 0x27f).h == 1.0);
    CHECK(bits(xp.ciPow(1.0, -HUGE_VAL, 0x1f80, 0x27f).h) == bits(m80.ciPow(1.0, -HUGE_VAL, 0x1f80, 0x27f).h));
    objects::msvcr80::sse2Flag = true;
    // everything else the same, rounding and the specials
    const double vals[] = {0.0, -0.0, 1.0, -1.0, 2.0, -2.0, 0.5, -0.5, 3.0, -3.0, 2.5, HUGE_VAL, -HUGE_VAL,
                           real(0x7ff8000000000000ull), 1e308, 1e-308, 4.9e-324, 10.0, 0.1, 1024.0, -1075.0};
    for (double x : vals)
        for (double y : vals) {
            if ((x == 1.0 || x == -1.0) && std::isinf(y)) continue;
            CHECK(bits(xp.ciPow(x, y, 0x1f80, 0x27f).h) == bits(m80.ciPow(x, y, 0x1f80, 0x27f).h));
        }
    std::mt19937_64 g(9);
    for (int i = 0; i < 20000; i++) {
        const double x = std::ldexp((double)(g() >> 11), -53) * 8, y = std::ldexp((double)(g() >> 11), -53) * 40 - 20;
        CHECK(bits(xp.ciPow(x, y, 0x1f80, 0x27f).h) == bits(m80.ciPow(x, y, 0x1f80, 0x27f).h));
    }
}

TEST_CASE("riwc crt: time 0x77c4aecf and gmtime 0x77c4aa59: 32 bits, null from 2038") {
    CHECK(xp.time(1700000000) == 1700000000);
    CHECK(m80.time(1700000000) == 1700000000);
    CHECK(xp.time(2147483647) == 2147483647);
    CHECK(xp.time(2147483648ll) == INT_MIN);
    CHECK(m80.time(2147483648ll) == 2147483648ll);
    CHECK(xp.time(4294967296ll + 5) == 5);
    std::tm t{};
    CHECK_FALSE(xp.gmtime(xp.time(2147483648ll), t));
    CHECK(m80.gmtime(m80.time(2147483648ll), t));
    CHECK(t.tm_year == 138);
    CHECK_FALSE(xp.gmtime(-1, t));
    // the fields as msvcr80's (the host's) over the 32 bit range
    std::mt19937 g(3);
    for (int i = 0; i < 20000; i++) {
        int32_t s = (int32_t)(g() & 0x7fffffffu);
        if (i < 6) s = (int32_t[]){0, 68169600, 951782400, 951868799, 2147483647, 31535999}[i];
        std::tm a{}, b{};
        REQUIRE(xp.gmtime(s, a));
        REQUIRE(m80.gmtime(s, b));
        CHECK(a.tm_year == b.tm_year);
        CHECK(a.tm_mon == b.tm_mon);
        CHECK(a.tm_mday == b.tm_mday);
        CHECK(a.tm_yday == b.tm_yday);
        CHECK(a.tm_wday == b.tm_wday);
        CHECK(a.tm_hour == b.tm_hour);
        CHECK(a.tm_min == b.tm_min);
        CHECK(a.tm_sec == b.tm_sec);
    }
}

TEST_CASE("riwc crt: _gcvt 0x77c1c0fa as CXString::operator=(double) calls it, 9 digits") {
    CHECK(riwc::crt::gcvt(1.0, 9) == "1.");
    CHECK(riwc::crt::gcvt(0.0, 9) == "0.");
    CHECK(riwc::crt::gcvt(-0.0, 9) == "0.");
    CHECK(riwc::crt::gcvt(0.5, 9) == "0.5");
    CHECK(riwc::crt::gcvt(-2.25, 9) == "-2.25");
    CHECK(riwc::crt::gcvt(0.1, 9) == "0.1");
    CHECK(riwc::crt::gcvt(2.0 / 3.0, 9) == "0.666666667");
    CHECK(riwc::crt::gcvt(123456789.0, 9) == "123456789");
    CHECK(riwc::crt::gcvt(999999999.5, 9) == "1000000000");
    CHECK(riwc::crt::gcvt(1234567890.0, 9) == "1.23456789e+009");
    CHECK(riwc::crt::gcvt(1e-5, 9) == "1.e-005");
    CHECK(riwc::crt::gcvt(0.01, 9) == "1.e-002");
    CHECK(riwc::crt::gcvt(-1e300, 9) == "-1.e+300");
    CHECK(riwc::crt::gcvt(HUGE_VAL, 9) == "1.#INF");
    // past 11 characters the dll writes over its 12 byte stack buffer (0x100dbc60): unreachable, no caller in riwc
    CHECK(riwc::crt::gcvt(-1.23456789e-100, 9).size() == 16);
}

TEST_CASE("riwc crt: _CIlog has no row: riwc's dlls do not import it") {
    // the hook's entry stops; nothing in riwc reaches it
    CHECK(xp.ciLog != m80.ciLog);
}
