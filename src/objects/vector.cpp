#include "objects/vector.h"

#include "engine/game.h"

#include "objects/archive.h"
#include "objects/msvcr80_atan.h"
#include "objects/structure.h"
#include "objects/variable.h"
#include "objects/x87_math.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <optional>

namespace bloomoo::objects {

// operator new[](count * 8) with the overflow test: a count of 0x20000000 or more (a negative one
// too) asks for 0xffffffff bytes and throws
static bool newDoublesFails(int n, const char* fn) {
    if ((uint32_t)n < 0x20000000u) return false;
    if (strictMode()) strictCrash(fn);
    return true;
}

Vector::Vector(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "temp", TVector) {
    if (!e) return;
    const bool hasList = e->has("VALUE");
    const std::vector<std::string> list = e->getList("VALUE");
    const int n = e->getInt("SIZE");
    if (!newDoublesFails(n, "CMC_Vector::CMC_Vector 0x1009f440 (new double[SIZE] fails)")) {
        v.assign((size_t)n, 0.0);
        for (int i = 0; i < n; i++) {
            if (!hasList) continue;
            if (i >= (int)list.size()) {
                // the list's item past its count is read as a CXString
                if (strictMode()) strictCrash("CMC_Vector::CMC_Vector 0x1009f440 (VALUE has fewer items than SIZE)");
                break;
            }
            v[(size_t)i] = script::toDouble(list[(size_t)i]);
        }
    }
    initHandlers(c, e);
}

Vector::Vector(Container* c, const Vector& src) : Object(c, "clone", TVector) { v = src.v; }

std::unique_ptr<Object> Vector::cloneObject() { return std::make_unique<Vector>(container_, *this); }

CxBuf Vector::toStringBuf() const {
    if (v.empty()) {
        // v[0] of an empty block is a heap read
        if (strictMode()) strictCrash("CMC_Vector::toString 0x1009f750 (v[0] of an empty vector)");
        return cxOfText("");
    }
    // riu 0x1007ba60: toString(v[0]), then "," and toString of each next one; nothing put before them
    const bool small = v[0] < 1.0 && !engine::game().vectorToStringPlain;
    std::string s = small ? "0." : "";
    s += script::doubleToString(v[0]);
    for (size_t i = 1; i < v.size(); i++) {
        s += ",";
        if (small) s += "0.";
        s += script::doubleToString(v[i]);
    }
    // the joins are of fresh texts with no padding, so both games' operator+= give the same
    return cxOfText(s);
}

void Vector::archive(XArchive& ar) {
    serializeBase(ar);
    if (ar.storing) {
        ar.putInt((int32_t)v.size());
        for (double d : v) ar.putDouble(d);
        return;
    }
    int32_t n = (int32_t)v.size();
    ar.getInt(n);
    if (newDoublesFails(n, "CMC_Vector::serialize 0x1009fd00 (new double[count] fails)")) {
        v.clear();
        return;
    }
    // the new block's doubles are read in over the heap's bytes: a short read keeps 0 here
    v.assign((size_t)n, 0.0);
    for (double& d : v) ar.getDouble(d);
}

void Vector::assign(const Vector& o) {
    const size_t n = std::min(v.size(), o.v.size());
    for (size_t i = 0; i < n; i++) v[i] = o.v[i];
}

void Vector::add(const Vector& o) {
    if (v.size() != o.v.size()) return;
    for (size_t i = 0; i < v.size(); i++) v[i] = x87::fadd(o.v[i], v[i]);
}

void Vector::sub(const Vector& o) {
    if (v.size() != o.v.size()) return;
    for (size_t i = 0; i < v.size(); i++) v[i] = x87::fsub(v[i], o.v[i]);
}

void Vector::neg() {
    for (double& d : v) d = -d;
}

double Vector::dot(const Vector& o) const {
    double acc = 0.0;
    if (v.size() != o.v.size()) return acc;
    for (size_t i = 0; i < v.size(); i++) acc = x87::fadd(acc, x87::fmul(v[i], o.v[i]));
    return acc;
}

void Vector::mul(double d) {
    for (double& x : v) x = x87::fmul(d, x);
}

double Vector::len() const {
    double acc = 0.0;
    for (double x : v) acc = x87::fadd(acc, x87::fmul(x, x));
    // ric's 0x100b46e0 (and normalize 0x100b4710, which has it inline): the fsqrt instruction at the precision in
    // force, where rikn / rikwa jump to _CIsqrt
    if (engine::game().vectorFsqrt) return engine::game().vectorFsqrt(acc);
    return msvcr80::sqrtEntry(acc, x87::nowCw());
}

void Vector::normalize() {
    const double l = len();
    for (double& x : v) x = x87::fdiv(x, l);
}

void Vector::reflect(const Vector& n, Vector& out) const {
    const double d = dot(n);
    const double d2 = x87::fadd(d, d);
    // the out vector's count drives the loop: n's and this one's are read past their ends
    if ((n.v.size() < out.v.size() || v.size() < out.v.size()) && strictMode())
        strictCrash("CMC_Vector::reflect 0x1009fc00 (a vector shorter than the out vector)");
    for (size_t i = 0; i < out.v.size() && i < n.v.size() && i < v.size(); i++)
        out.v[i] = x87::fsub(x87::fmul(n.v[i], d2), v[i]);
}

void Vector::expand(int n) {
    if (newDoublesFails(n, "CMC_Vector::expand 0x1009fc50 (new double[n] fails)")) return;
    const int count = (int)v.size();
    const int shift = n - count;
    if (shift < 0) {
        // the old doubles are copied to before the new block
        if (strictMode()) strictCrash("CMC_Vector::expand 0x1009fc50 (n below the count writes before the block)");
        std::vector<double> r((size_t)n, 0.0);
        for (int i = 0; i < count; i++)
            if (i + shift >= 0) r[(size_t)(i + shift)] = v[(size_t)i];
        v = std::move(r);
        return;
    }
    std::vector<double> r((size_t)n, 0.0);
    for (int i = 0; i < count; i++) r[(size_t)(i + shift)] = v[(size_t)i];
    v = std::move(r);
}

// CMC_Vector_Runner::run N 0x100a0220 / W 0x100a09e0: ADD 1, GET 2, GETSIZE 3, VMUL 4, SMUL 5,
// MUL 6, LEN 7, NORMALIZE 8, REFLECT 9, EXPAND 10, SET 0xb, ASSIGN 0xc, SUB 0xd, NEG 0xe (the names
// N 0x100a0410 / W 0x100a0bd0), the rest CMC_Runner::run. each method takes (object, container,
// args) with the runner in ECX
Value Vector::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    // riu's runner (vectorCallRiu, vector_riu.cpp) through GameProfile::runnerOverrideColl
    if (auto own = engine::game().runnerOverrideColl) {
        if (Value r; own(*this, ctx, m, a, r)) return r;
    }
    // getParameter* (runner vt 0x38 / 0x3c): a missing argument reads past the vector, a
    // non-variable one is converted through vt 0xbc past its vtable
    // one getParameter of argument i (the typed getter's convert is the caller's)
    auto param = [&](size_t i, const char* fn) -> std::optional<Value> {
        if (i >= a.size()) {
            if (strictMode()) strictCrash(fn);
            return std::nullopt;
        }
        Value v = a[i];
        if (v.obj) {
            if (strictMode()) strictCrash(fn);
            return std::nullopt;
        }
        return v;
    };
    auto pInt = [&](size_t i, const char* fn) {
        const std::optional<Value> p = param(i, fn);
        return p ? p->toInt() : 0;
    };
    auto pDbl = [&](size_t i, const char* fn) {
        const std::optional<Value> p = param(i, fn);
        return p ? p->toDbl() : 0.0;
    };
    // the argument as it is (args +0x14 [i]) read as a CMC_Vector
    auto pVec = [&](size_t i, const char* fn) -> Vector* {
        const Value v = i < a.size() ? a.slot(i) : Value{};
        Vector* o = v.obj && v.obj->type() == TVector ? static_cast<Vector*>(v.obj) : nullptr;
        if (!o && strictMode()) strictCrash(fn);
        return o;
    };
    if (m == "ADD" || m == "SUB") {
        // N 0x1009fe50 / 0x1009fe90: each argument, add / sub; returns null
        const bool add = m == "ADD";
        for (size_t i = 0; i < a.size(); i++) {
            Vector* o = pVec(i, add ? "CMC_Vector_Runner::add 0x1009fe50 (an argument that is no VECTOR)"
                                    : "CMC_Vector_Runner::sub 0x1009fe90 (an argument that is no VECTOR)");
            if (!o) continue;
            if (add) this->add(*o);
            else sub(*o);
        }
        return {};
    }
    if (m == "GET") {
        // N 0x1009fef0: getParameterInteger 0, a pooled double of v[it], no bounds check
        int i = pInt(0, "CMC_Vector_Runner::get 0x1009fef0 (getParameterInteger 0)");
        if (i < 0 || i >= (int)v.size()) {
            if (strictMode()) strictCrash("CMC_Vector_Runner::get 0x1009fef0 (an index outside the doubles)");
            return Value::ofDbl(0.0);
        }
        return Value::ofDbl(v[(size_t)i]);
    }
    if (m == "GETSIZE") {
        // N 0x1009ff40: getParameterInteger 0 (the INTEGER itself, else a converted copy) takes the
        // count by CMC_Integer::setValue (no signal) and is returned
        const std::optional<Value> p = param(0, "CMC_Vector_Runner::getSize 0x1009ff40 (getParameterInteger 0)");
        if (p && p->var && p->type == VType::Int) static_cast<Variable*>(p->var)->writeInt((int)v.size());
        return Value::ofInt((int)v.size());
    }
    if (m == "VMUL") {
        // N 0x1009ffb0: args[0], args[1] passed to N 0x1009faf0, an empty body; returns null
        if (a.size() < 2 && strictMode()) strictCrash("CMC_Vector_Runner::vmul 0x1009ffb0 (args[0], args[1] read)");
        return {};
    }
    if (m == "SMUL") {
        // N 0x1009ff70: a pooled double of dot(args[0])
        Vector* o = pVec(0, "CMC_Vector_Runner::smul 0x1009ff70 (an argument that is no VECTOR)");
        return Value::ofDbl(o ? dot(*o) : 0.0);
    }
    if (m == "MUL") {
        // N 0x1009ffe0: mul(getParameterDouble 0); returns null
        mul(pDbl(0, "CMC_Vector_Runner::mul 0x1009ffe0 (getParameterDouble 0)"));
        return {};
    }
    // N 0x100a0020: a pooled double of len
    if (m == "LEN") return Value::ofDbl(len());
    if (m == "NORMALIZE") {
        normalize();
        return {};
    }
    if (m == "REFLECT") {
        // N 0x100a0070: reflect(args[0], args[1]); returns null
        Vector* n = pVec(0, "CMC_Vector_Runner::reflect 0x100a0070 (args[0] is no VECTOR)");
        Vector* out = pVec(1, "CMC_Vector_Runner::reflect 0x100a0070 (args[1] is no VECTOR)");
        if (n && out) reflect(*n, *out);
        return {};
    }
    if (m == "EXPAND") {
        // N 0x100a00a0: expand(getParameterInteger 0)
        expand(pInt(0, "CMC_Vector_Runner::expand 0x100a00a0 (getParameterInteger 0)"));
        return {};
    }
    if (m == "SET") {
        // N 0x100a00d0: a count other than 1: v[getParameterInteger 0] = getParameterDouble 1, no
        // bounds check. one argument: a null one fills every double with getParameterDouble 0
        // (resolveParameters keeps no null), else assign(args[0])
        if (a.size() != 1) {
            int i = pInt(0, "CMC_Vector_Runner::set 0x100a00d0 (getParameterInteger 0)");
            double d = pDbl(1, "CMC_Vector_Runner::set 0x100a00d0 (getParameterDouble 1)");
            if (i < 0 || i >= (int)v.size()) {
                if (strictMode()) strictCrash("CMC_Vector_Runner::set 0x100a00d0 (an index outside the doubles)");
                return {};
            }
            v[(size_t)i] = d;
            return {};
        }
        // the slot itself is tested (args +0x14 [0] == 0), no getParameter
        if (a.slot(0).isNull()) {
            double d = pDbl(0, "CMC_Vector_Runner::set 0x100a00d0 (getParameterDouble 0)");
            for (double& x : v) x = d;
            return {};
        }
        if (Vector* o = pVec(0, "CMC_Vector_Runner::set 0x100a00d0 (assign from an argument that is no VECTOR)")) assign(*o);
        return {};
    }
    if (m == "ASSIGN") {
        // N 0x100a01a0: v[i] = getParameterDouble i for every argument, no bounds check
        for (size_t i = 0; i < a.size(); i++) {
            double d = pDbl(i, "CMC_Vector_Runner::assign 0x100a01a0 (getParameterDouble)");
            if (i >= v.size()) {
                if (strictMode()) strictCrash("CMC_Vector_Runner::assign 0x100a01a0 (more arguments than doubles)");
                break;
            }
            v[i] = d;
        }
        return {};
    }
    if (m == "NEG") {
        neg();
        return {};
    }
    return Object::call(ctx, m, a);
}

double Vector::get(int i) const {
    if (i < 0 || i >= (int)v.size()) {
        if (strictMode()) strictCrash("CMC_Vector::get 0x1009fdf0 (an index outside the doubles)");
        return 0.0;
    }
    return v[(size_t)i];
}

void Vector::set(int i, double d) {
    if (i < 0 || i >= (int)v.size()) {
        if (strictMode()) strictCrash("CMC_Vector::set 0x1009fe00 (an index outside the doubles)");
        return;
    }
    v[(size_t)i] = d;
}

}
