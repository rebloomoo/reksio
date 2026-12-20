// port wave port-rikn-2: the rest of the open rows of RiKN's bloomoodll.dll, each case from
// the REA decompile or listing of N (and W where the body is shared)
#include <doctest.h>

#include <cstring>
#include <limits>

#include "crt/msvcr80_printf.h"
#include "engine/game.h"
#include "script/xstring.h"

using namespace bloomoo;

TEST_CASE("port-rikn-2: N's pollers tick only while the app is active (the poller thread 0x101009c0)") {
    // nemo.exe passes 0 (byte 0x419ae4) as the CWindow ctor's last argument, so 0x101026c0 starts the
    // thread, Tick 0x101010d0 leaves the pollers' vt 0 to it, and it calls them only while +0xc4 is 1
    CHECK(engine::gameRikn.pollersOnlyWhenActive);
    CHECK(engine::gameRikwa.pollersOnlyWhenActive);
}

namespace {
std::string pf(const char* f, std::vector<crt::msvcr80::PrintfArg> a) { return crt::msvcr80::sprintf(f, a); }
std::vector<crt::msvcr80::PrintfArg> dbl(double v) {
    uint64_t u;
    std::memcpy(&u, &v, 8);
    return {crt::msvcr80::argInt((int32_t)(uint32_t)u), crt::msvcr80::argInt((int32_t)(uint32_t)(u >> 32))};
}
}  // namespace

TEST_CASE("port-rikn-2: msvcr80 sprintf's integer, char and string conversions (_output_l 0x781413f3)") {
    using crt::msvcr80::argInt;
    using crt::msvcr80::argText;
    CHECK(pf("%d|%5d|%-5d|%05d|%+d|% d", {argInt(-12), argInt(34), argInt(5), argInt(-6), argInt(7), argInt(8)}) ==
          "-12|   34|5    |-0006|+7| 8");
    CHECK(pf("%x %X %#x %#o %o %u", {argInt(255), argInt(255), argInt(255), argInt(8), argInt(0), argInt(-1)}) ==
          "ff FF 0xff 010 0 4294967295");
    // %p is eight upper hex digits; a zero takes no "0x" even with '#'
    CHECK(pf("%p %#x", {argInt(0x1234), argInt(0)}) == "00001234 0");
    CHECK(pf("%.3d %.0d|", {argInt(7), argInt(0)}) == "007 |");
    CHECK(pf("%hd %hu", {argInt(0x18000), argInt(-1)}) == "-32768 65535");
    CHECK(pf("%I64d %lld", {argInt(-1), argInt(-1), argInt(5), argInt(0)}) == "-1 5");
    CHECK(pf("%c%3c", {argInt('a'), argInt('b')}) == "a  b");
    CHECK(pf("%s|%.2s|%5s|%-4s|", {argText("abc"), argText("abc"), argText("ab"), argText("x")}) == "abc|ab|   ab|x   |");
    CHECK(pf("%s", {argInt(0)}) == "(null)");
    CHECK(pf("%*d|%-*d|", {argInt(4), argInt(1), argInt(3), argInt(2)}) == "   1|2  |");
    CHECK(pf("100%%", {}) == "100%");
    // an I not before d i o u x X is written as it is
    CHECK(pf("%Iq", {}) == "Iq");
}

TEST_CASE("port-rikn-2: msvcr80 sprintf's float conversions (__cfltcvt_l and the cfto* helpers)") {
    CHECK(pf("%f", dbl(1.5)) == "1.500000");
    CHECK(pf("%.2f", dbl(-0.125)) == "-0.13");
    CHECK(pf("%e", dbl(1.5)) == "1.500000e+000");
    CHECK(pf("%E", dbl(-12345.678)) == "-1.234568E+004");
    CHECK(pf("%g", dbl(0.0001)) == "0.0001");
    CHECK(pf("%g", dbl(0.00001)) == "1e-005");
    CHECK(pf("%g", dbl(100000.0)) == "100000");
    CHECK(pf("%g", dbl(1000000.0)) == "1e+006");
    CHECK(pf("%G", dbl(1.5e-10)) == "1.5E-010");
    CHECK(pf("%#g", dbl(1.0)) == "1.00000");
    CHECK(pf("%#.0f", dbl(3.0)) == "3.");
    // __fptostr rounds a next digit past 4 up
    CHECK(pf("%.0e", dbl(25.0)) == "3e+001");
    // no precision is 6 for %a too; the rounding takes a next hex digit past 8 only
    CHECK(pf("%a", dbl(1.0)) == "0x1.000000p+0");
    CHECK(pf("%.1a", dbl(1.96875)) == "0x1.fp+0");
    CHECK(pf("%.1a", dbl(1.97265625)) == "0x2.0p+0");
    CHECK(pf("%A", dbl(-0.5)) == "-0X1.000000P-1");
    CHECK(pf("%08.3f", dbl(-1.5)) == "-001.500");
    CHECK(pf("%f", dbl(std::numeric_limits<double>::infinity())) == "1.#INF00");
}

TEST_CASE("port-rikn-2: msvcr80 _gcvt 0x781520bc and CXString::operator=(double) N 0x100fc850") {
    CHECK(crt::msvcr80::gcvt(1.5, 9) == "1.5");
    CHECK(crt::msvcr80::gcvt(100.0, 9) == "100.");
    CHECK(crt::msvcr80::gcvt(123456789.0, 9) == "123456789");
    CHECK(crt::msvcr80::gcvt(1e10, 9) == "1.e+010");
    CHECK(crt::msvcr80::gcvt(0.01, 9) == "1.e-002");
    CHECK(crt::msvcr80::gcvt(0.1, 9) == "0.1");
    CHECK(crt::msvcr80::gcvt(-2.25, 9) == "-2.25");
    CHECK(crt::msvcr80::gcvt(0.0, 9) == "0.");
    script::XStr s = script::xOf("abc");
    script::xAssignDouble(s, 0.5);
    CHECK(s.text == "0.5");
    CHECK(s.len == 3);
    CHECK(s.cap == 0x20);
}

TEST_CASE("port-rikn-2: CXString::Format goes through msvcr80's sprintf") {
    script::XStr s = script::xOf("");
    script::xFormat(s, "%d-%d", 3, 4);
    CHECK(s.text == "3-4");
    // two ints read as one double (the dll pushes dwords)
    script::xFormat(s, "%.1f", 0, 0x3ff80000);
    CHECK(s.text == "1.5");
    script::xFormat(s, "<%s:%d>", script::xOf("ab"), 9);
    CHECK(s.text == "<ab:9>");
}
