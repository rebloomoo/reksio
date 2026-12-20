#pragma once
// msvcr80.dll's own functions behind crtMsvcr80 (crt.h), for the hook and the tests
#include <cstddef>
#include <cstdint>
#include <string>

namespace bloomoo::engine::msvcr80 {

// _fcvt 0x78151df8: the digits it returns, *dec the point's place, *sign 1 for a minus
std::string fcvt(double v, int ndec, int* dec, int* sign);
// atof 0x78151c99: ___strgtold12_l's 25 digits and 80 bit tables, then __ld12tod
double atof(const char* s);

// _STRFLT: the sign character, the decimal point's place, the flag, the digits
struct Strflt {
    int sign = 0;
    int decpt = 0;
    int flag = 0;
    char mantissa[0x16] = {};
};
// _fltout2 0x78149d0a: the double's 17 digits. zeroSign false: xp msvcrt's, whose zero has the sign ' '
// (crt/msvcrt_xp.h)
Strflt fltout2(double v, bool zeroSign = true);
// __fptostr 0x7814d32a: digits characters into buf (size bytes), rounded, s.decpt one up when the rounding carries
void fptostr(char* buf, size_t size, int digits, Strflt& s);

}
