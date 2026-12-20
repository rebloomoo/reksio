// the x87's nan rules (objects/x87_nan.h) and the x87 nan build of riwc's physics (sekai/num.h): this file is compiled
// as that build sees it, so ode:: here is the build strict mode runs. the rules are the ones a probe measured with
// every instruction form Sekai.dll's code uses (fadd/fsub/fsubr/fmul/fdiv/fdivr m64 and m32, "op st, st(i)",
// "opp st(i), st") at precision 53 and 24, under wine and rosetta alike, as intel's sdm vol 1 table 4-7 has them
#define BLOOMOO_X87NAN 1
#include <doctest.h>

#include "objects/x87_nan.h"
#include "ode/ode.h"
#include "ode/x87.h"
#include "sekai/fpu.h"
#include "sekai/num.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace {
namespace n87 = bloomoo::objects::nan87;
using bloomoo::riwc::dR;
using bloomoo::riwc::fR;
namespace num = bloomoo::riwc::num;

uint64_t bits(dR v) { return n87::bits(v.v); }
uint32_t bits(fR v) { return n87::bits(v.v); }
dR D(uint64_t u) { return dR(n87::dOf(u)); }
fR F(uint32_t u) { return fR(n87::fOf(u)); }
// operands the compiler cannot fold
volatile double vzero = 0.0;
volatile double vinf = std::numeric_limits<double>::infinity();

constexpr uint64_t kInd = 0xfff8000000000000ull;  // the real indefinite
constexpr uint64_t kPos = 0x7ff8000000000000ull;  // the same significand, positive (a negated indefinite)
}  // namespace

TEST_CASE("x87 nan: an invalid operation gives the real indefinite") {
    const dR z = vzero, inf = vinf;
    CHECK(bits(z * inf) == kInd);
    CHECK(bits(inf - inf) == kInd);
    CHECK(bits(inf + -inf) == kInd);
    CHECK(bits(z / z) == kInd);
    CHECK(bits(inf / inf) == kInd);
    CHECK(bits(num::sqrt(dR(-1.0))) == kInd);
    CHECK(bits(fR(0.0f) * fR((float)vinf)) == 0xffc00000u);
}

TEST_CASE("x87 nan: one nan operand passes on, its sign and payload kept, in either place") {
    const dR p = D(0x7ff8000000000001ull), m = D(0xfff8000000000002ull);
    CHECK(bits(p + 3.0) == 0x7ff8000000000001ull);
    CHECK(bits(3.0 - p) == 0x7ff8000000000001ull);  // fsubr: no sign flip, the nan is the nan
    CHECK(bits(m * 5.0) == 0xfff8000000000002ull);
    CHECK(bits(5.0 / m) == 0xfff8000000000002ull);
    CHECK(bits(-p) == 0xfff8000000000001ull);           // fchs
    CHECK(bits(num::fabs(m)) == 0x7ff8000000000002ull);  // fabs
    CHECK(bits(num::sqrt(m)) == 0xfff8000000000002ull);
    // a signalling one comes out quieted
    CHECK(bits(D(0x7ff0000000000001ull) + 1.0) == 0x7ff8000000000001ull);
}

TEST_CASE("x87 nan: of two nans the larger significand, of equal ones the positive, whatever the order") {
    const dR ind = D(kInd), pos = D(kPos), big = D(0xfff8000000000001ull);
    CHECK(bits(ind + pos) == kPos);
    CHECK(bits(pos + ind) == kPos);
    CHECK(bits(ind - pos) == kPos);
    CHECK(bits(pos * ind) == kPos);
    CHECK(bits(ind / pos) == kPos);
    CHECK(bits(ind * ind) == kInd);
    CHECK(bits(pos + big) == 0xfff8000000000001ull);
    CHECK(bits(big - pos) == 0xfff8000000000001ull);
    // a quiet nan before a signalling one (the signalling one as the memory operand)
    CHECK(n87::bits(n87::binary<double>(n87::dOf(kInd), n87::dOf(0x7ff0000000000001ull))) == kInd);
    CHECK(n87::bits(n87::binary<double>(n87::dOf(0x7ff0000000000001ull), n87::dOf(kInd))) == kInd);
    // the host's own pick would differ: arm64 takes the first operand
    CHECK(bits(D(0x7ff8000000000001ull) + D(0x7ff8000000000002ull)) == 0x7ff8000000000002ull);
}

TEST_CASE("x87 nan: float and double nans meet as the register holds them") {
    // fld m32 widens the payload to the top bits, fstp m32 keeps the top 23
    CHECK(bits(dR(F(0x7fc00001u))) == 0x7ff8000020000000ull);
    CHECK(bits(fR(D(0xfff8000020000001ull))) == 0xffc00001u);
    CHECK(bits(num::widen(F(0xffc00000u))) == kInd);
    CHECK(bits(num::narrow(D(kPos))) == 0x7fc00000u);
    // a float's payload bit 0 is above a double's low bits: 0x7fc00001 widened beats 0x7ff8000000000001
    CHECK(bits(F(0x7fc00001u) + D(0xfff8000000000001ull)) == 0x7ff8000020000000ull);
    // fR op fR stays a float
    CHECK(bits(F(0xffc00000u) + F(0x7fc00000u)) == 0x7fc00000u);
    // a number keeps its value: the wrapper changes nans only
    CHECK((fR(1.5f) * 2).v == 3.0f);
    CHECK((dR(0.1) + 0.2).v == 0.1 + 0.2);
}

TEST_CASE("x87 nan: comparisons with a nan are unordered") {
    const dR q = D(kInd);
    CHECK_FALSE(q < 1.0);
    CHECK_FALSE(q >= 1.0);
    CHECK(q != q);
    CHECK(bloomoo::riwc::ode::x87::le(q, 1.0));  // c0|c3 set
    CHECK(bloomoo::riwc::sekai::fpu::c0(q, 1.0));
}

TEST_CASE("x87 nan: the x87 helpers of ode and sekai keep the rules") {
    namespace ox = bloomoo::riwc::ode::x87;
    namespace fpu = bloomoo::riwc::sekai::fpu;
    CHECK(n87::bits(ox::fsin(dR(vinf)).h) == kInd);
    CHECK(n87::bits(ox::fcos(D(kPos)).h) == kPos);
    CHECK(bits(ox::st(ox::fpatan(D(kInd), D(kPos)))) == kPos);
    CHECK(bits(ox::mul(ox::fsin(D(kInd)), 2.0)) == kInd);
    fpu::pc = fpu::Pc::p53;
    // sekai's fpu ops take the equal significands' positive one too (the plain build keeps its old pick)
    CHECK(bits(fpu::add(D(kInd), D(kPos))) == kPos);
    CHECK(bits(fpu::sub(D(kPos), D(kInd))) == kPos);
    CHECK(bits(fpu::mul(vzero, vinf)) == kInd);
    fpu::pc = fpu::Pc::p24;
    CHECK(bits(fpu::add(D(kInd), D(kPos))) == kPos);
    CHECK(bits(fpu::div(vzero, vzero)) == kInd);
    fpu::pc = fpu::Pc::p53;
}

TEST_CASE("x87 nan build: a body of zero mass steps to the indefinite (0x1000d0d0, 0x1000dd30)") {
    using namespace bloomoo::riwc::ode;
    // riwc's SAMOCHODZIK has four such wheels: invMass = 1 / 0 = inf, inf * 0 in the step
    S_world40* w = fn_1000db50();
    fn_1000dc40(w, 0.0, -10.0, 0.0);
    S_body250* b = fn_1000cab0(w);
    S_mass88 m;
    fn_10018b10(&m, 0.0, 1.0);
    fn_1000d0d0(b, &m);
    CHECK(std::isinf(b->invMass.v));
    fn_1000dd30(w, 0.02);
    CHECK(bits(b->lvel[1]) == kInd);
    CHECK(bits(b->pos[1]) == kInd);
    // fchs of it: the positive nan
    CHECK(bits(-b->pos[1]) == kPos);
    fn_1000dba0(w);
}
