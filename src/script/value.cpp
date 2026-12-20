#include "script/value.h"
#include "engine/game.h"
#include "objects/x87_math.h"

#include "engine/game.h"
#include "objects/behaviour.h"
#include "script/xstring.h"

#include <climits>

namespace bloomoo::script {

Value (*lazyCalculate)(const LazyExpr&) = nullptr;

Value Args::get(size_t i) const {
    const Value& v = v_[i];
    // riu and risp: the slot as it is
    if (engine::game().paramRead != 0) return v;
    // the other four: an expression is calculated now, one level (calculate, getResult)
    if (v.lazy && lazyCalculate) return lazyCalculate(*v.lazy);
    return v;
}

Value Args::convert(size_t i, VType t) const {
    const int model = engine::game().paramRead;
    if (model == 0) return get(i).convert(t);
    Value& v = v_[i];
    Value r = v.convert(t);
    // riu: convert hands back the variable itself when its type is t; anything else is a new object, which goes
    // into the slot. a slot that is no variable (an object, null) keeps what it is
    if (model == 1 && (v.lazy || (!v.obj && v.type != VType::None && v.type != t))) v = r;
    return r;
}

// CMC_Integer::convert 0x10004fc0, CMC_String 0x100012e4, CMC_Bool 0x1000543e, CMC_Double 0x100027b1
Value Value::convert(VType t) const {
    // a lazy "[...]" read without materialize: calculated now, as convert 0x10001f37 does on
    // every read
    if (lazy && lazyCalculate) return lazyCalculate(*lazy).convert(t);
    switch (type) {
    case VType::Int:
        switch (t) {
        case VType::Int: return *this;
        case VType::Str: return ofStr(intToString(i));
        case VType::Bool: return ofBool(i != 0);
        case VType::Dbl: return ofDbl((double)i);
        default: return {};
        }
    case VType::Str:
        switch (t) {
        case VType::Int: return ofInt(toNumber(s));
        case VType::Str: return *this;
        case VType::Bool: return ofBool(upper(s) == "TRUE");
        case VType::Dbl: return ofDbl(toDouble(s));
        default: return {};
        }
    case VType::Bool:
        switch (t) {
        // CMC_Bool::convert 0x10045d00 and CXString::toString(bool) 0x100fe450 test the byte against 1
        case VType::Int: return ofInt(b == 1 ? 1 : 0);
        case VType::Str:
            if (engine::game().boolStringsLower) return ofStr(b == 1 ? "true" : "false");
            return ofStr(b == 1 ? "TRUE" : "FALSE");
        case VType::Bool: return *this;
        case VType::Dbl: return ofDbl(b == 1 ? 1.0 : 0.0);
        default: return {};
        }
    case VType::Dbl:
        switch (t) {
        case VType::Int:
            if (auto f = engine::game().doubleToInt) return ofInt(f(d));
            return ofInt(roundHalfAway(d));
        case VType::Str: return ofStr(doubleToString(d));
        // rikn 0x10052db0 / rikwa 0x10053230: FCOMP with 0.0, TEST AH,0x44, JP: a NaN gives TRUE. riwc 0x100674c0, ric
        // 0x100622e0, riu 0x10048970, risp 0x1002f820: TEST AH,0x40 (C3, equal or unordered) gives FALSE, NaN included
        case VType::Bool:
            if (engine::game().doubleC3Only) return ofBool(d != 0.0 && d == d);
            return ofBool(d != 0.0);
        case VType::Dbl: return *this;
        default: return {};
        }
    default:
        // null and object references degrade to empty / zero
        if (t == VType::Str) return ofStr(s);
        if (t == VType::Int) return ofInt(toNumber(s));
        if (t == VType::Bool) return ofBool(upper(s) == "TRUE");
        if (t == VType::Dbl) return ofDbl(toDouble(s));
        return {};
    }
}

// equals: int 0x10002630, string 0x10003166 (ignore case), bool 0x10003508, double 0x10004a11
bool Value::equals(const Value& o) const {
    switch (type) {
    case VType::Int: return o.convert(VType::Int).i == i;
    case VType::Str: return equalsIgnoreCase(s, o.convert(VType::Str).s);
    case VType::Bool: return o.convert(VType::Bool).b == b;
    case VType::Dbl: return o.convert(VType::Dbl).d == d;
    default: return false;
    }
}

// compare: int 0x10005a83, string 0x10002f13, bool 0x10006a69, double 0x10002545
int Value::compare(const Value& o) const {
    switch (type) {
    case VType::Int: {
        int v = o.convert(VType::Int).i;
        if (i == v) return 0;
        return i < v ? -1 : 1;
    }
    case VType::Str: return compareBytes(s, o.convert(VType::Str).s);
    case VType::Bool: {
        // 0x10046370: the bytes compared, then this byte against 1
        unsigned char v = o.convert(VType::Bool).b;
        if (v == b) return 0;
        return b == 1 ? 1 : -1;
    }
    case VType::Dbl: {
        double v = o.convert(VType::Dbl).d;
        // 0x100536e2: equal is 0. 0x10053701: other below this, or unordered, is 1
        if (d == v) return 0;
        return v < d || v != v || d != d ? 1 : -1;
    }
    default: return -1;
    }
}

// calculate: int 0x10006956, string 0x10004dea, bool 0x10004fed, double 0x10002108
Value Value::calculate(const Value& o, int op) const {
    switch (type) {
    case VType::Int: {
        int r = o.convert(VType::Int).i;
        // idiv faults on zero and on INT_MIN / -1; keep the game running instead
        if ((op == OpDiv || op == OpMod) && (r == 0 || (r == -1 && i == INT_MIN)) && objects::strictMode())
            objects::strictCrash("CMC_Integer::calculate 0x100684e0 (idiv fault)");
        switch (op) {
        case OpAdd: return ofInt((int)((unsigned)r + (unsigned)i));
        case OpSub: return ofInt((int)((unsigned)i - (unsigned)r));
        case OpMul: return ofInt((int)((unsigned)r * (unsigned)i));
        case OpDiv: return ofInt(r == 0 ? 0 : (r == -1 ? (int)(0u - (unsigned)i) : i / r));
        case OpMod: return ofInt(r == 0 || r == -1 ? 0 : i % r);
        default: return ofInt(0);
        }
    }
    case VType::Str:
        if (op == OpAdd) {
            // the sum goes into a pooled CMC_String: its capacity is not followed
            XStr x = xConcat(xOf(*this), xOf(o.convert(VType::Str)));
            Value r = ofStr(x.text);
            r.padLen = x.len - (int)x.text.size();
            return r;
        }
        if (op > 1 && op < 6) {
            Value r = ofStr(s);
            r.padLen = padLen;
            return r;
        }
        return ofStr("");
    case VType::Bool: {
        bool r = o.convert(VType::Bool).b != 0;
        switch (op) {
        case OpAdd: return ofBool(b && r);
        case OpMul: return ofBool(b || r);
        case OpSub:
        case OpDiv:
        case OpMod: {
            // 0x10045e80: the byte as it is
            Value x = ofBool(false);
            x.b = b;
            return x;
        }
        default: return ofBool(false);
        }
    }
    case VType::Dbl: {
        double r = o.convert(VType::Dbl).d;
        switch (op) {
        // CMC_Double::calculate 0x10002117: an fadd, fsub, fmul or fdiv at whatever precision control is in force, so
        // 24 bits under a newton step: ANNRAKIETA's ONSIGNAL^TRANSFORM reaches [DKIERUNEKX @ DKIERUNEKY] and DALFA^ADD
        case OpAdd: return ofDbl(objects::x87::fadd(r, d));
        case OpSub: return ofDbl(objects::x87::fsub(d, r));
        case OpMul: return ofDbl(objects::x87::fmul(r, d));
        case OpDiv: return ofDbl(objects::x87::fdiv(d, r));
        case OpMod: {
            // both through _ftol, then idiv: this % other
            int a = engine::game().crt->ftol(d), bb = engine::game().crt->ftol(r);
            if ((bb == 0 || (bb == -1 && a == INT_MIN)) && objects::strictMode())
                objects::strictCrash("CMC_Double::calculate 0x10052f70 (idiv fault)");
            return ofDbl(bb == 0 || bb == -1 ? 0.0 : (double)(a % bb));
        }
        default: return ofDbl(0.0);
        }
    }
    default: return {};
    }
}

// CMC_Variable::resolve 0x10003364 (body 0x10099c20): empty -> "", a number (isNumber) an
// integer or with a '.' a double, TRUE/FALSE (exact case) a bool, a leading '"' is cut and then a
// trailing one, anything else the text as a string
Value resolveLiteral(const std::string& text) {
    if (text.empty()) return Value::ofStr("");
    if (text[0] != '"') {
        const auto own = engine::game().literalIsNumber;
        if (own ? own(text) : isNumberLiteral(text)) {
            if (text.find('.') == std::string::npos) return Value::ofInt(toNumber(text));
            return Value::ofDbl(toDouble(text));
        }
        if (text == "TRUE" || text == "FALSE") return Value::ofBool(text == "TRUE");
        return Value::ofStr(text);
    }
    std::string t = fromIndex(text, 1);
    if (!t.empty() && t.back() == '"') t.pop_back();
    return Value::ofStr(t);
}

}
