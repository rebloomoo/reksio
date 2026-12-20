// riu's CMC_Variable_Runner handlers that differ from every other game's (RiU-piklib71/PIKLIB71.dll, read with rea
// ghidra, decompile and instruction listing). run 0x1007aab0 calls one handler per id of prepareMthHashSet 0x10078f40;
// power, arcTan, arcTanEX, sind and cosd are riwc's and ric's bodies (variable_riwc_ric.cpp), abs, add, and, dec, div,
// inc, mod, mul, or, xor, maxa, mina, setDefault, resetINI and _switch rikn's (variable.cpp)
#include "crt/msvcrt_xp.h"
#include "engine/game_coll_riu.h"
#include "engine/runners_riwc_ric.h"
#include "objects/behaviour.h"
#include "objects/variable.h"

namespace bloomoo::engine {

using objects::Variable;
using script::Value;

static bool missingArgRiu(const script::Args& a, size_t n, const char* fn) {
    if (a.size() >= n) return false;
    if (objects::strictMode()) objects::strictCrash(fn);
    return true;
}

bool variableCallRiu(Variable& v, const std::string& m, script::Args& a, Value& out) {
    out = {};
    // set 0x10078690: getSize > 0, then the object's set (vt 0x60) with parameter 0, no null test (rikn, riwc and ric
    // skip a null one): CMC_Integer / String / Bool / Double::set read the parameter's type through null. strict stops,
    // the guard does what the others do. everything else is the shared set
    if (m == "SET") {
        if (a.empty() || !a.slot(0).isNull()) return false;
        if (objects::strictMode()) objects::strictCrash("CMC_Variable_Runner::set 0x10078690 (a null parameter to set)");
        return true;
    }
    // get 0x100786c0: returns param_1, the object itself, for every type and whatever the arguments: no STRING
    // substring (rikn, riwc and ric cut one out)
    if (m == "GET") {
        out = v.value();
        out.var = &v;
        return true;
    }
    // sub 0x100787a0: calculate(parameter 0, 2) (vt 0x80), set (vt 0x60), the result flushed; no STRING branch (rikn,
    // riwc and ric cut (index, count) out of a STRING): CMC_String::calculate 0x1006f180 gives a copy of the text for
    // ops 2 .. 5, so a STRING sets itself, unchanged. null result
    if (m == "SUB") {
        if (missingArgRiu(a, 1, "CMC_Variable_Runner::sub 0x100787a0")) return true;
        v.set(v.value().calculate(a[0], script::OpSub));
        return true;
    }
    // not 0x10078990: a new INTEGER of ~getValue (0x10069c40, the int at +0x40 whatever the type), CMC_Integer::setValue
    // on it and on the object; no STRING reverse (rikn, riwc and ric)
    if (m == "NOT") {
        const int r = ~v.readInt();
        v.writeInt(r);
        out = Value::ofInt(r);
        return true;
    }
    // sqrt 0x10078a90 (listing): a new INTEGER; getValue 0x10069c40 of the object, fild, the fsqrt instruction at the
    // precision in force, _ftol (msvcrt, thunk 0x100a7db0): an integer root, truncated, to the new one and the object
    // (CMC_Integer::setValue 0x10057290 whatever its type). arguments unread. riwc / ric take the double and keep it,
    // rikn _CIsqrt
    if (m == "SQRT") {
        const int r = bloomoo::riwc::crt::ftol(fsqrtRiwcRic((double)v.readInt()));
        v.writeInt(r);
        out = Value::ofInt(r);
        return true;
    }
    // clamp 0x10078ad0 (listing): no type test: a new INTEGER; lo = getParameterInteger(0), hi = (1) (vt 0x34); x the
    // object's getValue 0x10069c40; x < lo gives lo, else hi < x gives hi, else x; setValue on the new one and the
    // object. a DOUBLE is clamped as the int of its low dword (rikn, riwc and ric clamp a DOUBLE as a double)
    if (m == "CLAMP") {
        if (missingArgRiu(a, 2, "CMC_Variable_Runner::clamp 0x10078ad0")) return true;
        const int x = v.readInt(), lo = a[0].toInt(), hi = a[1].toInt();
        const int r = x < lo ? lo : (hi < x ? hi : x);
        v.writeInt(r);
        out = Value::ofInt(r);
        return true;
    }
    // length 0x10078b50 (listing): riwc's INTEGER / DOUBLE body (y * y to a float, x * x, fadd, fsqrt, a new DOUBLE and
    // the object) with no type test: a STRING or BOOL is written as a double too (rikn, riwc and ric give a STRING its
    // length, null for the rest)
    if (m == "LENGTH") {
        lengthRiwcRic(v, a, out, "CMC_Variable_Runner::length 0x10078b50");
        return true;
    }
    return false;
}

}
