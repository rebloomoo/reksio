// the port of msvcr80's asin in objects/msvcr80_asin.h. no value here comes from the dll: the exact bits below are
// what the port itself gives, kept as regression values, and the comparison is with the platform's libm
#include <doctest.h>

#include "objects/msvcr80_asin.h"

#include <cmath>
#include <cstdint>

using namespace bloomoo::objects;

namespace {
uint64_t ulpsApart(double a, double b) {
    const auto order = [](double v) {
        const int64_t i = (int64_t)msvcr80::bits(v);
        return i < 0 ? INT64_MIN - i : i;
    };
    const int64_t x = order(a), y = order(b);
    return x > y ? (uint64_t)x - (uint64_t)y : (uint64_t)y - (uint64_t)x;
}
}  // namespace

TEST_CASE("msvcr80 asin: regression bits of the port on each arm, not values from the dll") {
    const uint64_t pins[][2] = {
        {0x0000000000000001ull, 0x0000000000000001ull},  // tiny, denormal, not flushed
        {0x000fffffffffffffull, 0x000fffffffffffffull},
        {0x3c2fffffffffffffull, 0x3c2fffffffffffffull},  // tiny, just under 2^-60
        {0x3c30000000000000ull, 0x3c30000000000000ull},  // series, 2^-60
        {0x3f50624dd2f1a9fcull, 0x3f50624e00c1cb16ull},
        {0x3fafffffffffffffull, 0x3fb002abde953619ull},
        {0x3fb0000000000000ull, 0x3fb002abde953619ull},  // table, 1/16
        {0x3fd0000000000000ull, 0x3fd02be9ce0b87cdull},
        {0x3fe0000000000000ull, 0x3fe0c152382d7366ull},
        {0x3febafffffffffffull, 0x3ff0bad993ec49adull},
        {0x3febb00000000000ull, 0x3ff0bad993ec49aeull},  // table on the root
        {0x3feeb00000000000ull, 0x3ff488cb8fa7391full},
        {0x3fefdfffffffffffull, 0x3ff7b7d33b928c55ull},
        {0x3fefe00000000000ull, 0x3ff7b7d33b928c5bull},  // near 1
        {0x3fefffffffffffffull, 0x3ff921fb50442d18ull},
        {0xbfe0000000000000ull, 0xbfe0c152382d7366ull},
        {0xbfefe00000000000ull, 0xbff7b7d33b928c5bull},
        {0x0000000000000000ull, 0x0000000000000000ull},  // zeros keep their sign
        {0x8000000000000000ull, 0x8000000000000000ull},
        {0x3ff0000000000000ull, 0x3ff921fb54442d18ull},  // 1 exactly
        {0xbff0000000000000ull, 0xbff921fb54442d18ull},
        {0x3ff8000000000000ull, 0xfff8000000000000ull},  // above 1 and infinity, the x86 default nan
        {0xbff8000000000000ull, 0xfff8000000000000ull},
        {0x7ff0000000000000ull, 0xfff8000000000000ull},
        {0xfff0000000000000ull, 0xfff8000000000000ull},
        {0x7ff8000000000000ull, 0x7ff8000000000000ull},  // nan: quieted, sign and payload kept
        {0xfff8000000000123ull, 0xfff8000000000123ull},
        {0x7ff0000000000001ull, 0x7ff8000000000001ull},
    };
    for (const auto& p : pins) {
        CHECK(msvcr80::bits(msvcr80::asin(msvcr80::real(p[0]))) == p[1]);
    }
    // through the float store
    CHECK((float)msvcr80::asin((double)0x1.0624dep-10f) == 0x1.0624ep-10f);
    CHECK((float)msvcr80::asin((double)0x1.bb645ap-1f) == 0x1.0c11dp+0f);
    CHECK((float)msvcr80::asin((double)0x1.ffffdep-1f) == 0x1.91c26ap+0f);
}

TEST_CASE("msvcr80 asin: stays within 2 double ulps of libm and is odd") {
    uint64_t s = 88172645463325252ull;
    for (int i = 0; i < 200000; i++) {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        // every exponent from 2^-61 up to 1, whatever the mantissa
        const uint64_t lo = 0x3c20000000000000ull, hi = 0x3ff0000000000000ull;
        const double x = msvcr80::real(lo + s % (hi - lo));
        const double r = msvcr80::asin(x);
        CHECK(ulpsApart(r, std::asin(x)) <= 2);
        CHECK(msvcr80::asin(-x) == -r);
    }
}
