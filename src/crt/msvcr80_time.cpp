// msvcr80's _time64 and _gmtime64 (crt/msvcr80_time.h), instruction for instruction from the rea listings of the
// game's msvcr80.dll
#include "crt/msvcr80_time.h"

#include <cstdio>
#include <cstring>

#include "objects/behaviour.h"

namespace bloomoo::crt::msvcr80 {

namespace {

constexpr int kEinval = 0x16;

// _lpdays 0x781c1f5c and _days 0x781c1f90: the day of the year before each month starts, less one
constexpr int kLpdays[13] = {-1, 30, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
constexpr int kDays[13] = {-1, 30, 58, 89, 119, 150, 180, 211, 242, 272, 303, 333, 364};

// _invalid_parameter 0x78138860 with no handler set (the dll sets none): TerminateProcess(0xc000000d)
void invalidParameter(const char* where) {
    if (objects::strictMode()) objects::strictCrash(where);
    std::fprintf(stderr, "msvcr80 %s: invalid parameter, the process ends\n", where);
}

// the leap test both arms of 0x78181567 / 0x781815a4 make: y % 4 == 0 and y % 100 != 0, or (y + 1900) % 400 == 0
bool leap(int32_t y) { return (y % 4 == 0 && y % 100 != 0) || (y + 0x76c) % 400 == 0; }

}  // namespace

int& timeErrno() {
    static thread_local int e = 0;
    return e;
}

uint64_t fileTimeOf(int64_t unixSeconds) { return (uint64_t)unixSeconds * 10000000ull + 0x019db1ded53e8000ull; }

int64_t time64(int64_t* t, uint64_t fileTime) {
    // add 0x2ac18000 / adc 0xfe624e21, then __aulldiv by 10000000
    const int64_t v = (int64_t)((fileTime + 0xfe624e212ac18000ull) / 10000000ull);
    if (t) *t = v;
    return v;
}

int gmtime64s(Tm80* tm, const int64_t* t) {
    if (!tm) {
        timeErrno() = kEinval;
        invalidParameter("_gmtime64_s 0x7818145d (a null tm)");
        return kEinval;
    }
    std::memset(tm, 0xff, sizeof(Tm80));
    if (!t) {
        timeErrno() = kEinval;
        invalidParameter("_gmtime64_s 0x7818145d (a null time)");
        return kEinval;
    }
    const int64_t tv = *t;
    // 0x781814ab: a negative time is EINVAL, no invalid parameter
    if (tv < 0) {
        timeErrno() = kEinval;
        return kEinval;
    }
    // 0x781814c7: the high dword above 7, or 7 with the low one above 0x93406fff
    if (tv > 0x793406fffll) {
        timeErrno() = kEinval;
        invalidParameter("_gmtime64_s 0x7818145d (a time past 0x793406fff)");
        return kEinval;
    }
    // __alldiv by 365 days, the low dword: the years since 1970 counted in 365 day years
    const int32_t years = (int32_t)(tv / 0x1e13380);
    int32_t y = years + 0x46;
    const int32_t ym1 = y - 1;
    // the leap days before the year: idiv truncates, (ym1 + (sign & 3)) >> 2 is ym1 / 4
    const int32_t ld = (y + 0x12b) / 400 - ym1 / 100 + ym1 / 4 - 0x11;
    // __allmul(years, -365), minus ld, __allmul by 86400, plus the time
    int64_t rem = ((int64_t)years * -365 - (int64_t)ld) * 0x15180 + tv;
    bool isLeap = false;
    if (rem < 0) {
        // one year back: 365 days more, 366 when that year is a leap year
        rem += 0x1e13380;
        y = ym1;
        if (leap(y)) {
            rem += 0x15180;
            isLeap = true;
        }
    } else if (leap(y)) {
        isLeap = true;
    }
    tm->tm_year = y;
    const int32_t yday = (int32_t)(rem / 0x15180);
    tm->tm_yday = yday;
    rem += (int64_t)yday * -0x15180;
    const int* table = isLeap ? kLpdays : kDays;
    int i = 1;
    while (table[i] < yday) ++i;
    tm->tm_mon = i - 1;
    tm->tm_mday = yday - table[i - 1];
    tm->tm_wday = ((int32_t)(tv / 0x15180) + 4) % 7;
    const int32_t hour = (int32_t)(rem / 0xe10);
    tm->tm_hour = hour;
    rem += (int64_t)hour * -0xe10;
    const int32_t min = (int32_t)(rem / 0x3c);
    tm->tm_min = min;
    tm->tm_isdst = 0;
    tm->tm_sec = (int32_t)(uint32_t)rem - min * 0x3c;
    return 0;
}

Tm80* gmtime64(const int64_t* t) {
    // ___getgmtimebuf: _tiddata +0x44, _malloc_crt(0x24) the first time on each thread (the port's allocation does
    // not fail, so its ENOMEM arm never runs)
    static thread_local Tm80 buf;
    return gmtime64s(&buf, t) != 0 ? nullptr : &buf;
}

}  // namespace bloomoo::crt::msvcr80
