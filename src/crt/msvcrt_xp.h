#pragma once
// the parts of windows xp's msvcrt.dll (7.0.2600.5512, xpsp.080413-2111, sha256 8619d345c864cd8e...) riwc's dlls call.
// riwc's BlooMooDLL.dll, World.dll, Sekai.dll and Wehikul.exe import MSVCRT.dll, not msvcr80, so they get these, not
// the engine's crt (engine/crt_msvcr80). read with rea (ghidra 12.1.4); addresses are the dll's own (image base
// 0x77c10000). only what behaves otherwise than msvcr80 as the port has it is here.
// the engine reaches these through the crt hook (engine/crt.h, crtMsvcrtXp in crt_msvcrt_xp.cpp)
#include <cstdint>
#include <cstring>
#include <ctime>
#include <string>

namespace bloomoo::riwc::crt {

// _ftol 0x77c4fa30 (export 281), the whole function: fstcw, or ah 0x0c (rounding to chop, the rest of the control word
// kept), fldcw, fistp qword, fldcw back, eax = low dword, edx = high dword. no _ftol2 or _ftol2_sse in this dll.
// so: truncation toward zero to 64 bits, of which a 32-bit caller keeps the low half. a value whose truncation fits no
// int64 (|x| >= 2^63 except -2^63 itself), an infinity and a nan give the integer indefinite 0x8000000000000000
// under the masked invalid exception (bloomoo's control word masks all), whose low half is 0.
// msvcr80's _ftol2 sse path (objects/x87_math.h x87::ftol) differs exactly there: it gives 0x80000000 for anything
// outside the int range, nan and the infinities; xp wraps modulo 2^32 inside the int64 range and gives 0 outside it.
// the argument is st0; a double holds every value riwc's callers form (floats, and float sums at 53 bits)
inline int64_t ftol64(double x) {
    if (x != x || !(x >= -9223372036854775808.0 && x < 9223372036854775808.0)) return INT64_MIN;
    return (int64_t)x;
}
inline int32_t ftol(double x) {
    const uint64_t r = (uint64_t)ftol64(x);
    return (int32_t)(uint32_t)(r & 0xffffffffu);
}

// atoi 0x77c1bf18 is atol 0x77c1be7b: a null string 0; the locale's spaces skipped (the c locale's ctype bit 8:
// 0x09 to 0x0d and ' '; nothing in riwc calls setlocale); one '-' or '+'; then digits, total = digit + total * 10 in
// 32 bits with no overflow test, so it wraps; negated for '-'. msvcr80's atoi goes through strtoxl, which holds the
// value at INT_MAX / INT_MIN (script/xstring.cpp's toNumber, crtMsvcr80.atoi)
inline int32_t atoi(const char* s) {
    if (s == nullptr) return 0;
    while (*s == ' ' || (*s >= 0x09 && *s <= 0x0d)) s++;
    const unsigned char sign = (unsigned char)*s++;
    unsigned c = sign;
    if (sign == '-' || sign == '+') c = (unsigned char)*s++;
    uint32_t total = 0;
    while (c >= '0' && c <= '9') {
        total = (c - '0') + total * 10u;
        c = (unsigned char)*s++;
    }
    if (sign == '-') total = 0u - total;
    return (int32_t)total;
}

// time 0x77c4aecf: GetSystemTimeAsFileTime, (filetime - 0x19db1ded53e8000) / 10000000 through __aulldiv, and the
// low dword of that is the 32 bit time_t. from 2038-01-19 03:14:08 utc it is negative. msvcr80's _time64 keeps 64 bits
inline int32_t time32(int64_t unixSeconds) { return (int32_t)(uint32_t)(uint64_t)unixSeconds; }

// gmtime 0x77c4aa59 of a 32 bit time_t: null for a negative one (the dll then reads through the null), else the
// fields from 4 year blocks of 0x7861f80 seconds and the day tables 0x77c60088 (leap) and 0x77c600bc (not)
bool gmtime32(int32_t t, std::tm& out);

// _fcvt 0x77c1c054: _fltout2 (0x77c4c036: ___dtold, $I10_OUTPUT 0x77c4b319 with 17 digits), then __fpcvt 0x77c1bff0
// with the point's place plus ndec digits, held at 0x15b, into the thread's buffer of 0x15d bytes. the same as
// msvcr80's but for $I10_OUTPUT's zero: xp's writes the sign ' ', so -0.0 gives *sign 0 where msvcr80 gives 1; and
// msvcr80 holds the decimals before it adds them (0x78151df8), xp holds the sum
std::string fcvt(double v, int ndec, int* dec, int* sign);

// _gcvt 0x77c1c0fa: _fltout2, then e style through 0x77c4c28d (__cftoe2 0x77c4c1d8) when the exponent is below -1
// or past ndigits - 1, else f style through 0x77c4c3a3 (__cftof2 0x77c4c300), then the zeros before an 'e' or the
// end dropped after the point (the point itself stays). the text as the dll writes it into the caller's buffer,
// which it does not bound
std::string gcvt(double v, int ndigits);

}  // namespace bloomoo::riwc::crt
