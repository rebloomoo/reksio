// riu's line interpreter (PIKLIB71.dll, read with rea ghidra on the u7 server; the listings of the dummy runner's
// IF / WHILE / RETURN, which ghidra made no function for, walked instruction by instruction). see interp_riu.h
#include "script/interp_riu_risp.h"

#include <cstdio>
#include <cstdlib>
#include <memory>

#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/condition.h"
#include "objects/container.h"
#include "objects/object.h"
#include "objects/variable.h"
#include "script/interp_risp.h"

namespace bloomoo::script {

using objects::Behaviour;
using objects::Container;
using objects::Object;

namespace {

// CXString::AllTrim(' ') 0x10094010: LTrim and RTrim of that one char
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && s[a] == ' ') a++;
    while (b > a && s[b - 1] == ' ') b--;
    return s.substr(a, b - a);
}

// CXString::Right(n) 0x10094120: the text from index n on (the buffer pointer moved by n)
std::string right(const std::string& s, int n, const char* where) {
    if (n < 0 || n > (int)s.size()) {
        if (objects::strictMode()) objects::strictCrash(where);
        return n < 0 ? s : std::string();
    }
    return s.substr(n);
}

// CXString::Left(n) 0x10093e00: strncpy of n chars into n + 1 bytes; n = -1 copies ~4GB
std::string left(const std::string& s, int n, const char* where) {
    if (n < 0) {
        if (objects::strictMode()) objects::strictCrash(where);
        return s;
    }
    return s.substr(0, std::min<size_t>(n, s.size()));
}

// what a parameter that is an object hands the runner: the variable itself, or the object
Value objectArg(Object* o) {
    if (!o) return {};
    Value v = o->value();
    if (o->isVariable()) v.var = o;
    else v.obj = o;
    return v;
}

int typeOfRiu(const Value& v) {
    if (v.obj) return v.obj->type();
    if (v.lazy) return objects::TExpression;
    return (int)v.type;
}

// CMC_Behaviour::resolveObject, member 0x1003ee20 / static 0x1003f190: FindLast('^'); the part before it is cut
// with a CStringTokenizer on "^" and its first token is the object: THIS the object the line runs for, else
// getObject in the scene; the method is everything after the last '^' (the whole text when there is none). the
// member's '#' branch reads the preparsed table (+0x58 / +0x5c) only preparse fills: preparse 0x1003d680 has no
// caller, so it never runs
Object* resolveObjectRiu(Container* scene, Object* self, const std::string& s, std::string& method) {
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
    Object* o = nullptr;
    if (!token.empty() && token[0] == '#') {
        if (objects::strictMode()) objects::strictCrash("CMC_Behaviour::resolveObject 0x1003ee20 (# reads a table preparse never made)");
    } else if (token == "THIS") {
        o = self;
    } else {
        o = sceneGetObjectRiu(scene, token);
    }
    method = k == std::string::npos ? s : s.substr(k + 1);
    return o;
}

// the dummy runner (getRunner(0), vtable 0x100b5e58): prepareMthHashSet 0x10049010 IF 1, WHILE 2, RETURN 3, run
// 0x10049380 by id (4 would give -1, no name has it; any other id gives null)
std::string stringOf(const Value& v, const char* where) {
    // CMC_String::getValue 0x1006f2c0 called on whatever the parameter is: +0x44 / +0x48 of a STRING. the port
    // reads the value's text
    (void)where;
    return v.toStr();
}

Value builtinRiu(Container* scene, const std::string& name, script::Args& p, bool hadVector) {
    auto param = [&](size_t i) -> Value {
        // CMC_Runner::getParameter 0x10061c40: the vector's slot, no bounds test
        if (!hadVector || i >= p.size()) {
            if (objects::strictMode()) objects::strictCrash("CMC_Runner::getParameter 0x10061c40 (past the parameters)");
            return {};
        }
        return p[i];
    };
    if (name == "IF") {
        // 0x100493f0: CMC_Condition::valid(scene, p0, p2, p1); then the behaviour p3 (true) or p4 (false) names,
        // trimmed, runs with no object, no params, no condition test. the answer is null
        std::string a = stringOf(param(0), "IF"), op = stringOf(param(1), "IF"), b = stringOf(param(2), "IF");
        bool ok = conditionValidRiu(scene, a, b, op);
        std::string target = trim(stringOf(param(ok ? 3 : 4), "IF"));
        if (Object* o = sceneGetObjectRiu(scene, target)) {
            if (auto* beh = dynamic_cast<Behaviour*>(o)) beh->run(nullptr, nullptr, false);
            else if (objects::strictMode()) objects::strictCrash("dummy runner IF 0x10049614 (vt 0x60 of a non behaviour)");
        }
        return {};
    }
    if (name == "WHILE") {
        // 0x10049640: the behaviour p3 names (trimmed) runs while valid(scene, p0, p2, p1); a missing one is called
        // through null. the answer is the last valid's byte in a register: not a variable
        std::string beh = trim(stringOf(param(3), "WHILE"));
        Object* o = sceneGetObjectRiu(scene, beh);
        int rounds = 0;
        // the three texts each round, in a fixed order (p0, p2, p1, as valid takes them)
        auto holds = [&] {
            const std::string l = stringOf(param(0), "WHILE");
            const std::string r = stringOf(param(2), "WHILE");
            const std::string op = stringOf(param(1), "WHILE");
            return conditionValidRiu(scene, l, r, op);
        };
        while (holds()) {
            auto* b = dynamic_cast<Behaviour*>(o);
            if (!b) {
                if (objects::strictMode()) objects::strictCrash("dummy runner WHILE 0x10049798 (no behaviour)");
                break;
            }
            b->run(nullptr, nullptr, false);
            if (++rounds > 1000000 && objects::guardsOn()) break;
        }
        return {};
    }
    if (name == "RETURN") {
        // 0x100497c0: the scene's __RETURN__ removed and deleted, then a new INTEGER / STRING / BOOL / DOUBLE named
        // __RETURN__ set to p0 (vt 0x60), its scene set and added to the scene; another type calls through null
        const Value& v = param(0);
        if (Object* old = sceneGetObjectRiu(scene, "__RETURN__")) {
            if (Container* c = old->container()) c->removeObject(old);
        }
        int t = v.var ? v.var->type() : v.obj ? v.obj->type() : (int)v.type;
        if (t < 1 || t > 4 || v.obj) {
            if (objects::strictMode()) objects::strictCrash("dummy runner RETURN 0x10049b74 (vt 0x60 through null)");
            return {};
        }
        auto var = objects::makeVariable(scene, "__RETURN__", (VType)t, nullptr);
        Value set = v;
        set.var = nullptr;
        var->set(set);
        Object* r = scene->adopt(std::move(var));
        return objectArg(r);
    }
    return {};
}

}

// ---- lines --------------------------------------------------------------------------------------------------

std::vector<std::string> codeLinesRiu(const std::string& code) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : code) {
        if (c == ';') {
            if (!cur.empty()) {
                out.push_back(cur);
                cur.clear();
            }
            continue;
        }
        cur += c;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

std::string replaceRiu(const std::string& s, const std::string& from, const std::string& to) {
    std::string out;
    if (from.empty()) return s;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == from[0] && s.compare(i, from.size(), from) == 0) {
            out += to;
            i += from.size() - 1;
            continue;
        }
        out += s[i];
    }
    return out;
}

std::string fillParamsRiu(const std::string& line, const std::vector<std::string>& params) {
    std::string s = line;
    for (size_t i = 0; i < params.size(); i++) s = replaceRiu(s, "$" + std::to_string(i + 1), params[i]);
    return s;
}

bool runLinesRiu(Behaviour& b, Object* self, const std::vector<std::string>& lines, const std::vector<std::string>* params) {
    if (auto* r = engine::game().lineInterpRisp) {
        r->runLines(b, self, lines, params);
        return false;
    }
    Container* scene = b.container();
    // the line array is the one made for this run (fillParams) or +0x54; its count is read again each round
    std::vector<std::string> filled;
    const std::vector<std::string>* src = &lines;
    if (params) {
        filled.reserve(lines.size());
        for (auto& l : lines) filled.push_back(fillParamsRiu(l, *params));
        src = &filled;
    }
    for (size_t i = 0; i < src->size(); i++) {
        Value r = runLineRiu(scene, &b, self, (*src)[i], i + 1 == src->size());
        if (r.flow == Flow::Break) return true;
    }
    return false;
}

// ---- one line -----------------------------------------------------------------------------------------------

Value runLineRiu(Container* scene, Behaviour* beh, Object* self, const std::string& lineIn, bool last) {
    if (auto* r = engine::game().lineInterpRisp) return r->runLine(scene, self, lineIn);
    const bool isStatic = beh == nullptr;
    if (objects::dllTraceOn()) objects::dllTrace("lin", lineIn);
    // Find('('), Left / Right of it: no '(' is Left(-1), a strncpy of ~4GB
    size_t p = lineIn.find('(');
    if (p == std::string::npos) {
        if (objects::strictMode()) objects::strictCrash("CMC_Behaviour::runLine 0x1003e70f (no '(': Left(-1))");
        return {};
    }
    std::string head = lineIn.substr(0, p);
    std::string args = trim(lineIn.substr(p));
    if (!args.empty() && args[0] == '(') args = args.substr(1);
    if (!args.empty() && args.back() == ')') args.pop_back();
    args = trim(args);
    head = trim(head);
    std::vector<Value> params;
    if (!head.empty() && head[0] == '@') {
        // getRunner(0), the dummy runner; the method is the rest of the name
        std::string name = head.substr(1);
        bool had = resolveParametersRiu(scene, self, args, isStatic, params);
        Args pa(std::move(params));
        return builtinRiu(scene, name, pa, had);
    }
    std::string method;
    Object* o = resolveObjectRiu(scene, self, head, method);
    if (!o) return {};
    // getRunner(getType), else the object's own (vt 0x4c, null for every class here): no runner, no call
    bool runner = factoryRunnerRiu(o->type()) || o->ownRunner();
    bool had = resolveParametersRiu(scene, self, args, isStatic, params);
    if (!runner) return {};
    if (!method.empty() && method[0] == '#') {
        // the member's '#' method reads the table at +0x64 only preparse fills
        if (objects::strictMode()) objects::strictCrash("CMC_Behaviour::runLine 0x1003e99c (# reads a table preparse never made)");
        return {};
    }
    // runner->run(method, object, scene, params): resolveMethod by name, then run(id)
    Ctx ctx;
    ctx.cont = scene;
    ctx.beh = beh;
    ctx.self = self;
    (void)had;
    // nothing is left after this line in the behaviour, nor in runLinesRiu: a behaviour's RUN / RUNC may hop
    if (last && (method == "RUN" || method == "RUNC") && dynamic_cast<Behaviour*>(o)) ctx.tail = true;
    Args pa(std::move(params));
    return objects::runMethod(*o, ctx, method, pa);
}

Value resolveParameterRiu(Container* scene, Object* self, std::string s, bool isStatic) {
    if (auto* r = engine::game().lineInterpRisp) return r->resolveParameter(scene, s);
    size_t caret = s.find('^');
    s = trim(s);
    if (!s.empty() && s[0] == '[') {
        // Mid(1, len - 1), trimmed: a new CMC_Expression(scene, text) in the trash, calculated when it is read
        std::string inner = trim(s.size() >= 1 ? s.substr(1, s.size() >= 2 ? s.size() - 2 : 0) : s);
        Value v;
        auto lz = std::make_shared<LazyExpr>();
        lz->riu = [scene, inner] { return expressionRiu(scene, inner); };
        v.lazy = lz;
        return v;
    }
    // the static one leaves a text in quotes to resolve, the member one runs it as a line when it holds a '^'
    if (caret != std::string::npos && !(isStatic && !s.empty() && s[0] == '"'))
        return runLineRiu(scene, nullptr, self, s);
    if (Object* o = sceneGetObjectRiu(scene, s)) return objectArg(o);
    return resolveRiu(s);
}

bool resolveParametersRiu(Container* scene, Object* self, const std::string& s, bool isStatic, std::vector<Value>& out) {
    out.clear();
    if (s.empty()) return false;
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
        // the last char: Mid(start, i + 1), which also takes over a piece the comma above just cut
        if (i == len - 1) piece = start <= len ? s.substr(start) : std::string();
        if (piece.empty()) continue;
        Value v = resolveParameterRiu(scene, self, piece, isStatic);
        // a null answer is not added: the later parameters move up
        if (v.isNull()) continue;
        out.push_back(std::move(v));
    }
    return true;
}

// ---- conditions, expressions, literals ----------------------------------------------------------------------

bool conditionValidRiu(Container* scene, const std::string& a, const std::string& b, const std::string& op) {
    Value va = resolveParameterRiu(scene, nullptr, a, true);
    Value vb = resolveParameterRiu(scene, nullptr, b, true);
    int code = 0;
    if (op == "_") code = 1;
    else if (op == "!_" || op == "<>") code = 2;
    else if (op == "<") code = 3;
    else if (op == "<_") code = 4;
    else if (op == ">") code = 5;
    else if (op == ">_") code = 6;
    else if (op == "?") code = 7;
    if (code >= 1 && code <= 6 && (va.isNull() || va.obj)) {
        // equals / compare (vt 0x74 / 0x78) of a null or non variable left side
        if (objects::strictMode()) objects::strictCrash("CMC_Condition::valid 0x100477b0 (equals / compare of no variable)");
        return false;
    }
    switch (code) {
    case 1: return va.equals(vb);
    case 2: return !va.equals(vb);
    case 3: return va.compare(vb) < 0;
    case 4: return va.compare(vb) < 1;
    case 5: return va.compare(vb) > 0;
    case 6: return va.compare(vb) > -1;
    case 7:
        // the object a names, its type's name against b's text
        if (Object* o = sceneGetObjectRiu(scene, a)) return objects::typeToString(o->type()) == b;
        return false;
    default: return false;
    }
}

Value expressionRiu(Container* scene, const std::string& text) {
    if (auto* r = engine::game().lineInterpRisp) return r->expression(scene, text);
    // findOneOf("+-*@%"): the first operator; Left of it and Right past it are the operands (+0x44 / +0x50)
    size_t k = text.find_first_of("+-*@%");
    if (k == std::string::npos) {
        // text[-1] is the operator, Left(-1) the left side
        if (objects::strictMode()) objects::strictCrash("CMC_Expression 0x1004cce0 (no operator)");
        return {};
    }
    char c = text[k];
    int op = c == '+' ? OpAdd : c == '-' ? OpSub : c == '*' ? OpMul : c == '@' ? OpDiv : OpMod;
    // calculate 0x1004d330 resolves the operands with the temporary CMC_Expression 0x1004cce0 made as the object
    // (0x1004d402 PUSH EBP): a THIS in an operand is that expression. its name is the ctor's CXString
    // (DAT_100f28cc "temp", read), its scene +0x30, the operand texts +0x44 / +0x50, the operator +0x5c
    objects::ExpressionObject tmp(scene, nullptr);
    tmp.setName("temp");
    tmp.operand1 = text.substr(0, k);
    tmp.operand2 = text.substr(k + 1);
    tmp.opCode = op;
    return expressionOperandsRiu(scene, &tmp, tmp.operand1, tmp.operand2, op);
}

Value expressionOperandsRiu(Container* scene, Object* self, const std::string& a, const std::string& b, int op) {
    // calculate 0x1004d330: both operands resolved (the static resolveParameter, the expression as the object),
    // then left->calculate(right, op) (vt 0x80)
    Value l = resolveParameterRiu(scene, self, a, true);
    Value r = resolveParameterRiu(scene, self, b, true);
    while (l.lazy && l.lazy->riu) l = l.lazy->riu();
    while (r.lazy && r.lazy->riu) r = r.lazy->riu();
    if (l.isNull() || l.obj) {
        if (objects::strictMode()) objects::strictCrash("CMC_Expression::calculate 0x1004d330 (calculate of no variable)");
        return {};
    }
    Value v = l;
    v.var = nullptr;
    return v.calculate(r, op);
}

Value resolveRiu(const std::string& s) {
    if (auto* r = engine::game().lineInterpRisp) return r->resolve(s);
    if (s == "TRUE") return Value::ofBool(true);
    if (s == "FALSE") return Value::ofBool(false);
    if (s.empty()) return Value::ofStr("");
    char c = s[0];
    if (c == '"') {
        std::string t = s.substr(1);
        // the last char of the text as it was (before the first was taken off)
        if (s.size() >= 1 && s.back() == '"' && !t.empty()) t.pop_back();
        return Value::ofStr(t);
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        if (s.find('.') == std::string::npos) return Value::ofInt(Value::ofStr(s).toInt());
        return Value::ofDbl(Value::ofStr(s).toDbl());
    }
    return {};
}

Object* sceneGetObjectRiu(const Container* scene, const std::string& name) {
    if (auto* r = engine::game().lineInterpRisp) return r->sceneGetObject(scene, name);
    for (const Container* c = scene; c; c = c->parent())
        if (Object* o = c->getLocal(name)) return o;
    return nullptr;
}

bool factoryRunnerRiu(int type) {
    switch (type) {
    case 0: case 1: case 2: case 3: case 4: case 0xc: case 10: case 0xb: case 0xd:
    case 100: case 0x65: case 0x66: case 0x67: case 2000: case 1000: case 0x3e9: case 0x3ea:
    case 0x7d1: case 0x7d2: case 0x7d4: case 0x7d5: case 0x7d6: case 0x7d7: case 0x7d8: case 0x7d9:
    case 0x7da: case 0x7db: case 0x7dc: case 0x7dd: case 0x7de: case 0x7df: case 0x7e0: case 0x7e1:
    case 3000: case 0xbb9: case 11000: case 12000:
        return true;
    default:
        return false;
    }
}

}
