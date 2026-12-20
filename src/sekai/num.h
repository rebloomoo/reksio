#pragma once
// the number types of the physics (src/ode, src/opcode, src/sekai: Sekai.dll's code) and the two builds of it.
// every file there is compiled twice: plainly, where dR is double and fR is float (the default mode: today's
// maths, the host's nans), and with BLOOMOO_X87NAN, where dR and fR wrap a double and a float and every
// operation gives the x87's nan (objects/x87_nan.h) whatever the host makes of it. that build sits in the inline
// namespace x87nan of each namespace (BLOOMOO_NUM_BEGIN / END), so both link into one program; which of the two
// a world runs in is chosen when it is made (sekaiX87(), world/sekai_link.cpp), by strict mode.
// a wrapped number has the layout of its float type. the host operation runs as before and only a nan result is
// turned into the x87's, from the operands' bits: wasm (whose nan bits are unspecified) gives the same.
// conversions between float and double go through x87nan::widen / narrow for the same reason
#include <cmath>
#include <cstdint>
#include <type_traits>

#include "engine/x87nan.h"
#include "objects/x87_nan.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

#ifdef BLOOMOO_X87NAN
#define BLOOMOO_NUM_BEGIN inline namespace x87nan {
#define BLOOMOO_NUM_END }
#else
#define BLOOMOO_NUM_BEGIN
#define BLOOMOO_NUM_END
#endif

namespace bloomoo::riwc {

// the world that is being made, and every call into it, takes the x87 nan build (set from strict mode when
// Sekai.dll loads and when a world is made: world/sekai_link.cpp)
bool& sekaiX87();
// the plain build's sekai::variant() is ric's build (the x87 nan build's variant() follows it)
bool sekaiVariantRic();

BLOOMOO_NUM_BEGIN

#ifndef BLOOMOO_X87NAN

using dR = double;
using fR = float;
namespace num {
using std::copysign;
using std::fabs;
using std::floor;
using std::frexp;
using std::isfinite;
using std::ldexp;
using std::sqrt;
// a float as the double the x87 loads, a double stored as a float: plain casts
inline double widen(float f) { return (double)f; }
inline float narrow(double d) { return (float)d; }
template <class A>
constexpr A raw(A a) {
    return a;
}
// an array of them read as plain numbers (the debug overlay)
template <class T>
const T* rawPtr(const T* p) {
    return p;
}
// a value where it becomes visible (a trace line, a hash): the host's fresh nan as the x87's (engine/x87nan.h)
inline double shown(double d) { return engine::x87Nan(d); }
inline float shown(float f) { return engine::x87Nan(f); }
}  // namespace num

#else

template <class T>
struct Num;
template <class T>
struct IsNum : std::false_type {};
template <class T>
struct IsNum<Num<T>> : std::true_type {};

namespace num {
template <class T>
inline constexpr bool isNum = IsNum<std::remove_cvref_t<T>>::value;
template <class A>
constexpr auto raw(A a) {
    if constexpr (isNum<A>)
        return a.v;
    else
        return a;
}
template <class A>
using Raw = decltype(raw(std::declval<A>()));
template <class A, class B>
concept Operands = (isNum<A> || isNum<B>) && std::is_arithmetic_v<Raw<A>> && std::is_arithmetic_v<Raw<B>>;
// a value of one float type as the other: a nan exactly as the x87 has it
template <class To, class From>
inline To conv(From f) {
    if constexpr (std::is_same_v<To, From>)
        return f;
    else if constexpr (std::is_same_v<To, double> && std::is_same_v<From, float>)
        return objects::nan87::widen(f);
    else if constexpr (std::is_same_v<To, float> && std::is_same_v<From, double>)
        return objects::nan87::narrow(f);
    else
        return (To)f;
}
}  // namespace num

template <class T>
struct Num {
    using Other = std::conditional_t<std::is_same_v<T, double>, float, double>;
    T v;
    Num() = default;
    constexpr Num(T x) : v(x) {}
    Num(Other o) : v(num::conv<T>(o)) {}
    Num(Num<Other> o) : v(num::conv<T>(o.v)) {}
    template <class I>
        requires(std::is_integral_v<I>)
    constexpr Num(I i) : v((T)i) {}
    explicit operator T() const { return v; }
    explicit operator Other() const { return num::conv<Other>(v); }
    template <class I>
        requires(std::is_integral_v<I> && !std::is_same_v<I, bool>)
    explicit operator I() const {
        return (I)v;
    }
    explicit operator bool() const { return v != 0; }
    // fchs: the sign bit flipped, a nan's too (on every host)
    Num operator-() const { return Num(-v); }
    Num operator+() const { return *this; }
    template <class B>
    Num& operator+=(B b);
    template <class B>
    Num& operator-=(B b);
    template <class B>
    Num& operator*=(B b);
    template <class B>
    Num& operator/=(B b);
};
static_assert(sizeof(Num<double>) == 8 && alignof(Num<double>) == alignof(double) && std::is_trivially_copyable_v<Num<double>>);
static_assert(sizeof(Num<float>) == 4 && std::is_standard_layout_v<Num<float>>);

using dR = Num<double>;
using fR = Num<float>;

#define BLOOMOO_NUM_OP(op)                                                                   \
    template <class A, class B>                                                              \
        requires num::Operands<A, B>                                                         \
    inline auto operator op(A a, B b) {                                                      \
        const auto x = num::raw(a);                                                          \
        const auto y = num::raw(b);                                                          \
        auto r = x op y;                                                                     \
        using R = decltype(r);                                                               \
        if (__builtin_expect(r != r, 0)) r = objects::nan87::binary<R>(x, y);              \
        return Num<R>(r);                                                                      \
    }                                                                                        \
    template <class T>                                                                       \
    template <class B>                                                                       \
    inline Num<T>& Num<T>::operator op##=(B b) {                                                 \
        *this = Num<T>(*this op b);                                                            \
        return *this;                                                                        \
    }
BLOOMOO_NUM_OP(+)
BLOOMOO_NUM_OP(-)
BLOOMOO_NUM_OP(*)
BLOOMOO_NUM_OP(/)
#undef BLOOMOO_NUM_OP

#define BLOOMOO_NUM_CMP(op)                                  \
    template <class A, class B>                              \
        requires num::Operands<A, B>                         \
    inline bool operator op(A a, B b) {                      \
        return num::raw(a) op num::raw(b);                   \
    }
BLOOMOO_NUM_CMP(==)
BLOOMOO_NUM_CMP(!=)
BLOOMOO_NUM_CMP(<)
BLOOMOO_NUM_CMP(<=)
BLOOMOO_NUM_CMP(>)
BLOOMOO_NUM_CMP(>=)
#undef BLOOMOO_NUM_CMP

namespace num {
using std::copysign;
using std::fabs;
using std::floor;
using std::frexp;
using std::isfinite;
using std::ldexp;
using std::sqrt;
// fsqrt: a nan quieted, a negative the indefinite
template <class T>
inline Num<T> sqrt(Num<T> a) {
    T r = std::sqrt(a.v);
    if (__builtin_expect(r != r, 0)) r = objects::nan87::unary<T>(a.v);
    return Num<T>(r);
}
// fabs: the sign bit cleared, a nan's too
template <class T>
inline Num<T> fabs(Num<T> a) {
    return Num<T>(std::fabs(a.v));
}
template <class T>
inline bool isfinite(Num<T> a) {
    return std::isfinite(a.v);
}
template <class T>
inline Num<T> floor(Num<T> a) {
    T r = std::floor(a.v);
    if (__builtin_expect(r != r, 0)) r = objects::nan87::unary<T>(a.v);
    return Num<T>(r);
}
// the sign bit of b on a, a nan's too
template <class T, class B>
inline Num<T> copysign(Num<T> a, B b) {
    return Num<T>(std::copysign(a.v, (T)raw(b)));
}
template <class T>
inline Num<T> ldexp(Num<T> a, int e) {
    return Num<T>(std::ldexp(a.v, e));
}
template <class T>
inline Num<T> frexp(Num<T> a, int* e) {
    return Num<T>(std::frexp(a.v, e));
}
inline double widen(float f) { return objects::nan87::widen(f); }
inline float narrow(double d) { return objects::nan87::narrow(d); }
inline dR widen(fR f) { return dR(objects::nan87::widen(f.v)); }
// an array of them read as plain numbers (the debug overlay): the layout is the float type's
inline const double* rawPtr(const dR* p) { return reinterpret_cast<const double*>(p); }
inline const float* rawPtr(const fR* p) { return reinterpret_cast<const float*>(p); }
// the nans are the x87's already
inline dR shown(dR d) { return d; }
inline fR shown(fR f) { return f; }
inline fR narrow(dR d) { return fR(objects::nan87::narrow(d.v)); }
}  // namespace num

#endif

BLOOMOO_NUM_END

}  // namespace bloomoo::riwc
