// timewrap: the dlls' out of line time() / gmtime() inlines (engine/timewrap_rikn_rikwa) and msvcr80's _time64 /
// _gmtime64 under them (crt/msvcr80_time)
#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <ctime>
#include <initializer_list>

#include "crt/msvcr80_time.h"
#include "engine/crt.h"
#include "engine/timewrap_rikn_rikwa.h"
#include "objects/behaviour.h"
#include "objects/system.h"

using namespace bloomoo;
namespace m80 = crt::msvcr80;

namespace {
constexpr int64_t kMax = 0x793406fffll;  // 3001-01-01 07:59:59 utc

struct NoStrict {
    bool was = objects::strictMode();
    NoStrict() { objects::strictMode() = false; }
    ~NoStrict() { objects::strictMode() = was; }
};

bool allFF(const m80::Tm80& t) {
    unsigned char b[sizeof t];
    std::memcpy(b, &t, sizeof t);
    for (unsigned char c : b)
        if (c != 0xff) return false;
    return true;
}

// the host's proleptic utc calendar, the reference for 0 .. the limit
void sameAsHost(int64_t t) {
    m80::Tm80 m{};
    REQUIRE(m80::gmtime64s(&m, &t) == 0);
    std::time_t tt = (std::time_t)t;
    std::tm h{};
#ifdef _WIN32
    gmtime_s(&h, &tt);
#else
    gmtime_r(&tt, &h);
#endif
    CHECK(m.tm_sec == h.tm_sec);
    CHECK(m.tm_min == h.tm_min);
    CHECK(m.tm_hour == h.tm_hour);
    CHECK(m.tm_mday == h.tm_mday);
    CHECK(m.tm_mon == h.tm_mon);
    CHECK(m.tm_year == h.tm_year);
    CHECK(m.tm_wday == h.tm_wday);
    CHECK(m.tm_yday == h.tm_yday);
    CHECK(m.tm_isdst == 0);
}
}  // namespace

TEST_CASE("msvcr80 _gmtime64_s 0x7818145d: the calendar from 1970 to its limit") {
    m80::Tm80 m{};
    const int64_t zero = 0;
    REQUIRE(m80::gmtime64s(&m, &zero) == 0);
    CHECK(m.tm_year == 70);
    CHECK(m.tm_mon == 0);
    CHECK(m.tm_mday == 1);
    CHECK(m.tm_wday == 4);
    CHECK(m.tm_yday == 0);
    CHECK(m.tm_hour == 0);

    REQUIRE(m80::gmtime64s(&m, &kMax) == 0);
    CHECK(m.tm_year == 1101);
    CHECK(m.tm_mon == 0);
    CHECK(m.tm_mday == 1);
    CHECK(m.tm_hour == 7);
    CHECK(m.tm_min == 59);
    CHECK(m.tm_sec == 59);
    CHECK(m.tm_yday == 0);

    // every year's first and last second, the leap days, 2000 and 2100
    for (int64_t t = 0; t <= kMax; t += 86400 * 59 + 3601) sameAsHost(t);
    // int64_t is long on linux, long long on macos: the list names its type
    for (int64_t t : std::initializer_list<int64_t>{951782400ll, 951868799ll, 4107456000ll, 4107542399ll, 1709164800ll,
                                                    2147483647ll, 2147483648ll, 4102444799ll, 4102444800ll, kMax - 1})
        sameAsHost(t);
    for (int y = 1970; y < 3000; ++y) {
        std::tm h{};
        h.tm_year = y - 1900;
        h.tm_mday = 1;
#ifdef _WIN32
        const int64_t t = (int64_t)_mkgmtime(&h);
#else
        const int64_t t = (int64_t)timegm(&h);
#endif
        sameAsHost(t);
        if (t > 0) sameAsHost(t - 1);
    }
}

TEST_CASE("msvcr80 _gmtime64_s 0x7818145d: the errors fill the tm with 0xff") {
    NoStrict ns;
    m80::Tm80 m{};
    // negative: EINVAL, no invalid parameter
    const int64_t neg = -1;
    m80::timeErrno() = 0;
    CHECK(m80::gmtime64s(&m, &neg) == 0x16);
    CHECK(m80::timeErrno() == 0x16);
    CHECK(allFF(m));
    // past 0x793406fff: the invalid parameter (a strict stop), then EINVAL
    m = {};
    const int64_t over = kMax + 1;
    CHECK(m80::gmtime64s(&m, &over) == 0x16);
    CHECK(allFF(m));
    m = {};
    CHECK(m80::gmtime64s(&m, nullptr) == 0x16);
    CHECK(allFF(m));
    CHECK(m80::gmtime64s(nullptr, &neg) == 0x16);

    // _gmtime64 0x78181699: null on an error, the thread's buffer left all 0xff
    const int64_t zero = 0;
    m80::Tm80* b = m80::gmtime64(&zero);
    REQUIRE(b != nullptr);
    CHECK(b->tm_year == 70);
    CHECK(m80::gmtime64(&neg) == nullptr);
    CHECK(allFF(*b));
    const int64_t t2 = 1700000000;
    CHECK(m80::gmtime64(&t2) == b);
    CHECK(b->tm_year == 123);
}

TEST_CASE("msvcr80 _time64 0x781822b8: the FILETIME in seconds, stored when asked") {
    CHECK(m80::fileTimeOf(0) == 0x019db1ded53e8000ull);
    CHECK(m80::time64(nullptr, m80::fileTimeOf(0)) == 0);
    int64_t out = 7;
    CHECK(m80::time64(&out, m80::fileTimeOf(1700000000)) == 1700000000);
    CHECK(out == 1700000000);
    // the 100 ns steps are dropped, not rounded
    CHECK(m80::time64(nullptr, m80::fileTimeOf(5) + 9999999) == 5);
    // a FILETIME before 1970 wraps: the add is mod 2^64 and the divide unsigned
    CHECK(m80::time64(nullptr, 0) == (int64_t)(0xfe624e212ac18000ull / 10000000ull));
}

TEST_CASE("time() / gmtime() inlines N 0x100924c0 / W 0x10092950 .., N 0x100924b0 / W 0x10092940") {
    auto was = objects::SystemObj::now();
    objects::SystemObj::now() = [] { return (std::time_t)1762905600; };  // 2025-11-12 00:00:00
    int64_t t = 0;
    CHECK(engine::timewrap::timeInl(nullptr) == 1762905600);
    CHECK(engine::timewrap::timeInl(&t) == 1762905600);
    CHECK(t == 1762905600);
    m80::Tm80* g = engine::timewrap::gmtimeInl(&t);
    REQUIRE(g != nullptr);
    CHECK(g->tm_year == 125);
    CHECK(g->tm_mon == 10);
    CHECK(g->tm_mday == 12);
    CHECK(g->tm_wday == 3);
    CHECK(g == m80::gmtime64(&t));
    {
        NoStrict ns;
        const int64_t neg = -5;
        CHECK(engine::timewrap::gmtimeInl(&neg) == nullptr);
    }
    objects::SystemObj::now() = was;
}

TEST_CASE("crtMsvcr80 time / gmtime: msvcr80's _time64 and _gmtime64") {
    std::tm out{};
    CHECK(engine::crtMsvcr80.time(1762905600) == 1762905600);
    REQUIRE(engine::crtMsvcr80.gmtime(1762905600, out));
    CHECK(out.tm_year == 125);
    CHECK(out.tm_wday == 3);
    CHECK(out.tm_yday == 315);
    NoStrict ns;
    CHECK_FALSE(engine::crtMsvcr80.gmtime(-1, out));
}
