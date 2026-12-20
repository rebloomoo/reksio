// the x87's nan where a host computed nan becomes visible (engine/x87nan.h): riwc and ric's physics in a save state,
// world's values to the scripts; the x87 exact paths keep theirs (a negated indefinite stays 7ff8)
#include <doctest.h>

#include "engine/state/bytes.h"
#include "engine/x87nan.h"
#include "world/host.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace {
uint64_t bits(double v) {
    uint64_t u;
    std::memcpy(&u, &v, 8);
    return u;
}
uint32_t bits(float v) {
    uint32_t u;
    std::memcpy(&u, &v, 4);
    return u;
}
double ofBits(uint64_t u) {
    double v;
    std::memcpy(&v, &u, 8);
    return v;
}
// an invalid operation the compiler cannot fold away
volatile double zero = 0.0;
}  // namespace

using namespace bloomoo;

TEST_CASE("x87 nan: a host computed invalid operation's nan is the x87's indefinite where it is seen") {
    const double fresh = zero / zero;
    CHECK(bits(engine::x87Nan(fresh)) == 0xfff8000000000000ull);
    CHECK(bits(riwc::world::Variable::ofDouble(fresh).d) == 0xfff8000000000000ull);
    const float freshf = (float)zero / (float)zero;
    CHECK(bits(engine::x87Nan(freshf)) == 0xffc00000u);
    CHECK(engine::x87Nan(1.5) == 1.5);
    CHECK(std::isinf(engine::x87Nan(std::numeric_limits<double>::infinity())));
    CHECK(bits(engine::x87Nan(ofBits(0x7ff8000000000001ull))) == 0x7ff8000000000001ull);
}

TEST_CASE("x87 nan: only the host computed sections of a save state turn their nans") {
    engine::state::Writer w;
    w.f64(ofBits(0x7ff8000000000000ull));  // an x87 exact value: a negated indefinite, kept
    w.x87nan = true;
    w.f64(zero / zero);
    w.f32((float)zero / (float)zero);
    engine::state::Reader r(w.b);
    CHECK(bits(r.f64()) == 0x7ff8000000000000ull);
    CHECK(bits(r.f64()) == 0xfff8000000000000ull);
    CHECK(bits(r.f32()) == 0xffc00000u);
}
