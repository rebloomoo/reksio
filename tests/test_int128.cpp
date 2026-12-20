// engine/int128.h: the 128 bit integers of the crt ports where the compiler has none (the windows i686 build) give
// the bits the compiler's own give, for every operation the ports use
#include "doctest.h"

#include "engine/int128.h"

#include <cstdint>

using namespace bloomoo;

#ifdef __SIZEOF_INT128__
namespace {
using N = unsigned __int128;
using NS = __int128;
U128Soft soft(N v) { return {(uint64_t)(v >> 64), (uint64_t)v}; }
bool same(U128Soft s, N n) { return s.hi == (uint64_t)(n >> 64) && s.lo == (uint64_t)n; }
uint64_t state = 0x9e3779b97f4a7c15ull;
uint64_t next() {
    uint64_t z = (state += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}
// values of every size: zero, small, one word, both words, the edges
N value() {
    switch (next() % 6) {
    case 0: return 0;
    case 1: return next() % 1000;
    case 2: return next();
    case 3: return ~(N)0 - next() % 3;
    case 4: return (N)1 << (next() % 128);
    default: return (N)next() << 64 | next();
    }
}
}

TEST_CASE("int128: the soft integers give the compiler's bits") {
    for (int i = 0; i < 200000; i++) {
        const N a = value(), b = value();
        const int n = (int)(next() % 130);
        const U128Soft sa = soft(a), sb = soft(b);
        REQUIRE(same(sa + sb, a + b));
        REQUIRE(same(sa - sb, a - b));
        REQUIRE(same(sa * sb, a * b));
        REQUIRE(same(sa | sb, a | b));
        REQUIRE(same(sa & sb, a & b));
        REQUIRE(same(~sa, ~a));
        REQUIRE(same(sa << n, n >= 128 ? (N)0 : a << n));
        REQUIRE(same(sa >> n, n >= 128 ? (N)0 : a >> n));
        REQUIRE((sa < sb) == (a < b));
        REQUIRE((sa > sb) == (a > b));
        REQUIRE((sa >= sb) == (a >= b));
        REQUIRE((sa <= sb) == (a <= b));
        REQUIRE((sa == sb) == (a == b));
        REQUIRE((uint64_t)sa == (uint64_t)a);
        REQUIRE((bool)sa == (a != 0));
        U128Soft inc = sa;
        inc++;
        REQUIRE(same(inc, a + 1));
        // the signed half: products, sums, negation, the sign
        const NS x = (NS)(int64_t)next() * (NS)(int64_t)(next() % 100000), y = (NS)(int64_t)next();
        const I128Soft sx = I128Soft(soft((N)x)), sy = I128Soft(soft((N)y));
        REQUIRE(same((sx + sy).u, (N)(x + y)));
        REQUIRE(same((sx * sy).u, (N)(x * y)));
        REQUIRE(same((-sx).u, (N)(-x)));
        REQUIRE((sx < I128Soft(0)) == (x < 0));
        REQUIRE((sx < sy) == (x < y));
        const int64_t k = (int64_t)next();
        REQUIRE(same(I128Soft(k).u, (N)(NS)k));
        REQUIRE(same((I128Soft(1) << (n % 127)).u, (N)((NS)1 << (n % 127))));
    }
}
#endif
