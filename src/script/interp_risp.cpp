// risp's line interpreter (PIKLib61.dll, read with rea ghidra on the p6 server: decompiles and the listings of runLine,
// resolveObject, resolveParameter(s), CMC_Behaviour::run, CMC_Runner::run, CMC_Expression). see interp_risp.h
#include "script/interp_risp.h"

#include <cstdio>
#include <memory>

#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/object.h"
#include "script/interp_riu_risp.h"
#include "script/xstring.h"

namespace bloomoo::script {

using objects::Behaviour;
using objects::Container;
using objects::Object;

namespace {

// CXString::AllTrim(' ') 0x10054220
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && s[a] == ' ') a++;
    while (b > a && s[b - 1] == ' ') b--;
    return s.substr(a, b - a);
}

// what a parameter that names an object hands the runner: the variable itself, or the object
Value objectArg(Object* o) {
    if (!o) return {};
    Value v = o->value();
    if (o->isVariable()) v.var = o;
    else v.obj = o;
    return v;
}

// a CMC_Variable the runner reads with getParameterString (vt 0x38 of the runner: getParameter, then the variable's
// convert(2) vt 0x58): a non variable is called through another class's slot
std::string parameterString(const Value& v, const char* where) {
    if (v.obj || v.isNull()) {
        if (objects::strictMode()) objects::strictCrash(where);
        return {};
    }
    return calculatedOnce(v).toStr();
}

}

bool equalsIgnoreCaseRisp(const std::string& a, const std::string& b) { return upper(a) == upper(b); }

// ---- lines --------------------------------------------------------------------------------------------------

void runLinesRisp(Behaviour& b, Object* self, const std::vector<std::string>& lines,
                  const std::vector<std::string>* params) {
    Container* scene = b.container();
    // the line array is +0x70 or the one fillParams made for this run (the same "$%d" replace as riu's, one pass
    // per parameter in order); its count is read again each round. every line's answer goes to CMC_Object::flush
    // (false), which deletes a "temp" or "conv" variable: the port's values need no delete
    std::vector<std::string> filled;
    const std::vector<std::string>* src = &lines;
    if (params) {
        filled.reserve(lines.size());
        for (auto& l : lines) filled.push_back(fillParamsRiu(l, *params));
        src = &filled;
    }
    for (size_t i = 0; i < src->size(); i++) runLineRisp(scene, self, (*src)[i]);
}

// ---- one line -----------------------------------------------------------------------------------------------

Value runLineRisp(Container* scene, Object* self, const std::string& lineIn) {
    if (objects::dllTraceOn()) objects::dllTrace("lin", lineIn);
    // Find('('), Left / Right of it: no '(' is Left(-1), a strncpy of ~4GB
    size_t p = lineIn.find('(');
    if (p == std::string::npos) {
        if (objects::strictMode()) objects::strictCrash("CMC_Behaviour::runLine 0x1002ac90 (no '(': Left(-1))");
        return {};
    }
    std::string head = trim(lineIn.substr(0, p));
    std::string args = trim(lineIn.substr(p));
    // operator[](0) == '(' then Right(1); operator[](len - 1) == ')' then Left(len - 1); AllTrim
    if (!args.empty() && args[0] == '(') args = args.substr(1);
    if (!args.empty() && args.back() == ')') args.pop_back();
    args = trim(args);
    std::string method;
    Object* o = resolveObjectRisp(scene, self, head, method);
    // no object: nothing, and the arguments are not resolved either (a nested call in them does not run)
    if (!o) return {};
    std::vector<Value> params;
    resolveParametersRisp(scene, args, params);
    // getRunner (+0x44) null: no call
    if (!hasRunnerRisp(o->type()) && !o->ownRunner()) return {};
    Ctx ctx;
    ctx.cont = scene;
    ctx.self = self;
    // runner->run(method, params) (vt 0x20); then every parameter flushed (false) and the vector deleted
    Args pa(std::move(params));
    return runMethodRisp(*o, ctx, method, pa);
}

Object* resolveObjectRisp(Container* scene, Object* self, const std::string& s, std::string& method) {
    // FindLast('^'); the head is Left of it (the whole text when there is none); CStringTokenizer(head, "^") and
    // its nextToken (vt 0x24, no hasMoreTokens first): "this" (equalsIgnoreCase) is the line's object, else
    // getObject. the method is Right(FindLast + 1): the whole text when there is no '^'
    size_t k = s.rfind('^');
    std::string head = k == std::string::npos ? s : s.substr(0, k);
    std::string token;
    for (char c : head) {
        if (c == '^') {
            if (!token.empty()) break;
            continue;
        }
        token += c;
    }
    Object* o = equalsIgnoreCaseRisp(token, "this") ? self : sceneGetObjectRisp(scene, token);
    method = k == std::string::npos ? s : s.substr(k + 1);
    return o;
}

Value resolveParameterRisp(Container* scene, std::string s) {
    // Find('^') on the text as it came, then AllTrim
    size_t caret = s.find('^');
    s = trim(s);
    if (!s.empty() && s[0] == '[') {
        // Mid(1, len - 2), trimmed: a new CMC_Expression(scene, text), calculated when it is read
        std::string inner = trim(s.size() >= 2 ? s.substr(1, s.size() - 2) : std::string());
        Value v;
        auto lz = std::make_shared<LazyExpr>();
        lz->riu = [scene, inner] { return expressionRisp(scene, inner); };
        v.lazy = lz;
        return v;
    }
    // a '^' anywhere (a quoted text too) runs the text as a line, with no object
    if (caret != std::string::npos) return runLineRisp(scene, nullptr, s);
    if (Object* o = sceneGetObjectRisp(scene, s)) return objectArg(o);
    return resolveRisp(s);
}

bool resolveParametersRisp(Container* scene, const std::string& s, std::vector<Value>& out) {
    out.clear();
    if (s.empty()) return false;
    // the parens are counted, a ',' at depth 0 cuts Mid(start, i - start); the last char cuts Mid(start) (and so
    // takes the piece the comma just cut, as riu's); an empty piece is skipped, a null answer is not added
    int depth = 0, start = 0;
    const int len = (int)s.size();
    for (int i = 0; i < len; i++) {
        std::string piece;
        char c = s[i];
        if (c == '(') depth++;
        if (c == ')') depth--;
        if (c == ',' && depth == 0) {
            piece = s.substr(start, i - start);
            start = i + 1;
        }
        if (i == len - 1) piece = start <= len ? s.substr(start) : std::string();
        if (piece.empty()) continue;
        Value v = resolveParameterRisp(scene, piece);
        if (v.isNull()) continue;
        out.push_back(std::move(v));
    }
    return true;
}

Value resolveRisp(const std::string& s) {
    // "true" / "false" by equalsIgnoreCase: a BOOL set to equalsIgnoreCase("true")
    if (equalsIgnoreCaseRisp(s, "true")) return Value::ofBool(true);
    if (equalsIgnoreCaseRisp(s, "false")) return Value::ofBool(false);
    // Length < 1: an empty STRING
    if (s.empty()) return Value::ofStr("");
    char c = s[0];
    if (c == '"') {
        // Right(1), then a '"' at the new last index cut with Left(len - 1). a lone '"' reads the byte before the
        // buffer there (heap, not a quote)
        std::string t = s.substr(1);
        if (!t.empty() && t.back() == '"') t.pop_back();
        return Value::ofStr(t);
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        // no '.': an INTEGER of toNumber, else a DOUBLE of getDoubleValue
        if (s.find('.') == std::string::npos) return Value::ofInt(Value::ofStr(s).toInt());
        // CMProperty::getDoubleValue 0x10043570 called on the text (one body with CXString::toDouble): 0.0
        return Value::ofDbl(toDoubleRisp(s));
    }
    // anything else: null
    return {};
}

Value expressionRisp(Container* scene, const std::string& text) {
    // findOneOf("+-*/%") 0x100a1c40; operator[] of it is the operator, Left(k) and Right(k + 1) the operands
    size_t k = text.find_first_of("+-*/%");
    if (k == std::string::npos) {
        if (objects::strictMode()) objects::strictCrash("CMC_Expression 0x10031170 (no operator: Left(-1))");
        return {};
    }
    char c = text[k];
    int op = c == '+' ? OpAdd : c == '-' ? OpSub : c == '*' ? OpMul : c == '/' ? OpDiv : OpMod;
    // calculate 0x10031550: both operands by resolveParameter, then left->calculate(right, op) (vt 0x5c)
    Value l = resolveParameterRisp(scene, text.substr(0, k));
    Value r = resolveParameterRisp(scene, text.substr(k + 1));
    while (l.lazy && l.lazy->riu) l = l.lazy->riu();
    while (r.lazy && r.lazy->riu) r = r.lazy->riu();
    if (l.isNull() || l.obj) {
        if (objects::strictMode()) objects::strictCrash("CMC_Expression::calculate 0x10031550 (calculate of no variable)");
        return {};
    }
    Value v = l;
    v.var = nullptr;
    return v.calculate(r, op);
}

int expressionCompareRisp(const Value& expr, const Value& other) {
    // calculate: the result variable +0x4c
    Value r = expr;
    while (r.lazy && r.lazy->riu) r = r.lazy->riu();
    Value o = other;
    // the types compared (getType 0x10041900): an expression other is type 0xc, never the result's
    const bool sameType = !o.lazy && !o.obj && o.type == r.type;
    if (!sameType) {
        if (o.obj) {
            if (objects::strictMode()) objects::strictCrash("CMC_Expression::compare 0x100314d0 (convert of a non variable)");
            return -1;
        }
        // CMC_Expression::convert 0x10031430 for an expression other: its calculate, then its result's convert
        while (o.lazy && o.lazy->riu) o = o.lazy->riu();
        o = r.type >= VType::Int && r.type <= VType::Dbl ? o.convert(r.type) : Value{};
        if (o.isNull()) return -1;
    }
    // the result's compare (CMC_Integer / String / Bool / Double); the flush of the "conv" copy changes nothing here
    return r.compare(o);
}

Object* sceneGetObjectRisp(const Container* scene, const std::string& name) {
    const std::string key = upper(name);
    for (const Container* c = scene; c; c = c->parent())
        if (Object* o = c->getLocal(key)) return o;
    return nullptr;
}

// ---- the runners --------------------------------------------------------------------------------------------

Value runMethodRisp(Object& o, Ctx& ctx, const std::string& method, script::Args& args) {
    const std::vector<std::string>* names = runnerNamesRisp(o.type());
    if (!names) {
        // getRunner null (runLine tests it; a group member without one is skipped too)
        if (o.ownRunner()) return o.call(ctx, upper(method), args);
        return {};
    }
    for (const std::string& n : *names)
        if (equalsIgnoreCaseRisp(method, n)) {
            // the groups' risp bodies first (GameProfile::runnerRisp, in group order), then the object's own
            for (auto f : engine::game().runnerRisp) {
                Value out;
                if (f && f(o, ctx, n, args, out)) return out;
            }
            return o.call(ctx, n, args);
        }
    // the chain's last else
    if (o.type() == objects::TGroup) {
        // CMC_Groupped_Runner::run 0x10032280: every member's runner (getRunner, vt 0x20) with the name and the
        // vector; the answer is null. no CMC_Runner::run
        if (auto* g = dynamic_cast<objects::Group*>(&o)) g->sendToMembers(ctx, method, args);
        return {};
    }
    return runnerRunRisp(o, ctx, method, args);
}

Value runnerRunRisp(Object& o, Ctx& ctx, const std::string& method, script::Args& args) {
    // the runner's scene (+0x18) is the one its object was made in
    Container* scene = o.container();
    (void)ctx;
    auto param = [&](size_t i, const char* where) -> Value {
        // getParameter (vt 0x28): the vector's elementAt(i) with no test of the vector (null without arguments)
        if (i >= args.size()) {
            if (objects::strictMode()) objects::strictCrash(where);
            return {};
        }
        return args[i];
    };
    if (equalsIgnoreCaseRisp(method, "send")) {
        // getParameterString(params, 0): the object it names in the scene; when there is one, elementAt(1)'s
        // CMC_String::getValue goes to that object's onSignal (vt 0x38) as "onSignal^" + it. the first parameter's
        // "conv" copy is flushed
        std::string name = parameterString(param(0, "CMC_Runner::run 0x10037f60 (send: no parameter 0)"),
                                           "CMC_Runner::getParameterString 0x10038210 (send: not a variable)");
        if (Object* t = sceneGetObjectRisp(scene, name)) {
            const Value p1 = calculatedOnce(param(1, "CMC_Runner::run 0x1003800b (send: no parameter 1)"));
            if (p1.obj && objects::strictMode())
                objects::strictCrash("CMC_String::getValue 0x1003d4a0 (send: parameter 1 is no variable)");
            // CMC_Object::onSignal 0x10037280 asks getBehaviour 0x10037850, which upper-cases the key
            t->onSignal(upper("onSignal^" + p1.toStr()));
        }
        return {};
    }
    if (equalsIgnoreCaseRisp(method, "addToGroup")) {
        // the group the first parameter names: CMC_Groupped::add 0x100321e0 (contains, vt 0x48, else add, vt
        // 0x28, on its +0x48 vector) of this object, whatever the target's class
        std::string name = parameterString(param(0, "CMC_Runner::run 0x10037f60 (addToGroup: no parameter 0)"),
                                           "CMC_Runner::getParameterString 0x10038210 (addToGroup: not a variable)");
        if (Object* t = sceneGetObjectRisp(scene, name)) {
            if (auto* g = dynamic_cast<objects::Group*>(t)) {
                g->add(&o, o.container());
            } else if (objects::strictMode()) {
                objects::strictCrash("CMC_Groupped::add 0x100321e0 (the target is no group)");
            }
        }
        return {};
    }
    // addToArray only for an object of type 3, 4, 1, 2 or 12 (getType 0x10041900)
    int t = o.type();
    if (t != objects::TBool && t != objects::TDouble && t != objects::TInteger && t != objects::TString &&
        t != objects::TExpression)
        return {};
    if (!equalsIgnoreCaseRisp(method, "addToArray")) return {};
    std::string name = parameterString(param(0, "CMC_Runner::run 0x10037f60 (addToArray: no parameter 0)"),
                                       "CMC_Runner::getParameterString 0x10038210 (addToArray: not a variable)");
    if (Object* target = sceneGetObjectRisp(scene, name)) {
        // vt 0x40 of the target: CMC_Array::add(CMC_Variable*) 0x10029840 puts this variable's copy (vt 0x10)
        if (auto* arr = dynamic_cast<objects::Array*>(target)) {
            Value v = o.value();
            v.var = nullptr;
            v.obj = nullptr;
            arr->items.push_back(v);
        }
        // another class's slot 0x40 is not read (open in the coverage doc): nothing here
    }
    return {};
}

}

namespace bloomoo::script {

const RispInterp kRispInterp = {runLinesRisp,    runLineRisp,    resolveParameterRisp,       expressionRisp,
                                resolveRisp,     sceneGetObjectRisp, runMethodRisp,          objects::behaviourRunRisp,
                                objects::behaviourCallRisp, expressionCompareRisp};

}
