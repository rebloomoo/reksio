// xp msvcrt's conversions and gmtime (crt/msvcrt_xp.h). the digit making is msvcr80's code in both dlls
// ($I10_OUTPUT, ___dtold, __fptostr instruction for instruction, the power tables byte for byte, read with rea), so it
// comes from engine/crt_msvcr80_float.cpp with xp's zero sign
#include "crt/msvcrt_xp.h"

#include <cstring>

#include "engine/crt_msvcr80.h"

namespace bloomoo::riwc::crt {

using engine::msvcr80::Strflt;

namespace {

// _fltout2 0x77c4c036: ___dtold 0x77c4bf75, $I10_OUTPUT 0x77c4b319 with 17 digits and the flag 0
Strflt fltout2(double v) { return engine::msvcr80::fltout2(v, false); }

// __fptostr 0x77c1dee0: msvcr80's 0x7814d32a without the buffer checks; every caller here passes a size it fits
void fptostr(char* buf, int digits, Strflt& s) { engine::msvcr80::fptostr(buf, 0x400, digits, s); }

// __shift 0x77c4c1b6: the string at p moved n places on, its nul with it
void shift(char* p, int n) {
    if (n != 0) std::memmove(p + n, p, std::strlen(p) + 1);
}

// 0x77c4c28d (the e form of _gcvt): its own _fltout2, ndec + 1 digits put past the sign and the point's place, then
// __cftoe2 0x77c4c1d8 with no g flag and caps 0: the first digit moved over the point, "e+000" after the ndec
// digits, the exponent decpt - 1 of the rounded strflt added into it digit by digit (not when the first of
// $I10_OUTPUT's digits is '0')
void cftoe(double v, char* buf, int ndec) {
    Strflt s = fltout2(v);
    const char first = s.mantissa[0];
    fptostr(buf + (ndec > 0 ? 1 : 0) + (s.sign == '-' ? 1 : 0), ndec + 1, s);
    char* p = buf;
    if (s.sign == '-') *p++ = '-';
    if (ndec > 0) {
        p[0] = p[1];  // 0x77c4c219
        p++;
        *p = '.';  // the point at 0x77c5f980
    }
    char* e = p + ndec + 1;
    std::strcpy(e, "e+000");
    if (first == '0') return;
    int x = s.decpt - 1;
    if (x < 0) {
        x = -x;
        e[1] = '-';
    }
    if (x >= 100) {
        e[2] = (char)(e[2] + x / 100);
        x %= 100;
    }
    if (x >= 10) {
        e[3] = (char)(e[3] + x / 10);
        x %= 10;
    }
    e[4] = (char)(e[4] + x);
}

// 0x77c4c3a3 (the f form): its own _fltout2, decpt + ndec digits past the sign, then __cftof2 0x77c4c300 with no g
// flag: a '0' shifted in before the point when decpt < 1, the point shifted in when ndec > 0, then min(ndec, -decpt)
// zeros shifted in after it when decpt < 0, decpt being the strflt's after the rounding
void cftof(double v, char* buf, int ndec) {
    Strflt s = fltout2(v);
    fptostr(buf + (s.sign == '-' ? 1 : 0), s.decpt + ndec, s);
    char* p = buf;
    if (s.sign == '-') *p++ = '-';
    if (s.decpt > 0) {
        p += s.decpt;
    } else {
        shift(p, 1);
        *p++ = '0';
    }
    if (ndec > 0) {
        shift(p, 1);
        *p++ = '.';
        if (s.decpt < 0) {
            const int n = -s.decpt;
            if (ndec >= n) ndec = n;  // 0x77c4c378
            shift(p, ndec);
            std::memset(p, '0', (size_t)ndec);
        }
    }
}

}  // namespace

std::string fcvt(double v, int ndec, int* dec, int* sign) {
    Strflt s = fltout2(v);
    // __fpcvt 0x77c1bff0: the thread's buffer (malloc(0x15d) once; a failed malloc gives null, not modelled),
    // decpt + ndec digits held at 0x15b
    const int n = (int)((unsigned)s.decpt + (unsigned)ndec);
    char buf[0x400] = {};
    fptostr(buf, n < 0x15c ? n : 0x15b, s);
    *sign = s.sign == '-';
    *dec = s.decpt;
    return buf;
}

std::string gcvt(double v, int ndigits) {
    // 0x77c1c0fa: the exponent from a first _fltout2 picks the form
    const Strflt s = fltout2(v);
    const int x = s.decpt - 1;
    char buf[0x400] = {};
    if (x < -1 || ndigits - 1 < x) cftoe(v, buf, ndigits - 1);
    else cftof(v, buf, ndigits - s.decpt);
    // the zeros at the end of the fraction (before an 'e') dropped, the point kept
    char* p = buf;
    while (*p != 0 && *p != '.') p++;
    if (*p != 0) {
        char* q;
        do {
            p++;
            q = p;
        } while (*p != 0 && *p != 'e');
        do q--;
        while (*q == '0');
        char c;
        do {
            c = *p++;
            *++q = c;
        } while (c != 0);
    }
    return buf;
}

bool gmtime32(int32_t t, std::tm& out) {
    if (t < 0) return false;
    // the day tables at 0x77c60088 (leap) and 0x77c600bc
    static const int kLeap[13] = {-1, 30, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
    static const int kDays[13] = {-1, 30, 58, 89, 119, 150, 180, 211, 242, 272, 303, 333, 364};
    out = std::tm{};
    int rest = t % 0x7861f80;
    const int blocks = (t / 0x7861f80) * 4;
    int year = blocks + 70;
    bool leap = false;
    int r = rest;
    if (rest > 0x1e1337f) {
        r = rest - 0x1e13380;
        year = blocks + 71;
        if (r > 0x1e1337f) {
            r = rest - 0x3c26700;
            year = blocks + 72;
            if (r < 0x1e28500) {
                leap = true;
            } else {
                year = blocks + 73;
                r = rest - 0x5a4ec00;
            }
        }
    }
    out.tm_year = year;
    out.tm_yday = r / 0x15180;
    const int* m = leap ? kLeap : kDays;
    int i = 1;
    while (m[i] < out.tm_yday) i++;
    out.tm_mon = i - 1;
    out.tm_mday = out.tm_yday - m[i - 1];
    out.tm_wday = (t / 0x15180 + 4) % 7;
    out.tm_hour = (r % 0x15180) / 0xe10;
    const int s = (r % 0x15180) % 0xe10;
    out.tm_min = s / 0x3c;
    out.tm_isdst = 0;
    out.tm_sec = s % 0x3c;
    return true;
}

}  // namespace bloomoo::riwc::crt
