#pragma once
// script interpreter: CMC_Behaviour_Entry parsing and execution, CMC_Expression,
// CMC_Condition and the '@' builtins of the dummy runner
#include "objects/object.h"
#include "script/value.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::objects {
class Object;
class Container;
class Behaviour;
}

namespace bloomoo::script {

struct Ctx {
    objects::Container* cont = nullptr;   // container the running code belongs to
    objects::Behaviour* beh = nullptr;    // running behaviour, owner of @INT temps
    objects::Object* self = nullptr;      // object that raised the signal
    const std::vector<std::string>* params = nullptr;  // $1..$9
    // set just before the call of an entry nothing runs after, see Behaviour::run (read once)
    bool tail = false;
    // the source is a CMC_Expression (calculate 0x10059c60 runs its operands with itself)
    bool exprSource = false;
};

struct Entry;
struct Expression;

// one argument of an entry, CMC_Behaviour_Entry +0x98 (value) / +0x9c (sub entry)
struct Arg {
    enum Kind { Node, Expr, InlineBeh, Ref } kind = Node;
    std::string text;
    std::shared_ptr<Entry> node;  // Node: the sub entry
    std::string behName;          // InlineBeh: temp_N
    std::shared_ptr<Expression> expr;  // Expr: the CMC_Expression made at parse
    objects::ObjRef ref;          // Ref: the variable found when the line was parsed
    Value refValue;               // Ref without one: the copy of resolve made then
};

struct Entry {
    // Expression: "[...]" without '$' (+0xa4 holds a CMC_Expression), This: "THIS..." (+0xa1)
    enum Kind { Empty, Builtin, Deref, Call, Literal, Expression, This } kind = Empty;
    std::string text;      // +0x48, the line as given (spaces already removed)
    std::string target;    // +0x5c object name, deref spec or builtin name
    std::string method;    // +0x74
    std::string literal;   // +0xa8 string value of Literal entries, inner text of Expression ones
    bool dynTarget = false;  // +0xbc, '$' in the object name
    bool hasParens = false;
    bool allStatic = true;   // +0xa2, no argument needs evaluating per run
    std::vector<Arg> args;
    // what the ctor bound: +0x3c the container (the param's getScene), +0x58 the param (the
    // behaviour the line belongs to), +0x6c / +0x70 a call target with its runner, +0xa4 the
    // object a literal names, +0xb8 the holder of a *NAME target or the *[...] expression
    objects::Container* cont = nullptr;
    objects::ObjRef contRef;  // the same, to see whether it still lives when the line goes
    objects::Behaviour* owner = nullptr;
    objects::ObjRef bound;
    bool runnerBound = false;
    objects::ObjRef holder;
    std::shared_ptr<script::Expression> expr;
    // +0x84, the method id: -1, or resolveMethod of the runner the ctor bound (an '@' line: the
    // dummy runner's; a bound call target: its type's)
    int methodId = -1;
    // +0xbd, 1 from the ctor: whether the line's temp_N behaviours go with it
    bool releaseTemps = true;

    // the dll's export-only accessors of CMC_Behaviour_Entry, each a field read or write:
    // getMethod N 0x100114b0 / W 0x10011650 (+0x84), getParameters N 0x100114c0 / W 0x10011660
    // (+0x9c, the argument entries' vector: args, whose node is each one's entry), isReference N
    // 0x100114d0 / W 0x10011670 (the byte +0xa0, 1 only for a '*' line), getLine N 0x100114e0 / W
    // 0x10011680 (a copy of +0x48), releaseTempBeh N 0x10011510 / W 0x100116b0 (+0xbd = the byte),
    // getObject N 0x100437b0 / W 0x10043c00 (+0x6c: the behaviour itself on an '@' line, the bound
    // call target as it was when the line was parsed, freed or not, else 0), initDebugger N 0x10042650
    // / W 0x10042aa0 and doneDebugger N 0x10042660 / W 0x10042ab0 (empty), getDebuggerIfc N
    // 0x10043b50 / W 0x10043fa0 (the static CMC_Behaviour_Entry::debugger, N 0x102480f8 / W
    // 0x102460f8: 0 in the image and read by nothing else, written by nothing: always null).
    // unreachable in RiKN/RiKwA: each body's only reference is its stub, whose only one is the
    // export table
    int getMethod() const { return methodId; }
    const std::vector<Arg>& getParameters() const { return args; }
    bool isReference() const { return kind == Deref; }
    std::string getLine() const { return text; }
    void releaseTempBeh(bool v) { releaseTemps = v; }
    objects::Object* getObject() const;
    void initDebugger() {}
    void doneDebugger() {}
    static void* getDebuggerIfc() { return nullptr; }
};

// CMC_Expression (ctor 0x1005a420, init 0x10059ff0): the operands of the inner text, each a
// CMC_Behaviour_Entry made once with the expression's own "temp" behaviour as its param
struct Expression {
    objects::Container* cont = nullptr;          // +0x3c
    std::unique_ptr<objects::Behaviour> temp;    // +0x78
    std::vector<Entry> operands;                 // the even slots of +0x54
    std::vector<int> ops;                        // the odd slots, resolveOp
    ~Expression();
};
std::shared_ptr<Expression> makeExpression(const std::string& inner, objects::Container* cont);
// CMC_Expression::calculate 0x10059c60, then getResult
Value calculate(const Expression& x);

// CMC_Behaviour_Entry::getCodeLines: strips spaces, splits on ';' at paren depth 0,
// a trailing statement without ';' is dropped
std::vector<std::string> splitCode(const std::string& code);
// CMC_Behaviour_Entry::fillParams
std::string fillParams(const std::string& s, const std::vector<std::string>* params);

// parses one statement for the behaviour owner in cont; names are looked up (bound) here,
// inline "{...}" arguments become behaviours in cont
Entry parseEntry(const std::string& line, objects::Container* cont, objects::Behaviour* owner = nullptr);
// ~CMC_Behaviour_Entry 0x10043360 for a line that goes: with deleteTemps (+0xbd) its temp_N
// behaviours leave the container and are deleted; sub entries always do
void dropEntry(Entry& e, bool deleteTemps);
// runs a statement; a Flow value means break/onebreak/continue
// tail: the running behaviour has nothing left to do after this entry
Value runEntry(const Entry& e, Ctx& ctx, bool tail = false);
// parse + run of loose text (used for $-filled arguments)
Value runText(const std::string& line, Ctx& ctx);

// CMC_Expression made from the inner text of [...] and calculated at once
Value evalExpression(const std::string& inner, Ctx& ctx);

// a "[...]" argument as the entry's argument loop leaves it: the CMC_Expression made at parse
// time, calculated by the runner's getParameter* each time it reads it (script::Args; CMC_Expression::convert
// 0x10001f37 -> calculate 0x100034d6). a runner that only passes its arguments on (GROUP to
// its members, SCENE / APPLICATION RUN to the named object) leaves them to whoever reads them
struct LazyExpr {
    std::shared_ptr<Expression> expr;
    // riu's CMC_Expression (interp_riu.cpp): its calculate, in place of expr's
    std::function<Value()> riu;
};
// CMC_Behaviour::resolveParameter
Value resolveParameter(const std::string& s, Ctx& ctx);

// CMC_Condition::valid variants
int conditionOpCode(const std::string& op);
bool conditionValid(const std::string& a, int op, const std::string& b, Ctx& ctx);
bool conditionValid(const std::string& a, const std::string& op, const std::string& b, Ctx& ctx);
bool conditionValid(const std::string& expr, Ctx& ctx);

// calls a named builtin ("IF", "LOOP", ...) with evaluated args
Value runBuiltin(const std::string& name, script::Args& args, Ctx& ctx);

// counter for temp_ / xtemp_ behaviour names (DAT_102480f4)
int nextTempId();
// tests: runs one after the other start the names from the same number
void resetTempIds();
// the counter itself, for a save state (engine/state)
int tempIds();
void setTempIds(int n);

}
