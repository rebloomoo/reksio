// msvcr80's conversions behind the crt hook (engine/crt_msvcr80_float.cpp), as CXString uses them. no value here is
// from running the dll: what is pinned is the port of the listings, with the reason each one differs from the host
#include <doctest.h>

#include "engine/crt.h"
#include "engine/crt_msvcr80.h"
#include "script/xstring.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>

using namespace bloomoo;

namespace {
double real(uint64_t u) {
    double v;
    std::memcpy(&v, &u, 8);
    return v;
}
std::string fcvt5(double v, int& dec, int& sign) { return engine::crtMsvcr80.fcvt(v, 5, &dec, &sign); }
}  // namespace

TEST_CASE("msvcr80 _fcvt: digits, point and sign") {
    int dec = 0, sign = 0;
    CHECK(fcvt5(123.456, dec, sign) == "12345600");
    CHECK(dec == 3);
    CHECK(sign == 0);
    CHECK(fcvt5(-0.5, dec, sign) == "50000");
    CHECK(dec == 0);
    CHECK(sign == 1);
    // the leading zeros of a small value are in dec, not in the text
    CHECK(fcvt5(0.00123, dec, sign) == "123");
    CHECK(dec == -2);
    // fewer digits than none: an empty text
    CHECK(fcvt5(0.000004, dec, sign) == "");
    // no digit kept, the next one rounds up: "1" one place higher
    CHECK(fcvt5(0.000006, dec, sign) == "1");
    CHECK(dec == -4);
    CHECK(fcvt5(0.0, dec, sign) == "00000");
    CHECK(dec == 0);
}

TEST_CASE("msvcr80 _fcvt: 17 significant digits, then zeros") {
    int dec = 0, sign = 0;
    // 123456789012345.671875: 12345678901234567 and an 18th digit 1, padded with zeros where %.5f gives 67188
    CHECK(fcvt5(123456789012345.678, dec, sign) == "12345678901234567000");
    CHECK(dec == 15);
    // 1e23 is 99999999999999991611392
    CHECK(fcvt5(1e23, dec, sign) == "9999999999999999200000000000");
    CHECK(dec == 23);
    CHECK(fcvt5(1e300, dec, sign).size() == 306);
    CHECK(dec == 301);
}

TEST_CASE("CXString::toString(double): the dll's text") {
    using script::doubleToString;
    CHECK(doubleToString(0.1) == "0.10000");
    CHECK(doubleToString(123.456) == "123.45600");
    CHECK(doubleToString(-0.5) == "-0.50000");
    CHECK(doubleToString(-2.5) == "-2.50000");
    CHECK(doubleToString(0.000004) == "0");
    CHECK(doubleToString(0.000005) == "0.00001");
    CHECK(doubleToString(-0.000004) == "0");
    CHECK(doubleToString(0.999999) == "1.00000");
    CHECK(doubleToString(-0.0) == "0");
    // large: 10000000000000.099609375 and 123456789012345.671875 cut at 17 digits (%.5f: .09961, .67188)
    CHECK(doubleToString(1e13 + 0.1) == "10000000000000.10000");
    CHECK(doubleToString(123456789012345.678) == "123456789012345.67000");
    CHECK(doubleToString(-123456789012345.678) == "-123456789012345.67000");
    // 1234567890123456.75 exactly: the 18th digit is a 5 only in exact arithmetic. ld12mul leaves out the low partial
    // products and the digits are cut from 96 bits, so the scaled value ends just under ...675 and the 17 digits in 7
    CHECK(doubleToString(1234567890123456.75) == "1234567890123456.70000");
    CHECK(doubleToString(1e12) == "1000000000000.00000");
    CHECK(doubleToString(1e20) == "100000000000000000000.00000");
    CHECK(doubleToString(1e23) == "99999999999999992000000.00000");
    // rounding at the boundary: 1.0000649999999999817 is 1.0000650000000000 at 17 digits, which __fptostr then rounds
    // up (%.5f: 1.00006)
    CHECK(doubleToString(1.000065) == "1.00007");
    CHECK(doubleToString(-1.000065) == "-1.00007");
    // 2.67499999999999982236 is 2.6749999999999998 at 17 digits: down
    CHECK(doubleToString(2.675) == "2.67500");
    CHECK(doubleToString(2.674995) == "2.67500");
    CHECK(doubleToString(9.999995) == "10.00000");
    // a denormal is 0
    CHECK(doubleToString(5e-324) == "0");
}

TEST_CASE("CXString::toString(double): infinities and nans") {
    using script::doubleToString;
    const double inf = std::numeric_limits<double>::infinity();
    CHECK(doubleToString(inf) == "1.#INF0");
    CHECK(doubleToString(-inf) == "-1.#INF0");
    CHECK(doubleToString(real(0x7ff8000000000000ull)) == "1.#QNAN");
    CHECK(doubleToString(real(0xfff8000000000000ull)) == "1.#IND0");
    CHECK(doubleToString(real(0xfff8000000000001ull)) == "1.#QNAN");
    // a signalling nan quieted by the fld first
    CHECK(doubleToString(real(0xfff0000000000001ull)) == "1.#QNAN");
    CHECK(doubleToString(real(0x7ff0000000000001ull)) == "1.#QNAN");
    int dec = 0, sign = 0;
    // _fcvt itself on a signalling nan
    CHECK(fcvt5(real(0x7ff0000000000001ull), dec, sign) == "1#SNAN");
    CHECK(dec == 1);
}

namespace {
uint64_t bitsOf(double v) {
    uint64_t u;
    std::memcpy(&u, &v, 8);
    return u;
}
double atof80(const char* s) { return engine::crtMsvcr80.atof(s); }
}  // namespace

TEST_CASE("msvcr80 atof: the grammar of ___strgtold12_l") {
    CHECK(atof80("") == 0.0);
    CHECK(atof80("abc") == 0.0);
    CHECK(atof80(" \t\n\v\f\r12") == 12.0);
    CHECK(atof80("+.5") == 0.5);
    CHECK(atof80("-.5e1") == -5.0);
    CHECK(atof80("1.5E3") == 1500.0);
    CHECK(atof80("1.5D3") == 1500.0);
    CHECK(atof80("1.5d-3") == 0.0015);
    CHECK(atof80("12abc") == 12.0);
    CHECK(atof80("1e") == 1.0);
    CHECK(atof80("1e+") == 1.0);
    CHECK(atof80("3-4") == 3.0);
    // no hex, no inf, no nan, which the host's strtod reads
    CHECK(atof80("0x10") == 0.0);
    CHECK(atof80("inf") == 0.0);
    CHECK(atof80("nan") == 0.0);
    CHECK(atof80(".") == 0.0);
    CHECK(atof80("-") == 0.0);
    // a sign and zeros only: a signed zero; no digit at all: +0
    CHECK(bitsOf(atof80("-0")) == 0x8000000000000000ull);
    CHECK(bitsOf(atof80("-0.000")) == 0x8000000000000000ull);
    CHECK(bitsOf(atof80("-x")) == 0);
    CHECK(atof80("007.25") == 7.25);
    CHECK(atof80("0.000123") == 0.000123);
}

TEST_CASE("msvcr80 atof: values, range and the rounding of __ld12tod") {
    CHECK(atof80("0.1") == 0.1);
    CHECK(atof80("123.456") == 123.456);
    CHECK(atof80("3.14159265358979323846") == 3.141592653589793);
    CHECK(atof80("1e308") == 1e308);
    CHECK(atof80("1.7976931348623157e308") == 1.7976931348623157e308);
    CHECK(std::isinf(atof80("1e309")));
    CHECK(atof80("-1e309") == -std::numeric_limits<double>::infinity());
    CHECK(std::isinf(atof80("1e99999")));
    CHECK(atof80("1e-400") == 0.0);
    CHECK(atof80("1e-99999") == 0.0);
    CHECK(atof80("4.9e-324") == 5e-324);
    CHECK(atof80("2.2250738585072014e-308") == 2.2250738585072014e-308);
    // 2^53 + 1 and 2^53 + 3 are halfway: _RoundMan rounds up only with a bit below the half set, so both go down,
    // where round to even takes 2^53 + 3 up to 2^53 + 4
    CHECK(bitsOf(atof80("9007199254740993")) == bitsOf(9007199254740992.0));
    CHECK(bitsOf(atof80("9007199254740995")) == bitsOf(9007199254740994.0));
    // 25 digits at most, then 24: the digits that would lift it past the half are dropped (the host gives 2^53 + 2)
    CHECK(bitsOf(atof80("9007199254740993.0000000000000001")) == bitsOf(9007199254740992.0));
    // past 25 integer digits the rest only counts in the exponent
    CHECK(atof80("1000000000000000000000000000000") == 1e30);
}

TEST_CASE("CXString::toDouble: the game's crt") {
    CHECK(script::toDouble("9007199254740995") == 9007199254740994.0);
    CHECK(script::toDouble("  -2.5") == -2.5);
    CHECK(script::toDouble("1e5x") == 100000.0);
}
