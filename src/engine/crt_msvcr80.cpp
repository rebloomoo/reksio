#include "engine/crt.h"
#include "engine/crt_msvcr80.h"
#include "objects/msvcr80_powlog.h"
#include "crt/msvcr80_printf.h"
#include "crt/msvcr80_time.h"

#include <climits>
#include <cstdlib>
#include <ctime>

namespace bloomoo::engine {

// msvcr80.dll (RiKN-Patched and RiKwA-Patched, the same file: sha256 120cd25f5d6002ff...). the
// state is _holdrand, _tiddata+0x14 of the calling thread (_getptd 0x78132d8f): every thread has
// its own, 1 from _initptd 0x78132c58 (mov [esi+0x14], 1 at 0x78132c7f) until that thread calls
// srand. thread_local is that: a draw on a thread that never seeded starts from 1
static thread_local uint32_t holdrand = 1;

// rand 0x7816d2e0: _holdrand = _holdrand * 0x343fd + 0x269ec3, (_holdrand >> 0x10) & 0x7fff
static int rand80() {
    holdrand = holdrand * 0x343fdu + 0x269ec3u;
    return (int)(holdrand >> 0x10 & 0x7fff);
}

// srand 0x7816d2d3: _holdrand = seed
static void srand80(uint32_t seed) { holdrand = seed; }

static uint32_t state80() { return holdrand; }

// atoi through strtoxl 0x7814cc49, which holds a long at the limits; the host's atoi wraps a 64 bit long
static int atoi80(const char* s) {
    long long v = std::strtoll(s, nullptr, 10);
    return v > INT_MAX ? INT_MAX : v < INT_MIN ? INT_MIN : (int)v;
}

// _ftol2 0x1015b1c0 in the dlls, its sse2 path (objects/x87_math.h)
static int ftol80(double x) { return objects::x87::ftol(x); }

// _time64(0) 0x781822b8 (crt/msvcr80_time.cpp) of the FILETIME the host's second gives: 64 bits
static int64_t time80(int64_t unixSeconds) { return crt::msvcr80::time64(nullptr, crt::msvcr80::fileTimeOf(unixSeconds)); }

// _gmtime64 0x78181699 (crt/msvcr80_time.cpp): false where it returns null (a negative time; past 0x793406fff the
// invalid parameter first)
static bool gmtime80(int64_t t, std::tm& out) {
    out = std::tm{};
    const crt::msvcr80::Tm80* r = crt::msvcr80::gmtime64(&t);
    if (!r) return false;
    out.tm_sec = r->tm_sec;
    out.tm_min = r->tm_min;
    out.tm_hour = r->tm_hour;
    out.tm_mday = r->tm_mday;
    out.tm_mon = r->tm_mon;
    out.tm_year = r->tm_year;
    out.tm_wday = r->tm_wday;
    out.tm_yday = r->tm_yday;
    out.tm_isdst = r->tm_isdst;
    return true;
}

const Crt crtMsvcr80 = {"msvcr80", rand80, srand80, state80, msvcr80::fcvt, msvcr80::atof,
                          objects::msvcr80::powlog::ciPow, objects::msvcr80::powlog::ciLog,
                          atoi80, ftol80, time80, gmtime80, crt::msvcr80::gcvt};

}
