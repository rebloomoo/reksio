#pragma once
#include "sekai/num.h"
#include "crt/msvcrt_xp.h"
// the opcode / ice part of riwc's sekai.dll (0x10021330..0x1003c240), ported from the rea ghidra decompiles and
// listings of RiWC-Patched/Sekai.dll. names are the addresses; a class is named after its vtable.
//
// layout: every struct keeps the binary's fields in the binary's order, with the offset in a comment. a pointer
// is 4 bytes in the dll, so the offsets hold where pointers are 4 bytes (the web build); there static_asserts
// check them. on a 64 bit host the pointer fields are wider and what follows them moves.
//
// floats: the dll is a debug-like build (/Od): every statement stores its result to memory, and inside one
// statement the x87 keeps the intermediates at its precision control, which sekai never sets (no fldcw in the
// dll). X below is one x87 register value; a statement with more than one operation goes through it, in the
// order of the listing. a single operation on two floats stored to a float is the same at 24 and at 53 bits,
// so those stay plain float.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

#if UINTPTR_MAX == 0xffffffffu
#define OPCODE_PTR32 1
#else
#define OPCODE_PTR32 0
#endif

// the precision control the host thread has when sekai runs: 53 bits is what msvcrt's startup sets (0x27f);
// 24 if something in the host (a direct3d device) set it. 64 bits is not modelled
enum class Pc { p24, p53 };
inline Pc pc = Pc::p53;

// one x87 register value. every operation rounds to the precision control; at 24 bits the operands are
// already 24 bit values, so double's 53 bits round them as the x87 would
struct X {
    dR v = 0;
    X() = default;
    X(dR d) : v(d) {}
    static X r(dR d) { return X(pc == Pc::p24 ? (dR)(fR)d : d); }
    fR f() const { return (fR)v; }  // fstp dword
};
inline X operator+(X a, X b) { return X::r(a.v + b.v); }
inline X operator-(X a, X b) { return X::r(a.v - b.v); }
inline X operator*(X a, X b) { return X::r(a.v * b.v); }
inline X operator/(X a, X b) { return X::r(a.v / b.v); }
inline X operator-(X a) { return X(-a.v); }
inline bool operator<(X a, X b) { return a.v < b.v; }
inline bool operator<=(X a, X b) { return a.v <= b.v; }
inline bool operator>(X a, X b) { return a.v > b.v; }
inline bool operator>=(X a, X b) { return a.v >= b.v; }
inline bool operator==(X a, X b) { return a.v == b.v; }
// fild of an unsigned widened to a qword, fild of an int: exact
inline X fild(uint32_t u) { return X((dR)u); }
inline X fildi(int32_t i) { return X((dR)i); }

// msvcrt _ftol (thunk 0x1003c58a): truncation toward zero to 64 bits, the low dword kept; out of range and
// nan give the integer indefinite 0x8000000000000000, whose low dword is 0
// (windows xp msvcrt's, crt/msvcrt_xp.h)
inline uint32_t ftol(X x) { return (uint32_t)crt::ftol(num::raw(x.v)); }

// operator new 0x1003c440 / delete 0x1003c340: null on failure, the callers check
inline void* opNew(size_t n) { return ::operator new(n, std::nothrow); }
inline void opDelete(void* p) { ::operator delete(p); }

// the compiler's new[] for a class with a dtor: a count dword before the elements (+ -4 in the dll, here one
// alignment unit so the elements stay aligned), each element built by the `vector constructor iterator'
// 0x10002a30 and destroyed by the destructor iterator 0x1001a730
template <class T>
constexpr size_t vecHead() {
    return alignof(T) > 4 ? alignof(T) : 4;
}
template <class T, class Ctor>
T* vecNew(uint32_t n, Ctor ctor) {
    uint8_t* p = (uint8_t*)opNew(n * sizeof(T) + vecHead<T>());
    if (!p) return nullptr;
    *(uint32_t*)(p + vecHead<T>() - 4) = n;
    T* a = (T*)(p + vecHead<T>());
    for (uint32_t i = 0; i < n; i++) ctor(&a[i]);
    return a;
}
template <class T>
uint32_t vecCount(T* a) {
    return *(uint32_t*)((uint8_t*)a - 4);
}
template <class T, class Dtor>
void vecDelete(T* a, Dtor dtor) {
    for (uint32_t i = vecCount(a); i-- > 0;) dtor(&a[i]);
    opDelete((uint8_t*)a - vecHead<T>());
}

// the empty helpers the debug build calls everywhere: 0x100214a0 returns 0 (the loops' "skip" test),
// 0x10023630 is an empty dtor (Point and friends), 0x10023420 the empty Point ctor
inline uint8_t fn_100214a0() { return 0; }
inline void fn_10023630() {}

struct Point {  // 0xc
    fR x, y, z;
};
// 0x10023420 the Point ctor: empty, returns this (Ghidra's library name "_Bxty" for it is a false match)
inline Point* fn_10023420(Point* p) { return p; }

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
