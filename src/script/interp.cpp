#include "script/interp.h"

#include "objects/behaviour.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "objects/animo.h"
#include "objects/button.h"
#include "objects/image.h"
#include "objects/sound.h"
#include "objects/rand.h"
#include "objects/sequence.h"
#include "objects/container.h"
#include "objects/structure.h"
#include "objects/variable.h"
#include "script/methodids.h"
#include "script/xstring.h"
#include "engine/perf.h"
#include "platform/jobs.h"

#include <chrono>

#include <cstdio>
#include <cstdlib>
#include <set>
#include <thread>

namespace bloomoo::script {

using objects::Behaviour;
using objects::Container;
using objects::Object;
using objects::Variable;

static int gTempId = 0;

// BLOOMOO_TRACE: report calls that reach no object
static bool trace() {
    static const bool on = std::getenv("BLOOMOO_TRACE") != nullptr;
    return on;
}
int nextTempId() { return gTempId++; }
void resetTempIds() { gTempId = 0; }
int tempIds() { return gTempId; }
void setTempIds(int n) { gTempId = n; }

// strict mode: the dll loops forever here
[[noreturn]] static void strictHang(const char* where) {
    std::fprintf(stderr, "strict mode: the original hangs in %s here\n", where);
    for (;;) std::this_thread::sleep_for(std::chrono::hours(1));
}

// CMC_Behaviour_Entry::getCodeLines 0x10004c91
std::vector<std::string> splitCode(const std::string& code) {
    std::vector<std::string> out;
    std::string cur;
    int depth = 0;
    for (char c : code) {
        if (c == '(') {
            depth++;
            cur += c;
        } else if (c == ')') {
            depth--;
            cur += c;
        } else if (c == ';') {
            if (depth != 0) {
                cur += c;
            } else {
                out.push_back(cur);
                cur.clear();
            }
        } else if (c != ' ') {
            cur += c;
        }
    }
    return out;
}

// CMC_Behaviour_Entry::fillParams 0x10043aa0 (body 0x10043aa0): '$' + digit takes that
// parameter, a missing one leaves the '$'; a char below '1' after the '$' indexes before the
// array in the dll (a signed compare), here it is left as it is
std::string fillParams(const std::string& s, const std::vector<std::string>* params) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '$') {
            int idx = (i + 1 < s.size() ? (signed char)s[i + 1] : 0) - '1';
            if (params && idx < 0 && objects::strictMode()) objects::strictCrash("CMC_Behaviour_Entry::fillParams 0x10043aa0 ($ before '1')");
            if (!params || idx < 0 || idx >= (int)params->size()) {
                out += '$';
                continue;
            }
            out += (*params)[idx];
            i++;
            continue;
        }
        out += s[i];
    }
    return out;
}

// ---- parsing ----------------------------------------------------------------

static Value varValue(Object* v);

// the dll takes mid(x, -1) here and copies ~4GB; under the guards the rest of the line is used
static int noParen(int p, int size, const char* where) {
    if (p >= 0) return p;
    if (objects::strictMode()) objects::strictCrash(where);
    return size;
}

// CMC_Structure::getField on whatever object the left of "S|F" named (entry ctor 0x10042af0,
// literal run 0x10043c2a): a structure answers its field; any other object is read as one
static Object* fieldOf(Object* o, const std::string& field) {
    if (auto* st = dynamic_cast<objects::Structure*>(o)) return st->field(field);
    if (objects::strictMode()) objects::strictCrash("CMC_Structure::getField on a non structure (entry 0x10042af0)");
    return nullptr;
}

// argument loop of the CMC_Behaviour_Entry ctor 0x1000331e (body 0x10042670, args from 0x10042ba4):
// split on ',' at paren depth 0 (quotes and brackets do not protect), a piece is cut at a
// comma and at the last char, the last cut wins (so "a," loses "a"); each piece becomes
//   "[..." without '$'      a CMC_Expression value, made now
//   '@', or any '$' / '^'   "{...}" (after an optional '"') a temp_N behaviour, else a sub entry
//   '&NAME'                 the variable NAME as found now, else a copy of its resolve
//   anything else           a sub entry
static void parseArgs(Entry& e, const std::string& argText) {
    Container* cont = e.cont;
    int n = (int)argText.size();
    int depth = 0, start = 0;
    std::string piece;
    for (int i = 0; i < n; i++) {
        char c = argText[i];
        if (c == '(') depth++;
        if (c == ')') depth--;
        if (c == ',' && depth == 0) {
            piece = midRange(argText, start, i);
            start = i + 1;
        }
        if (i == n - 1) piece = midRange(argText, start, i + 1);
        if (piece.empty()) continue;
        Arg a;
        a.text = piece;
        bool dollar = piece.find('$') != std::string::npos;
        char c0 = piece[0];
        bool complex = false;
        if (c0 == '[' && !dollar) {
            a.kind = Arg::Expr;
            a.expr = makeExpression(midRange(piece, 1, (int)piece.size() - 1), cont);
        } else if (c0 == '@' || dollar || piece.find('^') != std::string::npos) {
            complex = true;
        } else if (c0 != '&') {
            a.kind = Arg::Node;
            a.node = std::make_shared<Entry>(parseEntry(piece, cont, e.owner));
        } else {
            a.kind = Arg::Ref;
            std::string name = fromIndex(piece, 1);
            Object* v = cont ? cont->getVariable(name) : nullptr;
            if (v) a.ref = objects::ObjRef(v);
            else a.refValue = resolveLiteral(name);
        }
        if (complex) {
            int q = c0 == '"' ? 1 : 0;
            if ((int)piece.size() > q && piece[q] == '{') {
                a.kind = Arg::InlineBeh;
                a.behName = "temp_" + std::to_string(nextTempId());
                if (cont) {
                    std::string code = midRange(piece, q + 1, (int)piece.size() - 1 - q);
                    auto b = std::make_unique<Behaviour>(cont, a.behName, code);
                    b->init();
                    cont->adopt(std::move(b));
                }
                // +0xa2 stays set only while no inline code needs $n
                if (dollar) e.allStatic = false;
            } else {
                a.kind = Arg::Node;
                a.node = std::make_shared<Entry>(parseEntry(piece, cont, e.owner));
            }
        }
        if (a.kind == Arg::Node) e.allStatic = false;
        e.args.push_back(std::move(a));
        piece.clear();
    }
}

// CMC_Behaviour_Entry ctor 0x1000331e (body 0x10042670): the container is the param's getScene
// (vtable 0x38 at 0x100427db); what the line names is looked up here, once: a call target that
// is not temporary (+0x6c, its runner +0x70 and method id +0x84), an object a literal names
// (+0xa4), the holder of *NAME (+0xb8), the variable of an &NAME argument, and the operands of
// every "[...]" (CMC_Expression). the run uses these and looks a name up only when nothing was
// bound (a temporary or missing target, a '$' in it)
Entry parseEntry(const std::string& lineIn, Container* cont, Behaviour* owner) {
    Entry e;
    e.text = lineIn;
    e.cont = cont;
    e.contRef = objects::ObjRef(cont);
    e.owner = owner;
    std::string line = lineIn;
    if (line.empty()) {
        e.kind = Entry::Empty;
        return e;
    }
    int p = (int)line.find('(');
    char c0 = line[0];
    if (line.back() == ';') line.pop_back();
    int len = (int)line.size();
    if (c0 == '@') {
        // +0x6c is the param itself, the runner the dummy one (getRunner(0))
        e.kind = Entry::Builtin;
        p = noParen(p, len, "CMC_Behaviour_Entry 0x10042670 (@ without '(')");
        e.target = midRange(line, 1, p);
        e.runnerBound = true;
        e.methodId = resolveMethod(0, e.target.c_str());
    } else if (c0 == '*') {
        e.kind = Entry::Deref;
        int rb = (int)line.find(']');
        int caret = (int)line.find('^', rb + 1);
        if (rb + 1 < p) p = (int)line.find('(', caret < 0 ? 0 : caret);
        else caret = (int)line.find('^');
        e.target = midRange(line, 1, caret);
        // "*[...]": a CMC_Expression of the inner text (+0xbe: the entry owns it), else the
        // object of that name, whatever it is (0x100428e8)
        if (!e.target.empty() && e.target[0] == '[')
            e.expr = makeExpression(midRange(e.target, 1, (int)e.target.size() - 1), cont);
        else if (cont)
            e.holder = objects::ObjRef(cont->getObject(e.target));
        p = noParen(p, len, "CMC_Behaviour_Entry 0x10042670 (* without '(')");
        e.method = midRange(line, caret + 1, p);
    } else if (startsWith(line, "THIS")) {
        // +0xa1: any name starting with THIS, the method is taken from index 5
        e.kind = Entry::This;
        p = noParen(p, len, "CMC_Behaviour_Entry 0x10042670 (THIS without '(')");
        e.method = midRange(line, 5, p);
    } else if (c0 == '[') {
        std::string inner = midRange(line, 1, len - 1);
        if (inner.find('$') != std::string::npos) {
            // "XXX" then "[" + text + "]", no arguments
            e.kind = Entry::Literal;
            e.literal = "[" + inner + "]";
            return e;
        }
        // +0xa4 = CMC_Expression(inner); the argument part below still runs on the stripped text
        e.kind = Entry::Expression;
        e.literal = inner;
        e.expr = makeExpression(inner, cont);
        line = inner;
        len = (int)line.size();
        e.hasParens = p >= 0;
        std::string at = midRange(line, p + 1, len - 1);
        if (!at.empty()) parseArgs(e, at);
        return e;
    } else {
        int caret = (int)line.find('^');
        if (c0 == '"' || caret < 0) {
            // an object of that name that is not temporary is the value itself (+0xa4, 0x1004307e)
            e.kind = Entry::Literal;
            e.literal = line;
            if (cont)
                if (Object* o = cont->getObject(line); o && !o->temp) {
                    e.bound = objects::ObjRef(o);
                    e.literal = o->name();
                }
            return e;
        }
        e.kind = Entry::Call;
        e.target = leftN(line, caret);
        p = noParen(p, len, "CMC_Behaviour_Entry 0x10042670 (call without '(')");
        e.method = midRange(line, caret + 1, p);
        e.dynTarget = e.target.find('$') != std::string::npos;
        if (!e.dynTarget && cont) {
            Object* o = nullptr;
            size_t bar = e.target.find('|');
            if (bar == std::string::npos) {
                o = cont->getObject(e.target);
            } else if (Object* s = cont->getObject(leftN(e.target, (int)bar))) {
                o = fieldOf(s, fromIndex(e.target, (int)bar + 1));
            }
            // a temporary target is dropped (0x10042b2b), it is looked up when the line runs
            if (o && !o->temp) {
                e.bound = objects::ObjRef(o);
                e.runnerBound = true;
                e.methodId = resolveMethod(o->type(), e.method.c_str());
            }
        }
    }
    e.hasParens = p < len;
    if (p < len) {
        std::string at = midRange(line, p + 1, len - 1);
        if (!at.empty()) parseArgs(e, at);
    }
    return e;
}

objects::Object* Entry::getObject() const {
    // +0x6c: the param on an '@' line, the non temporary call target found at parse; a literal's
    // object is +0xa4, a '*' line's holder +0xb8, so 0 for those
    if (kind == Builtin) return owner;
    return kind == Call && runnerBound ? bound.p : nullptr;
}

// the temp_N a line's argument made: removed from the container (vtable 0xa0) and, when that
// took it, deleted
static void dropInline(Container* cont, const std::string& name) {
    if (!cont) return;
    Object* o = cont->getObject(name);
    if (!o || !cont->contains(o)) return;
    // deleted with the unique_ptr: the lines that go have finished running
    cont->removeObject(o);
}

// ~CMC_Behaviour_Entry 0x10043360: with +0xbd a "temp" string argument's behaviour goes; the sub
// entries are deleted too (their own +0xbd, the ctor's 1 unless releaseTempBeh set it), and so are the expressions with
// their operand entries (~CMC_Expression 0x100599c0). the entry itself stays readable here: a
// running copy of the lines can still hold it
static void dropOperands(const std::shared_ptr<Expression>& x) {
    if (x)
        for (auto& o : x->operands) dropEntry(o, o.releaseTemps);
}

void dropEntry(Entry& e, bool deleteTemps) {
    if (!e.contRef.live()) return;
    for (auto& a : e.args) {
        if (a.kind == Arg::InlineBeh && deleteTemps) dropInline(e.cont, a.behName);
        if (a.node) dropEntry(*a.node, a.node->releaseTemps);
        dropOperands(a.expr);
    }
    dropOperands(e.expr);
}

Expression::~Expression() {
    // ~CMC_Expression 0x100599c0: the operand entries (+0xbd 1), then the temp behaviour
    for (auto& o : operands) dropEntry(o, o.releaseTemps);
}

// ---- evaluation helpers -----------------------------------------------------

static Value objectValue(Object* o) {
    if (!o) return {};
    Value v = o->value();
    if (!o->isVariable()) v.obj = o;
    else v.var = o;
    return v;
}

static Value varValue(Object* v) {
    Value r = v->value();
    r.var = v;
    return r;
}

static Value lazyOf(const std::shared_ptr<Expression>& x) {
    Value v;
    v.lazy = std::make_shared<const LazyExpr>(LazyExpr{x});
    return v;
}

// a pointer the parse kept whose object is gone: the dll reads freed memory there
static Object* liveBound(const objects::ObjRef& r, const char* where) {
    if (!r) return nullptr;
    Object* o = r.live();
    if (!o && objects::strictMode()) objects::strictCrash(where);
    return o;
}

// literal half of CMC_Behaviour_Entry::run 0x10043b60 (body 0x10043b60): the object bound at
// parse (+0xa4) is the value itself; else the string value +0xa8: a variable of that name, "S|F"
// a structure field, else CMC_Variable::resolve of the text. with '$' the filled text is looked
// up instead; "[...$...]" builds a CMC_Expression that is never calculated, so its null result
// leaves the literal text
static Value runLiteral(const Entry& e, Ctx& ctx) {
    // +0xa4 a CMC_Expression: returned as it is, calculated by whoever reads it (0x10043b9e)
    if (e.kind == Entry::Expression) return lazyOf(e.expr);
    if (Object* o = liveBound(e.bound, "CMC_Behaviour_Entry::run 0x10043b9e (literal object freed)")) return objectValue(o);
    const std::string& sv = e.literal;
    if (sv.empty()) return {};
    Container* cont = e.cont;
    if (sv.find('$') == std::string::npos) {
        if (cont) {
            size_t bar = sv.find('|');
            if (bar == std::string::npos) {
                if (Object* v = cont->getVariable(sv)) return varValue(v);
            } else if (Object* o = cont->getObject(leftN(sv, (int)bar))) {
                if (Object* f = fieldOf(o, fromIndex(sv, (int)bar + 1))) return varValue(f);
            }
        }
        return resolveLiteral(e.text);
    }
    if (sv[0] == '[') {
        // a CMC_Expression of the text +0xa8 is made, its result taken uncalculated (null) and
        // it is deleted
        makeExpression(sv, cont);
        return resolveLiteral(e.text);
    }
    std::string filled = fillParams(sv, ctx.params);
    if (cont)
        if (Object* v = cont->getVariable(filled)) return varValue(v);
    return resolveLiteral(filled);
}

// argument loop at the top of CMC_Behaviour_Entry::run 0x10043b60, skipped while +0xa2 is set;
// static values (expressions, references, inline names) come straight from the parse
static std::vector<Value> evalArgs(const Entry& e, Ctx& ctx, std::vector<std::string>& xtemps) {
    std::vector<Value> out;
    out.reserve(e.args.size());
    Container* cont = e.cont;
    // a "[...]" argument is a CMC_Expression made at parse time (a variable): the loop stores it
    // and the runner's getParameter* calculates it when it reads it (CMC_Expression::convert
    // 0x10001f37 -> calculate, vtable +0xf0), so its operands run after every other argument
    // (the traced original: @LOOP(code,1,[I2-1],1) runs "1", "1", then I2) and, through a
    // GROUP, once per member (GOBJ^MOVE([0-X],[0-Y]) runs 0, X, 0, Y for each). it stays lazy
    // here; script::Args calculates it each time the runner reads it
    for (auto& a : e.args) {
        switch (a.kind) {
        case Arg::Expr: out.push_back(lazyOf(a.expr)); break;
        case Arg::Ref: {
            // the variable found at parse time, as it is now; else the copy of resolve
            Object* v = liveBound(a.ref, "CMC_Behaviour_Entry::run 0x10043b60 (&ref freed)");
            if (a.ref && !v) v = cont ? cont->getVariable(fromIndex(a.text, 1)) : nullptr;
            out.push_back(v ? varValue(v) : a.ref ? resolveLiteral(fromIndex(a.text, 1)) : a.refValue);
            break;
        }
        case Arg::InlineBeh: {
            if (!e.allStatic && ctx.params && cont) {
                auto* b = dynamic_cast<Behaviour*>(cont->getObject(a.behName));
                if (b) b->setParams(*ctx.params);
                else if (objects::strictMode()) objects::strictCrash("CMC_Behaviour_Entry::run 0x10043b60 (temp_ gone)");
            }
            out.push_back(Value::ofStr(a.behName));
            break;
        }
        case Arg::Node: {
            if (a.node->text.find('$') == std::string::npos) {
                Value v = runEntry(*a.node, ctx);
                v.flow = Flow::None;
                out.push_back(v);
                break;
            }
            std::string t = fillParams(a.node->text, ctx.params);
            if (!t.empty() && t[0] == '[') {
                // a new CMC_Expression in the slot (0x10043e15), calculated by whoever reads it
                // and deleted after the call (0x10044788)
                out.push_back(lazyOf(makeExpression(midRange(t, 1, (int)t.size() - 1), cont)));
            } else if ((!t.empty() && t[0] == '@') || t.find('$') != std::string::npos ||
                       t.find('^') != std::string::npos) {
                int q = (!t.empty() && t[0] == '"') ? 1 : 0;
                if ((int)t.size() > q && t[q] == '{') {
                    // xtemp_N: added to the container but never initialised, so it has no lines
                    std::string name = "xtemp_" + std::to_string(nextTempId());
                    if (cont) {
                        std::string code = midRange(t, q + 1, (int)t.size() - 1 - q);
                        cont->adopt(std::make_unique<Behaviour>(cont, name, code));
                        xtemps.push_back(name);
                    }
                    out.push_back(Value::ofStr(name));
                } else {
                    // a new entry of the filled text with the line's behaviour as its param
                    // (0x10044082), run and deleted: the temp_N it made go with it
                    Entry ne = parseEntry(t, cont, e.owner);
                    Value v = runEntry(ne, ctx);
                    dropEntry(ne, ne.releaseTemps);
                    v.flow = Flow::None;
                    out.push_back(v);
                }
            } else {
                Object* v = cont ? cont->getVariable(t) : nullptr;
                out.push_back(v ? varValue(v) : resolveLiteral(t));
            }
            break;
        }
        }
    }
    return out;
}

static Value calculateLazy(const LazyExpr& lz) {
    Value v = lz.riu ? lz.riu() : calculate(*lz.expr);
    v.flow = Flow::None;
    return v;
}

// an expression read for its value: calculate, and again while the result is one (an expression's
// calculate(other, op) 0x10059d30 and convert 0x10059b10 calculate themselves first)
static Value settle(Value v) {
    while (v.lazy) v = calculateLazy(*v.lazy);
    return v;
}
static const bool lazyHooked = (lazyCalculate = calculateLazy, true);


// CMC_Behaviour::resolveObject 0x10041830, the name -> object routine of runLine (conditions):
// "#c" by creation index (third char & 0x7f), "*X" through X's string value, THIS the object
// passed in, else by name up the containers. CMC_Condition::valid passes no object, so THIS is
// null there and the dll crashes comparing the missing value; under the guards it is the
// object the code runs for
static Object* resolveObject(const std::string& head, Ctx& ctx) {
    if (!ctx.cont) return nullptr;
    if (!head.empty() && head[0] == '#') {
        // CMC_ObjectsContainer::getObject(int) 0x100028a1
        return head.size() > 2 ? ctx.cont->getObjectAt(head[2] & 0x7f) : nullptr;
    }
    if (!head.empty() && head[0] == '*') return ctx.cont->getObject(resolveParameter(fromIndex(head, 1), ctx).toStr());
    if (head == "THIS") {
        if (objects::strictMode()) objects::strictCrash("CMC_Behaviour::resolveObject 0x10041830 (THIS in a condition)");
        return ctx.self;
    }
    return ctx.cont->getObject(head);
}

static void traceMissing(const std::string& what, const std::string& method, Ctx& ctx) {
    if (!trace()) return;
    static std::set<std::string> seen;
    if (seen.insert(what + "^" + method).second)
        std::fprintf(stderr, "no object %s for ^%s (in %s)\n", what.c_str(), method.c_str(),
                     ctx.cont ? ctx.cont->name().c_str() : "-");
}

// CMC_RunnerFactory::getRunner 0x10080720 (W 0x10080bb0): the types that have a runner there
static bool factoryHasRunner(int type) {
    // riwc's getRunner 0x1009a630 has no 0x7ea (GRBUFFER) and no 0x7eb (INTERNET) case
    if ((type == 0x7ea || type == 0x7eb) && engine::game().noGrBufferInternet) return false;
    // ric's getRunner 0x100926a0 has no 0x7e7 (JOYSTICK) and no 0x7e8 (MOVIE) case either
    if ((type == 0x7e7 || type == 0x7e8) && engine::game().factoryNoJoystickMovie) return false;
    switch (type) {
    case 0: case 1: case 2: case 3: case 4: case 0xc: case 10: case 0xb: case 0xd:
    case 100: case 0x65: case 0x66: case 0x67: case 1000: case 0x3e9: case 0x3ea: case 2000: case 3000:
    case 0x7d1: case 0x7d2: case 0x7d4: case 0x7d5: case 0x7d6: case 0x7d7: case 0x7d8: case 0x7d9:
    case 0x7db: case 0x7dc: case 0x7dd: case 0x7de: case 0x7df: case 0x7e0: case 0x7e1: case 0x7e2:
    case 0x7e3: case 0x7e4: case 0x7e5: case 0x7e6: case 0x7e7: case 0x7e8: case 0x7ea: case 0x7eb:
    case 0xbb9: case 0xbba: case 0xbbb: case 0xbbc: case 0xbbd: case 0xbbe: case 11000: case 12000:
        return true;
    default:
        return false;
    }
}

// dispatch half of CMC_Behaviour_Entry::run 0x10043b60: the object an entry calls. a target the
// parse bound is called as it is (0x100442b9); else the name is looked up now in the entry's
// container (0x10044538), the "S|F" text whole. factoryOnly: the run takes getRunner(type) with
// no fallback to the object's own runner (vtable 0x64): a target looked up now, and a * target of
// a type up to 0x2710 (0x100444a5)
static Object* resolveTarget(const Entry& e, Ctx& ctx, bool& factoryOnly) {
    factoryOnly = false;
    Container* cont = e.cont;
    if (!cont) return nullptr;
    if (e.kind == Entry::This) {
        // a class instance gets it, else the object the code runs for (null crashes the dll)
        if (cont->type() == objects::TClass) return cont;
        // an expression's operand: getRunner(0xc), the variable runner, on the CMC_Expression
        if (ctx.exprSource) {
            if (objects::strictMode()) objects::strictCrash("CMC_Behaviour_Entry::run 0x10044338 (THIS of an expression, not ported)");
            return nullptr;
        }
        if (!ctx.self && objects::strictMode()) objects::strictCrash("CMC_Behaviour_Entry::run 0x10043b60 (THIS, no object)");
        return ctx.self;
    }
    if (e.kind == Entry::Deref) {
        // "[...]" is the CMC_Expression made at parse time, else the holder bound then; its
        // string value names the target
        const std::string& spec = e.target;
        std::string objName;
        if (e.expr) {
            objName = calculate(*e.expr).toStr();
        } else if (Object* o = liveBound(e.holder, "CMC_Behaviour_Entry::run 0x1004441d (*holder freed)")) {
            // getStringValue converts a variable; anything else is called past its vtable
            if (!o->isVariable() && objects::strictMode()) objects::strictCrash("CMC_Behaviour_Entry::getStringValue 0x10043a40");
            objName = o->value().toStr();
        } else if (Object* v = cont->getVariable(spec)) {
            // no holder at parse: getVariable now (0x1004441d)
            objName = v->value().toStr();
        } else {
            // getStringValue of the null it found
            if (objects::strictMode()) objects::strictCrash("CMC_Behaviour_Entry::getStringValue 0x10043a40 (no variable for *name)");
            Object* o2 = cont->getObject(spec);
            objName = o2 ? o2->value().toStr() : resolveLiteral(spec).toStr();
        }
        Object* o = cont->getObject(objName);
        if (!o) traceMissing("*" + spec + "=" + objName, e.method, ctx);
        // riwc's 0x10053ee0: getRunner(getType) whatever the type
        factoryOnly = o && (o->type() < 0x2711 || engine::game().derefFactoryOnly);
        return o;
    }
    if (e.runnerBound)
        if (Object* o = liveBound(e.bound, "CMC_Behaviour_Entry::run 0x100442b9 (bound target freed)")) return o;
    Object* o = cont->getObject(e.dynTarget ? fillParams(e.target, ctx.params) : e.target);
    if (!o) traceMissing(e.target, e.method, ctx);
    factoryOnly = o != nullptr;
    return o;
}

// CMC_Behaviour_Entry::run 0x10043b60
Value runEntry(const Entry& e, Ctx& ctx, bool tail) {
    // the dll keeps a builtin's name in the method string (+0x74) and leaves +0x5c empty; a
    // "*[...]" target is kept without its brackets (entry ctor 0x1000331e, mid(1, len-1))
    if (objects::dllTraceOn()) {
        std::string t = e.target;
        if (e.kind == Entry::Deref && t.size() >= 2 && t[0] == '[') t = midRange(t, 1, (int)t.size() - 1);
        objects::dllTrace("ent", e.kind == Entry::Builtin ? e.text + "||" + t : e.text + "|" + t + "|" + e.method);
    }
    // web: a long script (an init that makes a hundred objects) gives the browser its frame too, as a long
    // load does; the clock is read every 256 entries only
    static unsigned entries = 0;
    if ((++entries & 255) == 0) platform::maybeYield();
    switch (e.kind) {
    case Entry::Empty: return {};
    case Entry::Literal:
    case Entry::Expression: return runLiteral(e, ctx);
    default: break;
    }
    std::vector<std::string> xtemps;
    // the runner reads them: an expression is calculated by each read (script::Args), never before
    Args args(evalArgs(e, ctx, xtemps));
    // the runner gets the entry's container (+0x3c)
    Container* const callerCont = ctx.cont;
    ctx.cont = e.cont;
    Value result;
    if (e.kind == Entry::Builtin) {
        ctx.tail = tail && xtemps.empty() && e.target == "IF" && ctx.beh && !ctx.beh->hasTemps();
        result = runBuiltin(e.target, args, ctx);
    } else if (bool factoryOnly; Object* o = resolveTarget(e, ctx, factoryOnly)) {
        // a type the factory has no runner for: the dll calls through null
        if (factoryOnly && !factoryHasRunner(o->type()) && objects::strictMode())
            objects::strictCrash("CMC_Behaviour_Entry::run 0x10044538 (getRunner of the type is null)");
        // only a $-named target gets its method filled too
        std::string m = e.dynTarget && e.method.find('$') != std::string::npos ? fillParams(e.method, ctx.params) : e.method;
        static const bool perf = std::getenv("BLOOMOO_PERF") != nullptr;
        if (perf) {
            auto t0 = std::chrono::steady_clock::now();
            result = objects::runMethod(*o, ctx, m, args);
            engine::perfMethod(objects::typeToString(o->type()) + "^" + m,
                               std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        } else {
            ctx.tail = tail && xtemps.empty() && ctx.beh && !ctx.beh->hasTemps() &&
                       (((m == "RUN" || m == "RUNC") && dynamic_cast<Behaviour*>(o)) || (m == "SET" && dynamic_cast<objects::Variable*>(o)));
            result = objects::runMethod(*o, ctx, m, args);
        }
    }
    ctx.cont = callerCont;
    // an xtemp_N is deleted after the call without leaving its container (0x10044873), which
    // then holds freed memory; under the guards it leaves the container
    for (auto& n : xtemps)
        if (e.cont)
            if (Object* o = e.cont->getObject(n)) {
                if (objects::strictMode())
                    objects::strictCrash("CMC_Behaviour_Entry::run 0x10044873 (xtemp_ deleted inside its container)");
                if (e.cont->contains(o)) e.cont->removeObject(o);
            }
    return result;
}

Value runText(const std::string& line, Ctx& ctx) {
    Entry e = parseEntry(line, ctx.cont, ctx.beh);
    Value v = runEntry(e, ctx);
    // a "[...]" line hands back its expression; read here it is calculated (no argument of a
    // run comes through here as one: a filled "[" argument is made an expression before)
    return settle(v);
}

// ---- expressions ------------------------------------------------------------

// CMC_Expression ctor 0x10001776 (body 0x1005a420) + init 0x100062d5: operands and operator
// chars alternate; an operand runs to the next "+-*@%" and keeps extending while its '[' and
// ']' counts differ; init makes each operand a behaviour entry with the expression's "temp"
// behaviour (container the expression's) as its param, so the operands bind now
std::shared_ptr<Expression> makeExpression(const std::string& s, Container* cont) {
    static const std::string opChars = "+-*@%";
    auto x = std::make_shared<Expression>();
    x->cont = cont;
    std::vector<std::string> operands;
    int len = (int)s.size();
    int pos = 0;
    int k = 0;
    while (pos < len) {
        if ((k & 1) == 0) {
            int from = pos - 1;
            int end;
            std::string operand;
            do {
                from++;
                end = -1;
                for (int i = from; i < len; i++)
                    if (opChars.find(s[i]) != std::string::npos) {
                        end = i;
                        break;
                    }
                if (end == -1) end = len;
                operand = midRange(s, pos, end);
                // unbalanced brackets: the dll keeps searching past the end forever
                if (end >= len && countChar(operand, '[') != countChar(operand, ']')) {
                    if (objects::strictMode()) strictHang("CMC_Expression 0x1005a420 (unbalanced [ ])");
                    break;
                }
            } while (countChar(operand, '[') != countChar(operand, ']'));
            operands.push_back(operand);
            pos = end;
        } else {
            // resolveOp 0x100048f9 on the one char
            char c = s[pos];
            x->ops.push_back(c == '+' ? OpAdd : c == '-' ? OpSub : c == '*' ? OpMul : c == '@' ? OpDiv : OpMod);
            pos++;
        }
        k++;
    }
    // +0x78: CMC_Behaviour("", "temp", container), never added to it
    x->temp = std::make_unique<Behaviour>(cont, "temp", "");
    for (auto& o : operands) x->operands.push_back(parseEntry(o, cont, x->temp.get()));
    return x;
}

// CMC_Expression::calculate 0x10059c60 (body 0x10059c60): the first operand's entry runs, then
// per operator the next operand's entry and the fold acc.calculate(rhs, op) (vtable +0xc0). an
// operand that is itself "[...]" comes back from its entry as a CMC_Expression that is
// calculated only inside that fold (convert / calculate, vtable +0xf0; the left side before the
// right): the traced original shows [[A*2]-1] running "[A*2]", "1", then A, 2
Value calculate(const Expression& x) {
    if (x.operands.empty()) {
        if (objects::strictMode()) objects::strictCrash("CMC_Expression::calculate 0x10059c60 (no operand)");
        return {};
    }
    Ctx sub;
    sub.cont = x.cont;
    sub.exprSource = true;
    auto operand = [&](size_t i) {
        Value v = runEntry(x.operands[i], sub);
        v.flow = Flow::None;
        return v;
    };
    Value acc = operand(0);
    for (size_t i = 0; i < x.ops.size(); i++) {
        if (i + 1 >= x.operands.size()) {
            // a trailing operator: the dll reads one entry past the list
            if (objects::strictMode()) objects::strictCrash("CMC_Expression::calculate 0x10059c60 (no right operand)");
            break;
        }
        Value rhs = operand(i + 1);
        acc = settle(acc);
        rhs = settle(rhs);
        if ((acc.isNull() || rhs.isNull()) && objects::strictMode())
            objects::strictCrash("CMC_Expression::calculate 0x10059c60 (null operand)");
        if (acc.type == VType::None) acc = Value::ofStr(acc.s);
        acc = acc.calculate(rhs, x.ops[i]);
    }
    // no operator: the first operand's result as it is, an inner "[...]" uncalculated
    return acc;
}

Value evalExpression(const std::string& s, Ctx& ctx) {
    auto x = makeExpression(s, ctx.cont);
    return settle(calculate(*x));
}

// ---- conditions -------------------------------------------------------------

// CMC_Behaviour::runLine 0x10041eb0 (body 0x10041eb0) for "OBJ^METHOD(args)" in conditions;
// args go through resolveParameters 0x100034ae
static Value runLine(const std::string& line, Ctx& ctx) {
    int p = (int)line.find('(');
    if (!line.empty() && line[0] == '@') {
        // the method name is taken as "".right(1), a ~4GB strncpy
        if (objects::strictMode()) objects::strictCrash("CMC_Behaviour::runLine 0x10041eb0 (@ line)");
        return runText(line, ctx);
    }
    if (p < 0 && objects::strictMode()) objects::strictCrash("CMC_Behaviour::runLine 0x10041eb0 (no '(')");
    Object* o = nullptr;
    std::string head;
    bool dummy = false;
    if (!line.empty() && line[0] == '*') {
        // the object named before '^' holds the target's name
        head = midRange(line, 1, p < 0 ? (int)line.size() : p);
        int first = (int)head.find('^');
        Object* holder = resolveObject(first < 1 ? "" : leftN(head, first), ctx);
        if (!holder) {
            if (objects::strictMode()) objects::strictCrash("CMC_Behaviour::runLine 0x10041eb0 (*holder missing)");
            return {};
        }
        o = ctx.cont ? ctx.cont->getObject(holder->value().toStr()) : nullptr;
        if (!o && objects::strictMode()) objects::strictCrash("CMC_Behaviour::runLine 0x10041eb0 (*target missing)");
    } else {
        head = p < 0 ? line : leftN(line, p);
        int first = (int)head.find('^');
        o = resolveObject(first < 1 ? "" : leftN(head, first), ctx);
        // an object resolveObject does not find: getRunner(0), the dummy runner, and the whole head as the
        // method (rikn 0x10041f6f, riwc 0x10051890, ric 0x1004c0ad); the arguments are still resolved (a
        // nested call in them runs) before the dummy runner's run (vt 0x48) is asked for that name
        dummy = o == nullptr;
    }
    if (!o && !dummy) return {};
    std::string method = dummy ? head : fromIndex(head, (int)head.rfind('^') + 1);
    Args args;
    if (p >= 0) {
        std::string at = allTrim(fromIndex(line, p));
        if (!at.empty()) {
            if (at[0] == '(') at = fromIndex(at, 1);
            if (!at.empty() && at.back() == ')') at.pop_back();
            at = allTrim(at);
            int n = (int)at.size(), depth = 0, start = 0;
            std::string piece;
            for (int i = 0; i < n; i++) {
                char c = at[i];
                if (c == '(') depth++;
                if (c == ')') depth--;
                if (c == ',' && depth == 0) {
                    piece = midRange(at, start, i);
                    start = i + 1;
                }
                if (i == n - 1) piece = midRange(at, start, i + 1);
                if (!piece.empty()) {
                    Value v = resolveParameter(piece, ctx);
                    if (!v.isNull()) args.slots().push_back(v);
                    piece.clear();
                }
            }
        }
    }
    if (dummy) {
        if (!method.empty() && method[0] == '#') {
            // the dummy runner's run(int) (vt 0x44) is not ported: a head starting with '#' names no object
            if (objects::strictMode()) objects::strictCrash("CMC_Behaviour::runLine 0x100420f1 (dummy runner run(int))");
            return {};
        }
        return runBuiltin(method, args, ctx);
    }
    if (!method.empty() && method[0] == '#') {
        // run by id (vtable 0x44): the second char & 0x7f (0x100420e6) through the runner's
        // run(int): a case runs the method of its name, ANIMO's 14 isPaused has none, any other
        // id goes to the run's fallback (CMC_Runner::run 0x1007ee90) or gives null
        int id = (method.size() > 1 ? (unsigned char)method[1] : 0) & 0x7f;
        IdCall c = methodById(o->type(), id);
        if (c.kind == IdCall::Null) return {};
        if (c.kind == IdCall::AnimoIsPaused) {
            if (auto* an = dynamic_cast<objects::Animo*>(o)) return an->isPausedRunner();
            return {};
        }
        if (c.kind != IdCall::Call) {
            if (objects::strictMode()) objects::strictCrash("CMC_Behaviour::runLine 0x100420f1 (a runner whose run(int) is not ported)");
            return {};
        }
        method = c.name;
    }
    if (objects::dllTraceOn()) objects::dllTrace("run", o->name() + "^" + method);
    return objects::runMethod(*o, ctx, method, args);
}

// CMC_Behaviour::resolveParameter 0x10005d1c (body 0x100422e0)
Value resolveParameter(const std::string& in, Ctx& ctx) {
    int caret = (int)in.find('^');
    std::string s = allTrim(in);
    if (s.empty()) return resolveLiteral(s);
    // a new CMC_Expression of the inner text (into globalTrash), returned uncalculated (rikn 0x100422e0, rikwa
    // 0x10042730, riwc 0x10052060, ric 0x1004c5a0): whoever reads it calculates it, a runner's getParameter once per
    // read, a condition's equals / compare once, CMC_Condition::valid's op 7 never
    if (s[0] == '[') return lazyOf(makeExpression(allTrim(midRange(s, 1, (int)s.size() - 1)), ctx.cont));
    if (startsWith(s, "CONV")) return runLine("@" + s, ctx);
    if (caret < 0 || s[0] == '"') {
        char c = s[0];
        if (c != '-' && (c < '0' || c > '9')) {
            // getField's and getObject's result is returned as it is (0x1004251d), no copy
            size_t bar = s.find('|');
            if (bar != std::string::npos) {
                Object* o = ctx.cont ? ctx.cont->getObject(leftN(s, (int)bar)) : nullptr;
                if (auto* st = dynamic_cast<objects::Structure*>(o))
                    if (Object* f = st->field(fromIndex(s, (int)bar + 1))) return varValue(f);
                return {};
            }
            if (ctx.cont)
                if (Object* v = ctx.cont->getVariable(s)) return varValue(v);
        }
        return resolveLiteral(s);
    }
    return runLine(s, ctx);
}

// operator table of CMC_Condition::valid 0x10001c44 (body 0x100504c0), unknown ones compare equal
int conditionOpCode(const std::string& op) {
    if (op == "_") return 1;
    if (op == "!_" || op == "<>") return 2;
    if (op == "<") return 3;
    if (op == "<_") return 4;
    if (op == ">") return 5;
    if (op == ">_") return 6;
    if (op == "?") return 7;
    return 1;
}

// CMC_Condition::valid(cont, a, b, op) 0x1004fe80 (body 0x1004fe80): both sides through
// resolveParameter (with no object, see resolveObject), compared by the left value's type
bool conditionValid(const std::string& a, int op, const std::string& b, Ctx& ctx) {
    Value va = resolveParameter(a, ctx);
    Value vb = resolveParameter(b, ctx);
    if (op >= 1 && op <= 6 && (va.isNull() || vb.isNull()) && objects::strictMode())
        objects::strictCrash("CMC_Condition::valid 0x1004fe80 (null side)");
    // ops 1..6 are the left's equals / compare (vt 0xb4 / 0xb8) of the right: a left expression calculates
    // itself first (CMC_Expression::equals 0x10059b40 / compare 0x10059bd0), then the right is converted to
    // its type (an expression calculated there); a plain left converts the right in its own equals / compare
    if (op >= 1 && op <= 6) va = settle(va);
    if (va.type == VType::None) va = Value::ofStr(va.s);
    switch (op) {
    case 1: return va.equals(vb);
    case 2: return !va.equals(vb);
    case 3: return va.compare(vb) < 0;
    case 4: return va.compare(vb) < 1;
    case 5: return va.compare(vb) > 0;
    case 6: return va.compare(vb) > -1;
    case 7: {
        Object* o = ctx.cont ? ctx.cont->getObject(a) : nullptr;
        return o && objects::typeToString(o->type()) == b;
    }
    default: return false;
    }
}

bool conditionValid(const std::string& a, const std::string& op, const std::string& b, Ctx& ctx) {
    return conditionValid(a, conditionOpCode(op), b, ctx);
}

// CMC_Condition::valid(cont, expr) 0x10050330 (body 0x10050330): the first '\'' (with a '!',
// '<' or '>' before it), else the first '<', '>' or '?'
bool conditionValid(const std::string& s, Ctx& ctx) {
    int p = (int)s.find('\'');
    int cut = 0;
    int op = 1;
    if (p != -1) {
        char before = p > 0 ? s[p - 1] : 0;
        if (before == '!') {
            op = 2;
            cut = 1;
        } else if (before == '<') {
            op = 4;
            cut = 1;
        } else if (before == '>') {
            op = 6;
            cut = 1;
        }
    } else if ((p = (int)s.find('<')) != -1) {
        op = 3;
    } else if ((p = (int)s.find('>')) != -1) {
        op = 5;
    } else if ((p = (int)s.find('?')) != -1) {
        op = 7;
    }
    // no operator: Left(-1) copies ~4GB
    if (p == -1 && objects::strictMode()) objects::strictCrash("CMC_Condition::valid 0x10050330 (no operator)");
    std::string right = fromIndex(s, p + 1);
    std::string left = leftN(s, p - cut);
    return conditionValid(left, op, right, ctx);
}

// ---- builtins ---------------------------------------------------------------

static std::string argStr(script::Args& a, size_t i) { return i < a.size() ? a[i].toStr() : std::string(); }
static int argInt(script::Args& a, size_t i) { return i < a.size() ? a[i].toInt() : 0; }

// tail of @IF 0x10054300 (0x100547c8): a behaviour of that name runs with itself as the object;
// else a "temp" one made from the text (initialised here, unlike LOOP/FOR/WHILE). another kind
// of object gets its +0xa0 slot called: strict mode stops, nothing under the guards
static bool runNamedOrCode(const std::string& s, Ctx& ctx, bool tail) {
    if (s.empty() || !ctx.cont) return false;
    Object* o = ctx.cont->getObject(s);
    if (auto* b = dynamic_cast<Behaviour*>(o)) {
        // a condition's own code can have made temps since the entry looked
        if (tail && ctx.beh && !ctx.beh->hasTemps()) Behaviour::armTail();
        return b->run(b, nullptr, false);
    }
    if (o) {
        // vtable 0xa0(found, 0, 0) at 0x100547ec on whatever it is: an unrelated slot (a
        // container's removeObject, a variable's copy, past CMC_Object's vtable)
        if (objects::strictMode()) objects::strictCrash("@IF 0x100547ec (+0xa0 of a non behaviour)");
        return false;
    }
    Behaviour tmp(ctx.cont, "temp", s);
    tmp.init();
    return tmp.run(&tmp, nullptr, false);
}

// @IF 0x10054300: under four arguments IF(cond, then, else) with cond split on "&&" (else "||");
// the parts are checked in order and the scan stops at the first that equals "|| present";
// else IF(a, op, b, then[, else])
// every argument is read (getParameterString) before anything is tested: under four 0, 1, 2 (0x10054525,
// riwc 0x10069563, ric 0x10064393), else 0, 1, 2, 3 and with more than four 4 (0x1005435c..0x100543ae, riwc
// 0x10069290.., ric 0x100640c0..)
static Value builtinIf(script::Args& a, Ctx& ctx) {
    const bool tail = ctx.tail;
    ctx.tail = false;
    std::string chosen;
    if (a.size() < 4) {
        if (a.size() < 3 && objects::strictMode()) objects::strictCrash("@IF 0x10054300 (argument missing)");
        std::string cond = argStr(a, 0);
        const std::string then = argStr(a, 1), other = argStr(a, 2);
        bool isAnd = cond.find("&&") != std::string::npos;
        bool isOr = cond.find("||") != std::string::npos;
        bool ok;
        if (isAnd || isOr) {
            std::string sep = isAnd ? "&&" : "||";
            std::vector<std::string> parts;
            size_t start = 0, hit;
            while ((hit = cond.find(sep, start)) != std::string::npos) {
                parts.push_back(cond.substr(start, hit - start));
                start = hit + 2;
            }
            parts.push_back(cond.substr(start));
            ok = false;
            for (auto& part : parts) {
                ok = conditionValid(part, ctx);
                if (ok == isOr) break;
            }
        } else {
            ok = conditionValid(cond, ctx);
        }
        chosen = ok ? then : other;
    } else {
        const std::string l = argStr(a, 0), op = argStr(a, 1), r = argStr(a, 2);
        const std::string then = argStr(a, 3), other = argStr(a, 4);
        bool ok = conditionValid(l, op, r, ctx);
        chosen = ok ? then : other;
    }
    bool broke = runNamedOrCode(chosen, ctx, tail);
    return broke ? Value::ofFlow(Flow::Break) : Value{};
}

// @WHILE 0x10054a30: WHILE(a, op, b, code); a behaviour of that name, else a "temp" one that is
// never initialised (so it runs no lines); the run result is tested with >= 0, so a break never
// ends the loop
// the four arguments are read once, in order, at the top (getParameterString 0x10054a68.., riwc 0x10069ac7.., ric
// 0x100648f7..)
static Value builtinWhile(script::Args& a, Ctx& ctx) {
    std::string lhs = argStr(a, 0), op = argStr(a, 1), rhs = argStr(a, 2);
    const std::string codeText = argStr(a, 3);
    std::string code = allTrim(codeText);
    if (!ctx.cont) return {};
    Object* found = ctx.cont->getObject(code);
    Behaviour* b = dynamic_cast<Behaviour*>(found);
    // the found object is used unchecked (0x10054ac3): another kind gets its +0xa0 slot called
    // (0x10054bdf); a behaviour named "temp" is deleted after the loop like the dll's own one
    // (0x10054bf8), while still in its container. guarded: nothing / kept
    if (found && !b) {
        if (!objects::guardsOn()) objects::strictCrash("@WHILE 0x10054a30 (+0xa0 of a non behaviour)");
        return {};
    }
    if (b && b->name() == "temp" && !objects::guardsOn())
        objects::strictCrash("@WHILE 0x10054a30 (deletes the found behaviour named temp)");
    std::unique_ptr<Behaviour> tmp;
    if (!b) {
        tmp = std::make_unique<Behaviour>(ctx.cont, "temp", codeText);
        b = tmp.get();
    }
    while (conditionValid(lhs, op, rhs, ctx)) {
        // an empty body cannot change the condition: the dll spins here
        if (tmp && objects::guardsOn()) break;
        b->run(nullptr, nullptr, false);
    }
    return {};
}

// @LOOP 0x100556f0: LOOP(code, from, count, step); a behaviour of that name, else a "temp" one
// that is never initialised; _I_ is a fresh integer added for the loop, an existing one is taken
// out and put back after; counts down when from is above from + count; a break ends it
// the arguments are read once, at the top, before anything is looked up: getParameterString 0, then
// getParameterInteger 1, 2, 3 (0x10055725..0x10055755, riwc 0x1006a6a7.., ric 0x10065427..)
static Value builtinLoop(script::Args& a, Ctx& ctx) {
    if (!ctx.cont) return {};
    Container* c = ctx.cont;
    const std::string codeText = argStr(a, 0);
    const int startArg = argInt(a, 1), countArg = argInt(a, 2);
    // getParameterInteger 3: an INTEGER variable itself (ric reads it again, see below)
    const Value stepArg = a.size() > 3 ? a[3].convert(VType::Int) : Value::ofInt(0);
    std::string name = allTrim(codeText);
    Object* found = c->getObject(name);
    Behaviour* b = dynamic_cast<Behaviour*>(found);
    // as in @WHILE: another kind of object gets its +0xa0 slot called (0x1005590e), a found
    // behaviour named "temp" is deleted after the loop (0x100559ae). guarded: nothing / kept
    if (found && !b) {
        if (!objects::guardsOn()) objects::strictCrash("@LOOP 0x100556f0 (+0xa0 of a non behaviour)");
        return {};
    }
    if (b && b->name() == "temp" && !objects::guardsOn())
        objects::strictCrash("@LOOP 0x100556f0 (deletes the found behaviour named temp)");
    int start = startArg;
    int end = countArg + start;
    int step = stepArg.i;
    // ric's @LOOP 0x10065400 reads the step's CMC_Integer (getParameterInteger: an INTEGER variable itself) again
    // after every run (getValue 0x10078a80 at 0x1006569e / 0x100656d0), where rikn and riwc (0x1006a873, before
    // the loop) keep the int they read first
    const bool ric = engine::game().loopPutBackRiwcRic;
    auto* stepVar = engine::game().loopStepReread && a.size() > 3 && stepArg.type == VType::Int ? dynamic_cast<Variable*>(stepArg.var) : nullptr;
    auto nextStep = [&] { return stepVar ? stepVar->value().toInt() : step; };
    std::unique_ptr<Behaviour> tmp;
    if (!b) {
        tmp = std::make_unique<Behaviour>(c, "temp", codeText);
        b = tmp.get();
    }
    Object* old = c->getObject("_I_");
    std::unique_ptr<Object> oldOwned;
    if (old) oldOwned = c->removeObject(old);
    auto iv = std::make_unique<Variable>(c, "_I_", VType::Int);
    Variable* ivp = iv.get();
    c->addObject(ivp);
    bool broke = false;
    int spin = 0;
    if (start < end) {
        for (int i = start; i < end; i = objects::addWrap(i, step)) {
            ivp->setRaw(Value::ofInt(i));
            if (b->run(nullptr, nullptr, true)) {
                broke = true;
                break;
            }
            step = nextStep();
            // no step test in the dll (rikn 0x100556f0, riwc 0x1006a927, ric 0x10065400): a step of 0 or below
            // keeps running the body until it breaks. guarded: a million rounds that do not count up end it
            if (step <= 0 && ++spin > 1000000 && objects::guardsOn()) break;
        }
    } else if (start > end) {
        for (int i = start; i > end; i = objects::addWrap(i, step)) {
            ivp->setRaw(Value::ofInt(i));
            if (b->run(nullptr, nullptr, true)) {
                broke = true;
                break;
            }
            step = nextStep();
            if (step >= 0 && ++spin > 1000000 && objects::guardsOn()) break;
        }
    }
    c->removeObject(ivp);
    // ric 0x100656fd, riwc 0x1006a97c: the old _I_ added back to this container whenever there was one (rikn: only
    // when its +0x3c is this container)
    if (old && (old->container() == c || ric)) {
        if (oldOwned) c->adopt(std::move(oldOwned));
        else c->addObject(old);
    }
    return broke ? Value::ofFlow(Flow::Break) : Value{};
}

// @BOOL 0x100550f0, @DOUBLE 0x10055270, @INT 0x100553f0, @STRING 0x10055570
// getParameterString 0, then getParameter 1, both before the name is looked up (0x10055125 / 0x10055133, riwc
// 0x1006a227 / 0x1006a233, ric 0x10064fa7 / 0x10064fb3)
static Value builtinMakeVar(VType t, script::Args& a, Ctx& ctx) {
    if (!ctx.cont) return {};
    std::string name = argStr(a, 0);
    const Value init = a.size() > 1 ? a[1].get() : Value{};
    if (ctx.cont->getObject(name)) return {};
    auto v = std::make_unique<Variable>(ctx.cont, name, t);
    if (a.size() > 1) v->set(init);
    v->temp = true;
    Variable* vp = v.get();
    ctx.cont->adopt(std::move(v));
    if (ctx.beh) ctx.beh->addTemp(vp);
    Value r = Value::ofInt(0).convert(t);
    if (a.size() > 1) r = init.convert(t);
    return r;
}

// @RETURN 0x10054d20
// looks up, removes and adds __RETURN__ in container->getScene() (vtable +0x38 at 0x10054d59 /
// 0x10054eb4 / 0x10054ec7): the container itself for a scene, the scene loaded last for an
// episode or the application, for a class or an instance the container its definition was made
// in (Container::sceneRef): a class method's __RETURN__ lands in the scene.
// riwc 0x10069d30 = ric 0x10064ab0 (masked the same, the vt 0x90 / 0x8c slot aside) do the same as N: their runner
// vt 0x40 is getParameterString too (riwc 0x10099390 at vtable +0x40, getParameter 0x10099290 at +0x30, which
// getParameterString calls as vt 0x30; ric 0x100914b0 / 0x100913b0 alike), and 0x10067010 is CMC_Object::getType's
// mov eax, [ecx + 0x20] (N 0x100759d0): the type of the converted CMC_String, always 2
static Value builtinReturn(script::Args& a, Ctx& ctx) {
    if (!ctx.cont) return {};
    Container* sc = ctx.cont->sceneRef() ? ctx.cont->sceneRef() : ctx.cont;
    if (Object* old = sc->getObject("__RETURN__")) {
        if (Container* oc = old->container()) oc->removeObject(old);
    }
    // the argument is read with getParameterString, so the result is always a string
    Value v = Value::ofStr(a.empty() ? std::string() : a[0].toStr());
    // the switch 0x10054da7 on its getType - 1 (port-rikn): case 2 a new CMC_String named __RETURN__ given
    // the value (vt 0xa0); cases 1 (0x10054e29, CMC_Integer), 3 (0x10054db0, CMC_Bool) and 4 (0x10054ded,
    // CMC_Double) make that type instead (the seeds 0x10054e12 / 0x10054e4a / 0x10054e82 are their tails). a
    // CMC_String's type is always 2, so they are never taken
    VType t = v.type == VType::Int ? VType::Int
              : v.type == VType::Dbl ? VType::Dbl
              : v.type == VType::Bool ? VType::Bool
                                      : VType::Str;
    auto r = std::make_unique<Variable>(sc, "__RETURN__", t);
    r->setRaw(t == VType::Str ? v : v.convert(t));
    sc->adopt(std::move(r));
    return v;
}

// dummy runner dispatch 0x100568c0, names from 0x10053790
// @FOR 0x10055b00: FOR(var, code, from, count, step); the integer variable takes each value,
// a behaviour of that name (or a never initialised "temp" one) runs with its condition; counts
// down when from is above from + count; a break ends it and breaks the caller too
static Value builtinFor(script::Args& a, Ctx& ctx) {
    if (!ctx.cont) return {};
    Container* c = ctx.cont;
    // all five read at the top (0x10055b35..0x10055b71): getParameterInteger 0 (an integer variable itself, anything
    // else a converted copy), getParameterString 1, getParameterInteger 2, 3, 4
    const Value first = a.size() > 0 ? a[0].convert(VType::Int) : Value{};
    Object* var = first.type == VType::Int ? first.var : nullptr;
    const std::string codeText = argStr(a, 1);
    const int fromArg = argInt(a, 2), countArg = argInt(a, 3), stepArg = argInt(a, 4);
    std::string name = allTrim(codeText);
    Object* found = c->getObject(name);
    Behaviour* b = dynamic_cast<Behaviour*>(found);
    // the found object is used as it is (0x10055c9a): another kind gets its +0xa0 slot called;
    // a found behaviour named "temp" is deleted after the loop (0x10055d45) while still in its
    // container. guarded: nothing / kept
    if (found && !b) {
        if (objects::strictMode()) objects::strictCrash("@FOR 0x10055b00 (+0xa0 of a non behaviour)");
        return {};
    }
    if (b && b->name() == "temp" && objects::strictMode())
        objects::strictCrash("@FOR 0x10055b00 (deletes the found behaviour named temp)");
    int from = fromArg;
    int end = countArg + from;
    int step = stepArg;
    std::unique_ptr<Behaviour> tmp;
    if (!b) {
        tmp = std::make_unique<Behaviour>(c, "temp", codeText);
        b = tmp.get();
    }
    auto set = [&](int i) {
        // CMC_Integer::setValue 0x10003ca6: the value, then the change notification
        if (auto* v = dynamic_cast<objects::Variable*>(var)) v->set(Value::ofInt(i));
    };
    bool broke = false;
    int spin = 0;
    if (from < end) {
        for (int i = from; i < end; i = objects::addWrap(i, step)) {
            set(i);
            if (b->run(nullptr, nullptr, true)) {
                broke = true;
                break;
            }
            // no step test in the dll (rikn 0x10055b00): the body runs until it breaks. guarded: a million
            // rounds that do not count up end it
            if (step <= 0 && ++spin > 1000000 && objects::guardsOn()) break;
        }
    } else if (from > end) {
        for (int i = from; i > end; i = objects::addWrap(i, step)) {
            set(i);
            if (b->run(nullptr, nullptr, true)) {
                broke = true;
                break;
            }
            if (step >= 0 && ++spin > 1000000 && objects::guardsOn()) break;
        }
    }
    return broke ? Value::ofFlow(Flow::Break) : Value{};
}

// @RUNONTIMER 0x10055eb0: RUNONTIMER(interval, count, code, finish, params...). the code is the
// getCode of the object the third argument names (0x1005604d), else the text itself; the dll
// then runs CXString::replace on it (0x10056104) with two strings it builds of length 1 and
// capacity 0x24 / 0x26 whose one char it never writes (0x100560b6..0x100560f2): a read of
// uninitialised heap. the finish is the object the fourth names, else, for a text that is not
// empty, a timer_<rand> behaviour of that text (0x10056135); then the running copy, another
// timer_<rand> of the code. both are made with the (code, name, container) ctor 0x10040da0 and
// added, never initialised, so they have no lines and run nothing (CMC_Behaviour::run needs
// +0x70). $1 is the round ("0" first), the fifth argument on follows; returns the copy's name
static Value builtinRunOnTimer(script::Args& a, Ctx& ctx) {
    if (!ctx.cont) return {};
    Container* c = ctx.cont;
    int interval = argInt(a, 0), count = argInt(a, 1);
    std::string codeArg = argStr(a, 2), finArg = argStr(a, 3);
    Object* codeObj = c->getObject(codeArg);
    Object* finObj = c->getObject(finArg);
    auto* beh = dynamic_cast<Behaviour*>(codeObj);
    if (codeObj && !beh && objects::strictMode()) objects::strictCrash("@RUNONTIMER 0x1005604d (getCode of a non behaviour)");
    std::string code = beh ? beh->code() : codeArg;
    if (objects::strictMode()) objects::strictCrash("@RUNONTIMER 0x10056104 (replace with uninitialised strings)");
    Behaviour* fin = dynamic_cast<Behaviour*>(finObj);
    // a found object of another kind is the finish as it is: onTimer calls its +0xa0
    if (finObj && !fin && objects::strictMode()) objects::strictCrash("@RUNONTIMER 0x10056135 (a finish that is no behaviour)");
    if (!finObj && !finArg.empty())
        fin = static_cast<Behaviour*>(c->adopt(std::make_unique<Behaviour>(c, "timer_" + std::to_string(objects::crtRand()), finArg)));
    std::vector<std::string> params{"0"};
    for (size_t i = 4; i < a.size(); i++) params.push_back(a[i].toStr());
    std::string name = "timer_" + std::to_string(objects::crtRand());
    auto* tp = static_cast<Behaviour*>(c->adopt(std::make_unique<Behaviour>(c, name, code)));
    tp->runOnTimer(interval, count, std::move(params), fin);
    return Value::ofStr(name);
}

// @CREATE 0x10056510: CREATE(type, name) for ANIMO, IMAGE, SOUND and BUTTON (exact compares):
// the (container) ctor, setName, addObject (vtable 0xa4) and nothing else: no element, no
// initializeBehaviours, no init. the null element form of each is that bare object
static Value builtinCreate(script::Args& a, Ctx& ctx) {
    if (!ctx.cont) return {};
    Container* c = ctx.cont;
    std::string type = argStr(a, 0), name = argStr(a, 1);
    std::unique_ptr<Object> o;
    if (type == "ANIMO") o = std::make_unique<objects::Animo>(c, nullptr);
    else if (type == "IMAGE") o = std::make_unique<objects::Image>(c, nullptr);
    else if (type == "SOUND") o = std::make_unique<objects::Sound>(c, nullptr);
    // N 0x1005671c: CMC_Button(container) 0x10046540, no CButton and no hotspot (CREATEOBJECT
    // makes the one with a CButton)
    else if (type == "BUTTON") o = std::make_unique<objects::Button>(c, objects::Button::Bare{});
    if (!o) return {};
    o->setName(name);
    c->adopt(std::move(o));
    return {};
}

// @GETAPPLICATIONNAME 0x10056810: the name of container +0x5c (the window) -> +0x18 (the
// CApplication, SetApplicationInterface 0x10101200) -> +0x4c (its CMC_Application,
// getMCApplicationIfc 0x1000f9d0). every container here hangs below the application; without
// one (a lone container) the root of the chain answers
static Value builtinApplicationName(Ctx& ctx) {
    Container* r = ctx.cont;
    for (Container* c = ctx.cont; c; c = c->parent()) {
        if (c->type() == objects::TApplication) return Value::ofStr(c->name());
        r = c;
    }
    return Value::ofStr(r ? r->name() : "");
}

// @GETCURRENTSCENE 0x10056850: the name of container->getScene() (vtable 0x38): +0x3c, which for
// an episode or the application is the scene its last scene initialize set, for a class or an
// instance the container its definition was made in (Container::sceneRef); whatever that is
static Value builtinCurrentScene(Ctx& ctx) {
    if (!ctx.cont) return Value::ofStr("");
    Container* sc = ctx.cont->sceneRef() ? ctx.cont->sceneRef() : ctx.cont;
    return Value::ofStr(sc->name());
}

Value runBuiltin(const std::string& name, script::Args& args, Ctx& ctx) {
    if (name == "IF") return builtinIf(args, ctx);
    if (name == "WHILE") return builtinWhile(args, ctx);
    if (name == "LOOP") return builtinLoop(args, ctx);
    if (name == "INT") return builtinMakeVar(VType::Int, args, ctx);
    if (name == "STRING") return builtinMakeVar(VType::Str, args, ctx);
    if (name == "BOOL") return builtinMakeVar(VType::Bool, args, ctx);
    if (name == "DOUBLE") return builtinMakeVar(VType::Dbl, args, ctx);
    if (name == "RETURN") return builtinReturn(args, ctx);
    if (name == "BREAK") return Value::ofFlow(Flow::Break);
    if (name == "ONEBREAK") return Value::ofFlow(Flow::OneBreak);
    if (name == "CONTINUE") return Value::ofFlow(Flow::Continue);
    // riwc's and ric's dummy runner (the same prepareMthHashSet, riwc 0x10067d90 / ric 0x10062bd0) has no FOR: no id,
    // the run's default (riwc 0x10069000, ric 0x10063e40) hands back null, nothing runs
    if (name == "FOR") return engine::game().builtinNoFor ? Value{} : builtinFor(args, ctx);
    if (name == "RUNONTIMER") return builtinRunOnTimer(args, ctx);
    if (name == "CREATE") return builtinCreate(args, ctx);
    // @VALUE 0x10055e10: the object of that name itself
    if (name == "VALUE") return objectValue(ctx.cont ? ctx.cont->getObject(argStr(args, 0)) : nullptr);
    if (name == "GETAPPLICATIONNAME") return builtinApplicationName(ctx);
    if (name == "GETCURRENTSCENE") return builtinCurrentScene(ctx);
    if (name == "MSGBOX") return {};  // case 6 of 0x100568c0: nothing
    if (name == "CONV") {
        // @CONV 0x10054f90: a fresh variable of the named type set from the first argument;
        // any other type name leaves the dll calling through a null object
        // getParameter 0, then getParameterString 1 (0x10054fc4 / 0x10054fd2, riwc 0x1006a126 / 0x1006a132, ric
        // 0x10064ea6 / 0x10064eb2)
        const Value v0 = args.empty() ? Value{} : args[0].get();
        std::string t = argStr(args, 1);
        VType vt = t == "STRING" ? VType::Str : t == "INTEGER" ? VType::Int : t == "BOOL" ? VType::Bool
                 : t == "DOUBLE" ? VType::Dbl : VType::None;
        if (vt == VType::None) {
            if (objects::strictMode()) objects::strictCrash("@CONV 0x10054f90 (unknown type)");
            return {};
        }
        return v0.convert(vt);
    }
    return {};
}

}
