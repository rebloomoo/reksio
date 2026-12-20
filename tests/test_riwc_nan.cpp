// riwc's sekai fpu ops give the x87's nans at 53 bits too (x87::nanOf): the indefinite for an invalid operation,
// an operand's nan passed on quieted
#include <doctest.h>

#include "sekai/fpu.h"

#include <cstdint>
#include <cstring>
#include <limits>

namespace {
uint64_t bits(double v) {
    uint64_t u;
    std::memcpy(&u, &v, 8);
    return u;
}
double ofBits(uint64_t u) {
    double v;
    std::memcpy(&v, &u, 8);
    return v;
}
}  // namespace

namespace fpu = bloomoo::riwc::sekai::fpu;

TEST_CASE("riwc sekai fpu: invalid operations give the x87 indefinite at 53 bits") {
    const double inf = std::numeric_limits<double>::infinity();
    fpu::pc = fpu::Pc::p53;
    CHECK(bits(fpu::div(0.0, 0.0)) == 0xfff8000000000000ull);
    CHECK(bits(fpu::sub(inf, inf)) == 0xfff8000000000000ull);
    CHECK(bits(fpu::add(inf, -inf)) == 0xfff8000000000000ull);
    CHECK(bits(fpu::mul(0.0, inf)) == 0xfff8000000000000ull);
    CHECK(bits(fpu::sqrt(-1.0)) == 0xfff8000000000000ull);
    // a nan operand is passed on, quieted
    CHECK(bits(fpu::add(ofBits(0x7ff0000000000001ull), 1.0)) == 0x7ff8000000000001ull);
    CHECK(fpu::add(1.0, 2.0) == 3.0);
}
