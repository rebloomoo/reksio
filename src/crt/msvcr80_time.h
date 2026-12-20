#pragma once
// msvcr80.dll's _time64 and _gmtime64 as rikn's and rikwa's bloomoo.dll call them (the game's own msvcr80.dll, sha256
// 120cd25f5d6002ff...), read with rea through the crt job server: _time64 0x781822b8 (__aulldiv 0x78193010),
// _gmtime64 0x78181699, ___getgmtimebuf 0x781813f1, _gmtime64_s 0x7818145d (__alldiv 0x78193080, __allmul
// 0x7814dc10, the month tables _lpdays 0x781c1f5c and _days 0x781c1f90), _invalid_parameter 0x78138860
#include <cstdint>

namespace bloomoo::crt::msvcr80 {

// struct tm as msvcr80 lays it out: nine ints, 0x24 bytes
struct Tm80 {
    int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
};
static_assert(sizeof(Tm80) == 0x24);

// the errno the time functions set on the calling thread (EINVAL 0x16, ENOMEM 0xc), for the tests
int& timeErrno();

// the FILETIME GetSystemTimeAsFileTime gives for a host second count since 1970 (100 ns steps since 1601)
uint64_t fileTimeOf(int64_t unixSeconds);

// _time64(t) 0x781822b8: the FILETIME plus 0xfe624e212ac18000 (minus the 1601 to 1970 bias, mod 2^64), unsigned
// over 10000000; stored to *t when t is not null, and returned
int64_t time64(int64_t* t, uint64_t fileTime);

// _gmtime64_s(tm, t) 0x7818145d: 0, or the errno. a null tm or t, or *t past 0x793406fff (3001-01-01 07:59:59
// utc), is the invalid parameter (the dll sets no handler: the process ends; a strict stop, else EINVAL). a negative
// *t is EINVAL with no invalid parameter. on every error past the null tm the tm is all 0xff bytes
int gmtime64s(Tm80* tm, const int64_t* t);

// _gmtime64(t) 0x78181699: the calling thread's buffer (___getgmtimebuf: allocated once per thread, 0x24 bytes),
// filled by _gmtime64_s; null when it gives an error (the buffer then all 0xff bytes)
Tm80* gmtime64(const int64_t* t);

}  // namespace bloomoo::crt::msvcr80
