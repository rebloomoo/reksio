// the CMC_Variable_Runner handlers riwc's and ric's dlls share and rikn / rikwa's do not (RiWC-Patched/BlooMooDLL.dll,
// read with rea ghidra, decompile and instruction listing; the addresses below are riwc's). ric's PIKLIB8.dll has the
// same bodies (power 0x100af230, sqrt 0x100af2a0, sgn 0x100af2f0, arcTan 0x100af670, sind 0x100af7a0, cosd
// 0x100af800, arcTanEX 0x100af6d0, clamp 0x100af3e0, get 0x100ae930, length 0x100af520, upper 0x100af9a0; its run
// 0x100b2bf0 inlines them). the rikn / rikwa ones are in variable.cpp
#include "engine/game.h"
#include "engine/runners_riwc_ric.h"
#include "objects/behaviour.h"
#include "crt/msvcrt_xp.h"
#include "objects/msvcr80_atan.h"
#include "objects/msvcr80_sincos.h"
#include "objects/variable.h"
#include "objects/x87_math.h"

#include <cmath>

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::engine {

using objects::Variable;
using script::Value;
using script::VType;
namespace x87 = objects::x87;

// the x87's fsin / fcos on a register, 64 bits out. the instruction alone, no crt around it: from 2^63 up it
// sets c2 and leaves the operand as it was, an infinity gives the indefinite, a nan comes back quiet
x87::DD fsinFcos(double x, bool cos) {
    uint64_t b;
    __builtin_memcpy(&b, &x, 8);
    if ((b >> 52 & 0x7ff) == 0x7ff) {
        const uint64_t q = (b & 0x000fffffffffffffull) ? (b | 0x0008000000000000ull) : 0xfff8000000000000ull;
        double r;
        __builtin_memcpy(&r, &q, 8);
        return {r, 0.0};
    }
    if (std::fabs(x) >= 0x1p63) return {x, 0.0};
    x87::DD s, c;
    objects::msvcr80::x87SinCos(x, s, c);
    return cos ? c : s;
}

// fsqrt at the precision in force: a step's 24 bits (a sqrt rounded to 53 first then to 24 is the same as
// to 24 at once, 53 >= 2 * 24 + 2), else the double
double fsqrtRiwcRic(double v) {
    const double r = std::sqrt(v);
    if (x87::inStep && r == r) return x87::round24({r, 0.0});
    if (r != r && v == v) {
        // a negative operand: the indefinite
        const uint64_t q = 0xfff8000000000000ull;
        double d;
        __builtin_memcpy(&d, &q, 8);
        return d;
    }
    return r;
}

// the fpatan instruction (st1 = y, st0 = x), 64 bits whatever the precision control: _CIatan2's own cases
// (msvcr80_atan.h's atan2Entry, which ends in the same fpatan) are the instruction's, except two infinities,
// which _CIatan2 makes the indefinite and fpatan +-pi/4 (x = +inf) or +-3pi/4 (x = -inf)
static x87::DD fpatanInsn(double y, double x) {
    if (std::isinf(y) && std::isinf(x)) {
        const x87::DD q = x87::round64(x < 0 ? x87::DD{2.356194490192345, 9.184850993605148e-17}
                                              : x87::DD{0.7853981633974483, 3.061616997868383e-17});
        return y < 0 ? x87::neg(q) : q;
    }
    return objects::msvcr80::atan2Entry(y, x);
}

static bool missingArg(const script::Args& a, size_t n, const char* fn) {
    if (a.size() >= n) return false;
    if (objects::strictMode()) objects::strictCrash(fn);
    return true;
}

// xp's _ftol 0x10100f1a on the 64 bit register a crt call left: truncation toward zero. a DD whose high part is
// a whole number goes one step toward zero when the low part pulls it there
static int32_t ftolRegister(x87::DD v) {
    double t = std::trunc(v.h);
    if (t == v.h && v.l != 0.0 && v.h == v.h) {
        if (v.h > 0.0 && v.l < 0.0) t -= 1.0;
        else if (v.h < 0.0 && v.l > 0.0) t += 1.0;
    }
    return bloomoo::riwc::crt::ftol(t);
}

bool variableCallRiwcRic(Variable& v, const std::string& m, script::Args& a, Value& out) {
    auto argD = [&](size_t i) { return i < a.size() ? a[i].toDbl() : 0.0; };
    auto argI = [&](size_t i) { return i < a.size() ? a[i].toInt() : 0; };
    // the four handlers below are unreachable in riwc: no ^POWER(, ^SQRT(, ^SGN( or ^ARCTAN( in its scripts
    //, and no reached function names them
    // power 0x100b79a0: no type test. a new INTEGER; getParameter(0) as an integer (vt 0x3c); the object's
    // CMC_Integer::getValue 0x1006bc10 fild / fstp to a double, fld again, the argument fild, xp's _CIpow
    // 0x10101074 (st1 the object, st0 the argument) and xp's _ftol 0x10100f1a; CMC_Integer::setValue 0x1007db20
    // on the new one and on the object, whatever its type. rikn / rikwa's (variable.cpp) work INTEGER by squaring
    // and DOUBLE through float pow, null for the rest
    if (m == "POWER") {
        if (missingArg(a, 1, "CMC_Variable_Runner::power 0x100b79a0")) {
            out = {};
            return true;
        }
        const double x = (double)v.readInt(), y = (double)argI(0);
        const int r = ftolRegister(engine::game().crt->ciPow(x, y, x87::nowMxcsr(), x87::nowCw()));
        v.writeInt(r);
        out = Value::ofInt(r);
        return true;
    }
    // sqrt 0x100b7a10: CMC_Double::getValue 0x10067840 of the object, the fsqrt instruction at the precision in
    // force (no _CIsqrt), fstp to a double, setValue on a new DOUBLE and on the object; arguments unread
    if (m == "SQRT") {
        const double r = fsqrtRiwcRic(v.readDbl());
        v.writeDbl(r);
        out = Value::ofDbl(r);
        return true;
    }
    // sgn 0x100b7a60: the object's CMC_Double::getValue through xp's _ftol (truncation), 1 above 0, else
    // (r >= 0) - 1: 0 or -1. a new INTEGER only, the object kept. rikn / rikwa compare the double as a float, so
    // 0.5 is 1 there and 0 here
    if (m == "SGN") {
        const int i = bloomoo::riwc::crt::ftol(v.readDbl());
        out = Value::ofInt(i > 0 ? 1 : (i >= 0 ? 1 : 0) - 1);
        return true;
    }
    // arcTan 0x100b7de0: getParameter(0) as a double (vt 0x38), fld1, fpatan (atan2(arg, 1.0), no crt), fmul by
    // the double 57.29577950560105 [0x10118698] at the precision in force, fstp to a double, setValue on a new
    // DOUBLE and on the object. rikn / rikwa take _CIatan, fmul 180 and fdiv 3.141592654
    if (m == "ARCTAN") {
        if (missingArg(a, 1, "CMC_Variable_Runner::arcTan 0x100b7de0")) {
            out = {};
            return true;
        }
        const x87::DD t = fpatanInsn(argD(0), 1.0);
        const double k = 57.29577950560105;  // 0x404ca5dc1a53b118
        x87::DD p;
        if (t.h == 0.0 || t.h != t.h) p = {t.h * k, 0.0};
        else p = x87::atPrecision(x87::mul(t, {k, 0.0}), x87::nowCw());
        const double r = p.h + p.l;
        v.writeDbl(r);
        out = Value::ofDbl(r);
        return true;
    }
    // upper 0x100b8110: a STRING (getType 2) gets vt 0xdc, CMC_String::upper 0x100ac510, which upper cases the
    // text and raises no change (rikn's calls vt 0xc4(1) after); null either way
    if (m == "UPPER") {
        if (v.vtype() == VType::Str) v.upperNoSignal();
        out = {};
        return true;
    }
    // sind 0x100b7f10 / cosd 0x100b7f70: getParameter(0) as a double, fmul by the float 0.017453292
    // [0x101186a8] at the precision in force, then fsin / fcos and fstp to a double. no float rounding
    // and no crt, unlike rikn / rikwa's sind / cosd. the result goes to a new double and to the object
    if (m == "SINUS" || m == "COSINUS") {
        const bool cos = m == "COSINUS";
        if (missingArg(a, 1, cos ? "CMC_Variable_Runner::cosd 0x100b7f70" : "CMC_Variable_Runner::sind 0x100b7f10")) {
            out = {};
            return true;
        }
        const double rad = x87::fmul(argD(0), (double)0.017453292f);
        const double r = objects::msvcr80::fstDouble(fsinFcos(rad, cos));
        v.writeDbl(r);
        out = Value::ofDbl(r);
        return true;
    }
    // arcTanEX 0x100b7e40: getValue of arguments 0 and 1, fld / fxch / fpatan (atan2(arg 0, arg 1), no crt), fmul
    // by the double 57.29577950560105 [0x10118698] (180 / 3.141592654 rounded once) at the precision in force, fst to
    // a double and the register compared with 0.0: below it the double gets fadd 360.0. with exactly three
    // arguments, getValue(2) fadd that double, _ftol (the xp import, 0x10100f1a) and idiv 360, fild into the double.
    // the double goes to a new double and to the object. rikn / rikwa take _CIatan2, fmul 180 and fdiv 3.141592654,
    // each rounded, and msvcr80's _ftol2
    if (m == "ARCTANEX") {
        if (missingArg(a, 2, "CMC_Variable_Runner::arcTanEX 0x100b7e40")) {
            out = {};
            return true;
        }
        // getParameterDouble 0, then 1 (riwc 0x100b7e5d / 0x100b7e69, ric 0x100af6ed / 0x100af6f9)
        const double ay = argD(0);
        const double ax = argD(1);
        const x87::DD t = fpatanInsn(ay, ax);
        const double k = 57.29577950560105;  // 0x404ca5dc1a53b118
        x87::DD p;
        // a zero or a nan through the double-double sums would lose its sign or bits; the fmul keeps them
        if (t.h == 0.0 || t.h != t.h) p = {t.h * k, 0.0};
        else p = x87::atPrecision(x87::mul(t, {k, 0.0}), x87::nowCw());
        double r = p.h + p.l;
        if (p.h < 0.0) r = x87::fadd(r, 360.0);
        if (a.size() == 3) r = (double)(bloomoo::riwc::crt::ftol(x87::fadd(argD(2), r)) % 360);
        v.writeDbl(r);
        out = Value::ofDbl(r);
        return true;
    }
    // clamp 0x100b7b50, the DOUBLE path: v the object's value, lo getParameter(0), hi (1). fld lo, fcomp v, test ah
    // 0x41 / jnz (0x100b7c1e): lo above v (ordered) gives lo; else fld hi, fcomp v, test ah 1 / jz (0x100b7c3d): hi
    // below v or the compare unordered (a nan) gives hi, else v. rikn / rikwa (N 1009b576..1009b58a) test 0x41 there
    // and keep v for a nan. the result goes to a new double and to the object. the INTEGER path is the shared one
    if (m == "CLAMP" && v.vtype() == VType::Dbl) {
        if (missingArg(a, 2, "CMC_Variable_Runner::clamp 0x100b7b50")) {
            out = {};
            return true;
        }
        const double x = v.readDbl(), lo = argD(0), hi = argD(1);
        double r;
        if (lo > x) r = lo;
        else if (hi < x || hi != hi || x != x) r = hi;
        else r = x;
        v.writeDbl(r);
        out = Value::ofDbl(r);
        return true;
    }
    // get 0x100b7080: only a STRING (getType 2) with a parameter vector of at least one argument is worked on
    // (0x100b70a9), the same as rikn / rikwa's (variable.cpp). anything else returns param_1, the variable object
    // itself (0x100b7295), not a copy: the value with the variable kept as the argument's object
    if (m == "GET") {
        if (v.vtype() == VType::Str && !a.empty()) return false;
        out = v.value();
        out.var = &v;
        return true;
    }
    // length 0x100b7c90: an INTEGER or DOUBLE takes y = getParameter(1), x = getParameter(0), fmul y * y
    // fstp to a float, fmul x * x (double), fadd that float, fsqrt, fstp to a double, written to a new
    // double and to the object. a STRING's length and the other types' null are rikn's (variable.cpp)
    if (m == "LENGTH" && (v.vtype() == VType::Dbl || v.vtype() == VType::Int)) {
        lengthRiwcRic(v, a, out, "CMC_Variable_Runner::length 0x100b7c90");
        return true;
    }
    return false;
}

void lengthRiwcRic(Variable& v, script::Args& a, Value& out, const char* fn) {
    if (missingArg(a, 2, fn)) {
        out = {};
        return;
    }
    const double x = a[0].toDbl(), y = a[1].toDbl();
    const float yy = (float)x87::fmul(y, y);
    const double s = x87::fadd(x87::fmul(x, x), (double)yy);
    const double r = fsqrtRiwcRic(s);
    v.writeDbl(r);
    out = Value::ofDbl(r);
}

}
