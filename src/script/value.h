#pragma once
// script values, the payload of CMC_Integer / CMC_String / CMC_Bool / CMC_Double
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::objects {
class Object;
}

namespace bloomoo::script {

// type ids as returned by CMC_Object::getType
enum class VType : int { None = 0, Int = 1, Str = 2, Bool = 3, Dbl = 4 };

// a "[...]" argument not calculated yet (a CMC_Expression in the argument vector), see
// script::materialize in interp.h
struct LazyExpr;

// operator ids from CMC_Expression::resolveOp
enum Op { OpAdd = 1, OpSub = 2, OpMul = 3, OpDiv = 4, OpMod = 5 };

// control flow sentinels returned by @BREAK, @ONEBREAK, @CONTINUE
enum class Flow : int { None = 0, Break = -1, OneBreak = -2, Continue = -3 };

struct Value {
    VType type = VType::None;
    int i = 0;
    double d = 0.0;
    // the byte at CMC_Bool+0x50. a CMC_Integer::setValue on a BOOL leaves any value in it
    unsigned char b = 0;
    std::string s;
    // CXString+4 can be larger than the text (Left and Mid past the end pad): how much larger
    int padLen = 0;
    // CXString+8 where it is known, 0 is what CXString(char*) gives for that length
    int xcap = 0;
    objects::Object* obj = nullptr;  // set when the value names a non-variable object
    objects::Object* var = nullptr;  // the variable an argument named, for builtins that write it
    Flow flow = Flow::None;
    std::shared_ptr<const LazyExpr> lazy;  // set: calculated by materialize when read

    static Value ofInt(int v) { Value x; x.type = VType::Int; x.i = v; return x; }
    static Value ofStr(std::string v) { Value x; x.type = VType::Str; x.s = std::move(v); return x; }
    static Value ofBool(bool v) { Value x; x.type = VType::Bool; x.b = v; return x; }
    static Value ofDbl(double v) { Value x; x.type = VType::Dbl; x.d = v; return x; }
    static Value ofFlow(Flow f) { Value x; x.flow = f; return x; }

    bool isNull() const { return type == VType::None && flow == Flow::None && !lazy; }
    bool isFlow() const { return flow != Flow::None; }

    // CMC_*::convert(type)
    Value convert(VType t) const;
    std::string toStr() const { return convert(VType::Str).s; }
    int toInt() const { return convert(VType::Int).i; }
    double toDbl() const { return convert(VType::Dbl).d; }
    bool toBool() const { return convert(VType::Bool).b; }

    // CMC_*::equals / compare, dispatched on this->type
    bool equals(const Value& o) const;
    int compare(const Value& o) const;
    // CMC_*::calculate(other, op)
    Value calculate(const Value& o, int op) const;
};

// set by the interpreter: calculates a lazy argument (CMC_Expression::calculate)
extern Value (*lazyCalculate)(const LazyExpr&);

// a "[...]" value calculated once (calculate, getResult), anything else as it is
inline Value calculatedOnce(const Value& v) { return v.lazy && lazyCalculate ? lazyCalculate(*v.lazy) : v; }

class Args;

// one argument of a runner call as the runner reads it: get() is CMC_Runner::getParameter(args, i), convert(t) and
// the to* are the typed getters getParameterInteger / String / Bool / Double (getParameter, then the variable's
// convert(t)). every read is one getParameter: a "[...]" argument is calculated as often as the runner reads it, in
// the order it reads them, and never when it reads it not (see Args)
class Param {
public:
    Param(const Args& a, size_t i) : a_(&a), i_(i) {}
    Value get() const;
    operator Value() const { return get(); }
    Value convert(VType t) const;
    int toInt() const { return convert(VType::Int).i; }
    std::string toStr() const { return convert(VType::Str).s; }
    bool toBool() const { return convert(VType::Bool).b; }
    double toDbl() const { return convert(VType::Dbl).d; }

private:
    const Args* a_;
    size_t i_;
};

// the argument vector (CXVector) a runner gets. the slots are what the entry's argument loop left: a "[...]" one is
// the CMC_Expression itself (Value::lazy), calculated only by a read. per game (GameProfile::paramRead):
//   rikn 0x1007e540, rikwa 0x1007e9d0, riwc 0x10099290, ric 0x100913b0: getParameter takes the slot (no bounds test)
//     and, when its type is 0xc (CMC_Expression), calls calculate and hands back getResult: one calculation per
//     read, nothing kept (the next calculate flushes the result). the typed getters (rikn 0x1007e590 / 0x1007e5e0 /
//     0x1007e630 / 0x1007e680, rikwa 0x1007ea20 .. 0x1007eb10, riwc 0x100992d0 .. 0x10099390, ric 0x100913f0 ..
//     0x100914b0) are getParameter then convert(t), the converted copy freed to the pool when it is a new one
//   riu 0x10061c40: getParameter is the slot as it is, an expression uncalculated; the typed getters 0x10061c60 /
//     0x10061ca0 / 0x10061ce0 / 0x10061d20 convert it (an expression's convert 0x1004d230 calculates first) and put
//     a converted object that is not the slot's own into the slot (CXVector::setAt 0x100a6520, vt 0x30): later
//     reads of that slot, by this runner or a group's next member (0x100516d0 hands on the same vector), read it
//   risp 0x10038190: getParameter is the vector's elementAt (vt 0x50), uncalculated; the typed getters 0x100381b0 /
//     0x100381d0 / 0x100381f0 / 0x10038210 are getParameter then convert(t) (calculating an expression every
//     time), nothing kept
class Args {
public:
    Args() = default;
    Args(std::vector<Value> v) : v_(std::move(v)) {}
    Args(std::initializer_list<Value> l) : v_(l) {}

    size_t size() const { return v_.size(); }
    bool empty() const { return v_.empty(); }
    Param operator[](size_t i) const { return Param(*this, i); }
    Param back() const { return Param(*this, v_.size() - 1); }
    // CMC_Runner::getParameter
    Value get(size_t i) const;
    // the typed getters
    Value convert(size_t i, VType t) const;
    // the vector's element as it is, no getParameter: what a runner hands on, or reads through the slot itself
    const Value& slot(size_t i) const { return v_[i]; }
    std::vector<Value>& slots() { return v_; }
    const std::vector<Value>& slots() const { return v_; }

private:
    // riu's typed getters write the converted value back into the slot
    mutable std::vector<Value> v_;
};

inline Value Param::get() const { return a_->get(i_); }
inline Value Param::convert(VType t) const { return a_->convert(i_, t); }

// CMC_Variable::resolve: literal text to a temp value
Value resolveLiteral(const std::string& text);

}
