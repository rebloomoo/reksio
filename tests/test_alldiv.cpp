// __alldiv of both dlls (objects/alldiv.h)
#include <doctest.h>

#include "objects/alldiv.h"

#include <cstdint>

using bloomoo::objects::alldiv;

TEST_CASE("__alldiv: truncation toward zero for every sign") {
    CHECK(alldiv(7, 2) == 3);
    CHECK(alldiv(-7, 2) == -3);
    CHECK(alldiv(7, -2) == -3);
    CHECK(alldiv(-7, -2) == 3);
    CHECK(alldiv(0, -5) == 0);
    // a divisor past 32 bits, the shifted path of the dll
    CHECK(alldiv(0x7fffffffffffffffll, 0x100000001ll) == 0x7fffffffll);
    CHECK(alldiv(-0x7fffffffffffffffll, 0x123456789ll) == -(0x7fffffffffffffffll / 0x123456789ll));
    CHECK(alldiv(INT64_MIN, 2) == INT64_MIN / 2);
    CHECK(alldiv(INT64_MIN, INT64_MIN) == 1);
}

TEST_CASE("__alldiv: INT64_MIN / -1 is INT64_MIN, no trap") {
    CHECK(alldiv(INT64_MIN, -1) == INT64_MIN);
    CHECK(alldiv(INT64_MIN, 1) == INT64_MIN);
}
