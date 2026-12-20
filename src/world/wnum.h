#pragma once
// World.dll's float maths: the fadd, fsub and fmul of objects/x87_math.h on its floats and doubles, and the moves
// between float and double. in a world of the x87 nan build (sekai/num.h, strict mode: sekaiX87()) a nan comes out by
// objects/x87_nan.h's rules (of equal significands the positive one; a float widened or narrowed bit exactly, on wasm
// too), as Sekai's do there; the default mode runs the old code. World.dll has no fchs and no negation at all (rea,
// all 742 procedures of RiWC-Patched/World.dll: 39 fsub, 3 fsubr, 6 fadd, 4 fmul, 2 fabs), and no rule depends on
// operand order, so the forms are the helpers'. World's objects are shared with the engine, so these pick the rule
// when they run (a branch per call, World does a handful per script call) instead of a second build of World
#include "objects/x87_math.h"
#include "objects/x87_nan.h"
#include "sekai/num.h"

#include <type_traits>

namespace bloomoo::riwc::world::wn {

namespace n87 = objects::nan87;

// a float or double as the double the x87 loads
template <class A>
inline double d(A a) {
    if constexpr (std::is_same_v<A, float>) {
        if (sekaiX87()) return n87::widen(a);
    }
    return (double)a;
}
// fstp dword
inline float f(double v) { return sekaiX87() ? n87::narrow(v) : (float)v; }

#define BLOOMOO_WN_OP(name)                                                     \
    template <class A, class B>                                                 \
    inline double name(A a, B b) {                                             \
        const double r = objects::x87::name(d(a), d(b));                        \
        if (r != r && sekaiX87()) return n87::binary<double>(a, b);             \
        return r;                                                               \
    }
BLOOMOO_WN_OP(fadd)
BLOOMOO_WN_OP(fsub)
BLOOMOO_WN_OP(fmul)
#undef BLOOMOO_WN_OP

}  // namespace bloomoo::riwc::world::wn
