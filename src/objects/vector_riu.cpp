// riu's VECTOR runner (RiU-piklib71/PIKLIB71.dll, read with rea ghidra, decompile and instruction listing): run
// 0x1007c1c0 calls one handler per id of the method table 0x1007c340 (ADD 1, GET 2, GETSIZE 3, VMUL 4, SMUL 5, MUL 6,
// LEN 7, NORMALIZE 8, REFLECT 9, EXPAND 10, SET 0xb, ASSIGN 0xc; no SUB, no NEG), the rest CMC_Runner::run. the old
// model: a vector argument is a name, getParameterString (runner vt 0x38) of it given to CMC_Scene::getObject
// 0x100644c0, the object read as a CMC_Vector (+0x38 the count, +0x3c the doubles) with no null or type test. the
// doubles' work is the same as the later dlls' (vector.cpp: assign, add, dot, mul, len, normalize, reflect, expand)
#include "engine/game_coll_riu.h"
#include "engine/runners_riwc_ric.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "objects/vector.h"
#include "objects/x87_math.h"
#include "script/interp.h"

namespace bloomoo::engine {

using objects::Vector;
using script::Value;

bool vectorCallRiu(Vector& vec, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    out = {};
    // getParameter* (vt 0x30 / 0x34 / 0x38) of a missing argument reads past the argument vector
    auto has = [&](size_t i, const char* fn) {
        if (i < a.size()) return true;
        if (objects::strictMode()) objects::strictCrash(fn);
        return false;
    };
    // CMC_Scene::getObject(getParameterString(args, i)) of the scene run was given, read as a vector unchecked
    auto byName = [&](size_t i, const char* fn) -> Vector* {
        if (!has(i, fn)) return nullptr;
        objects::Container* sc = ctx.cont ? ctx.cont : vec.container();
        objects::Object* o = sc ? sc->getObject(a[i].toStr()) : nullptr;
        Vector* v = o && o->type() == objects::TVector ? static_cast<Vector*>(o) : nullptr;
        if (!v && objects::strictMode()) objects::strictCrash(fn);
        return v;
    };
    if (m == "ADD") {
        // 0x1007bdd0: every argument by name, add 0x1007bbf0 (equal counts: v[i] = o[i] + v[i]); 0
        for (size_t i = 0; i < a.size(); i++)
            if (Vector* o = byName(i, "CMC_Vector_Runner::add 0x1007bdd0 (getObject of the name: no vector)")) vec.add(*o);
        return true;
    }
    if (m == "GET") {
        // 0x1007be30: getParameterInteger 0's value (+0x40), a pooled CMC_Double (0x1007b220) set to v[it]
        // (setValue 0x10048c90: its onChange, nobody's), no bounds test
        if (!has(0, "CMC_Vector_Runner::get 0x1007be30 (getParameterInteger 0)")) return true;
        const int i = a[0].toInt();
        if (i < 0 || i >= (int)vec.v.size()) {
            if (objects::strictMode()) objects::strictCrash("CMC_Vector_Runner::get 0x1007be30 (an index outside the doubles)");
            out = Value::ofDbl(0.0);
            return true;
        }
        out = Value::ofDbl(vec.v[(size_t)i]);
        return true;
    }
    if (m == "GETSIZE") {
        // 0x1007be80: getParameterInteger 0 (the INTEGER itself, else a converted copy) gets the count by
        // CMC_Integer::setValue 0x10057290, which calls onChange(false) (vt 0x84); that integer is returned
        if (!has(0, "CMC_Vector_Runner::getSize 0x1007be80 (getParameterInteger 0)")) return true;
        const int n = (int)vec.v.size();
        const Value p0 = a[0].convert(script::VType::Int);
        if (p0.var && p0.type == script::VType::Int) {
            auto* iv = static_cast<objects::Variable*>(p0.var);
            iv->writeInt(n);
            iv->onChange(false);
        }
        out = Value::ofInt(n);
        return true;
    }
    if (m == "VMUL") {
        // 0x1007bf00: both names looked up (getObject 0, 1), then 0x10011360, an empty body; 0
        if (has(0, "CMC_Vector_Runner::vmul 0x1007bf00 (getParameterString 0)") && ctx.cont) ctx.cont->getObject(a[0].toStr());
        if (has(1, "CMC_Vector_Runner::vmul 0x1007bf00 (getParameterString 1)") && ctx.cont) ctx.cont->getObject(a[1].toStr());
        return true;
    }
    if (m == "SMUL") {
        // 0x1007beb0: a pooled CMC_Double of dot 0x1007bc30 with the vector named by argument 0
        Vector* o = byName(0, "CMC_Vector_Runner::smul 0x1007beb0 (getObject of the name: no vector)");
        out = Value::ofDbl(o ? vec.dot(*o) : 0.0);
        return true;
    }
    if (m == "MUL") {
        // 0x1007bf70: mul 0x1007bc60 by getParameterDouble 0 (v[i] = d * v[i]); 0
        if (!has(0, "CMC_Vector_Runner::mul 0x1007bf70 (getParameterDouble 0)")) return true;
        vec.mul(a[0].toDbl());
        return true;
    }
    if (m == "LEN") {
        // 0x1007bfa0: a pooled CMC_Double of 0x1007bc90: the squares summed in one x87 register, FSQRT inline
        double acc = 0.0;
        for (double x : vec.v) acc = objects::x87::fadd(acc, objects::x87::fmul(x, x));
        out = Value::ofDbl(fsqrtRiwcRic(acc));
        return true;
    }
    if (m == "NORMALIZE") {
        // 0x1007bfd0: 0x1007bcc0, the length (0x1007bc90) then v[i] / it
        double acc = 0.0;
        for (double x : vec.v) acc = objects::x87::fadd(acc, objects::x87::fmul(x, x));
        const double l = fsqrtRiwcRic(acc);
        for (double& x : vec.v) x = objects::x87::fdiv(x, l);
        return true;
    }
    if (m == "REFLECT") {
        // 0x1007bfe0: the vectors named by arguments 0 and 1, 0x1007bcf0 (d = dot(n), out[i] = (d + d) * n[i] - v[i]
        // for i below out's count)
        Vector* n = byName(0, "CMC_Vector_Runner::reflect 0x1007bfe0 (getObject of name 0: no vector)");
        Vector* o = byName(1, "CMC_Vector_Runner::reflect 0x1007bfe0 (getObject of name 1: no vector)");
        if (n && o) vec.reflect(*n, *o);
        return true;
    }
    if (m == "EXPAND") {
        // 0x1007c050: 0x1007bd40 with getParameterInteger 0's value: a new block (operator new(n * 8)), the first
        // n - count zeroed, the old doubles after them, the old block deleted
        if (!has(0, "CMC_Vector_Runner::expand 0x1007c050 (getParameterInteger 0)")) return true;
        vec.expand(a[0].toInt());
        return true;
    }
    if (m == "SET") {
        // 0x1007c080: a count other than 1: v[getParameterInteger 0] = getParameterDouble 1, no bounds test. one
        // argument: the object named by it, assign 0x1007bb90 (the first min(counts) doubles); none of that name:
        // every double = getParameterDouble 0
        if (a.size() != 1) {
            if (!has(0, "CMC_Vector_Runner::set 0x1007c080 (getParameterInteger 0)") ||
                !has(1, "CMC_Vector_Runner::set 0x1007c080 (getParameterDouble 1)"))
                return true;
            const int i = a[0].toInt();
            const double d = a[1].toDbl();
            if (i < 0 || i >= (int)vec.v.size()) {
                if (objects::strictMode()) objects::strictCrash("CMC_Vector_Runner::set 0x1007c080 (an index outside the doubles)");
                return true;
            }
            vec.v[(size_t)i] = d;
            return true;
        }
        objects::Container* sc = ctx.cont ? ctx.cont : vec.container();
        objects::Object* o = sc ? sc->getObject(a[0].toStr()) : nullptr;
        if (!o) {
            const double d = a[0].toDbl();
            for (double& x : vec.v) x = d;
            return true;
        }
        if (o->type() != objects::TVector) {
            if (objects::strictMode()) objects::strictCrash("CMC_Vector_Runner::set 0x1007c080 (assign from an object that is no VECTOR)");
            return true;
        }
        vec.assign(*static_cast<Vector*>(o));
        return true;
    }
    if (m == "ASSIGN") {
        // 0x1007c150: v[i] = getParameterDouble i for every argument, no bounds test
        for (size_t i = 0; i < a.size(); i++) {
            if (i >= vec.v.size()) {
                if (objects::strictMode()) objects::strictCrash("CMC_Vector_Runner::assign 0x1007c150 (more arguments than doubles)");
                break;
            }
            vec.v[i] = a[i].toDbl();
        }
        return true;
    }
    // SUB, NEG and the rest: CMC_Runner::run
    return false;
}

}
