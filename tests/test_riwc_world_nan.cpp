// World.dll's float maths (world/wnum.h): in a world of the x87 nan build (strict mode) the nans of objects/x87_nan.h,
// otherwise the old helpers' (RiWC-Patched/World.dll: no fchs, 39 fsub, 3 fsubr, 6 fadd, 4 fmul; camera 0x1000f8c0)
#include <doctest.h>

#include "world/wnum.h"

#include <cstdint>
#include <cstring>

namespace {
namespace n87 = bloomoo::objects::nan87;
namespace wn = bloomoo::riwc::world::wn;
constexpr uint64_t kInd = 0xfff8000000000000ull, kPos = 0x7ff8000000000000ull;
struct X87World {
    bool was = bloomoo::riwc::sekaiX87();
    explicit X87World(bool on) { bloomoo::riwc::sekaiX87() = on; }
    ~X87World() { bloomoo::riwc::sekaiX87() = was; }
};
}  // namespace

TEST_CASE("riwc world: a strict world's floats take the x87's nans (world/wnum.h)") {
    X87World on(true);
    const double ind = n87::dOf(kInd), pos = n87::dOf(kPos);
    // equal significands: the positive one, in either order
    CHECK(n87::bits(wn::fadd(ind, pos)) == kPos);
    CHECK(n87::bits(wn::fsub(pos, ind)) == kPos);
    // a float nan widened as fld m32 does, and narrowed as fstp m32
    CHECK(n87::bits(wn::d(n87::fOf(0x7fc00001u))) == 0x7ff8000020000000ull);
    CHECK(n87::bits(wn::f(n87::dOf(0xfff8000020000001ull))) == 0xffc00001u);
    CHECK(n87::bits(wn::fmul(n87::fOf(0xffc00000u), pos)) == kPos);
    // numbers as before
    CHECK(wn::f(wn::fsub(300.0, 100.0f)) == 200.0f);
}

TEST_CASE("riwc world: the default mode keeps the old helpers' nans") {
    X87World off(false);
    const double ind = n87::dOf(kInd), pos = n87::dOf(kPos);
    // objects/x87_math.h's nanOf: of equal significands the first operand
    CHECK(n87::bits(wn::fadd(ind, pos)) == n87::bits(bloomoo::objects::x87::fadd(ind, pos)));
    CHECK(n87::bits(wn::fadd(ind, pos)) == kInd);
}
