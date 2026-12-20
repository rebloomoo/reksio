#include "objects/condition.h"

#include "objects/archive.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "engine/game.h"
#include "script/cnv.h"
#include "script/interp_riu_risp.h"
#include "script/interp_risp.h"

namespace bloomoo::objects {

using namespace script;

// ---- CMC_BasicCondition ---------------------------------------------------------

BasicCondition::BasicCondition(Container* c, const CnvElement* e, int type) : Object(c, e ? e->name : "temp", type) {
    if (!e) return;
    initHandlers(c, e);
    // CMC_Object::getSingleBehaviour(name, 0) 0x10078020: element 0 only when the list's count
    // is not above 0 (0x100780b7, JG to null): null for a list with an entry, and element 0 of
    // an empty one is read past its end. so +0x48 / +0x4c are null and never run
    auto keep = [this](const char* sig, bool& has, Handler& h) {
        (void)h;
        has = false;
        auto it = handlers_.find(sig);
        if (it != handlers_.end() && it->second.empty() && strictMode())
            strictCrash("CMC_Object::getSingleBehaviour 0x10078020 (element 0 of an empty list)");
    };
    if (engine::game().behaviourPairs) {
        // riwc 0x1004fd00 / ric 0x1004a070 / risp 0x10029e60: +0x48 / +0x4c (riu 0x1003c9f0: +0x38 / +0x3c) are
        // getBehaviour (riwc 0x1008d300, riu 0x1005f5d0) of the two names, the signal's pair itself
        auto pair = [this](const char* sig, bool& has, Handler& h) {
            auto it = handlers_.find(sig);
            has = it != handlers_.end() && !it->second.empty();
            if (has) h = it->second.front();
        };
        pair("ONRUNTIMESUCCESS", hasSuccess_, success_);
        pair("ONRUNTIMEFAILED", hasFailed_, failed_);
        return;
    }
    keep("ONRUNTIMESUCCESS", hasSuccess_, success_);
    keep("ONRUNTIMEFAILED", hasFailed_, failed_);
}

// tail of valid(bool) 0x1000370b / 0x10003210: (**(triple+0x10)+0xa0)(this, triple+0x14, 1). the pair dlls test
// the kept pair alone and call its behaviour's run (riwc +0x20 vt 0x90, ric vt 0x8c, riu +0x18 vt 0x60, risp +0x38
// vt 0x3c) whatever it holds: fn names that read
void BasicCondition::fire(bool ok, const char* fn) {
    Handler& h = ok ? success_ : failed_;
    if (!(ok ? hasSuccess_ : hasFailed_)) return;
    const char* bad = !h.obj ? " (the vtable of a null behaviour)"
                      : !Object::alive(h.obj, h.objUid) ? " (the vtable of a freed behaviour)"
                      : !h.beh ? " (run's slot of a non behaviour)" : nullptr;
    if (bad) {
        if (strictMode()) strictCrash((std::string(fn) + bad).c_str());
        return;
    }
    h.beh->run(this, h.hasParams ? &h.params : nullptr, true);
}

// CMC_BasicCondition_Runner::run 0x100073d8, check 0x10003332
Value BasicCondition::call(Ctx& ctx, const std::string& m, script::Args& a) {
    if (m == "CHECK" || m == "BREAK" || m == "ONE_BREAK") {
        // the argument says whether the runtime signals fire, true without one
        bool signals = a.empty() ? true : a[0].toBool();
        bool ok = valid(signals);
        if (m == "CHECK") return Value::ofBool(ok);
        // a passing condition ends the calling behaviour: -1 break, -2 one break
        if (!ok) return {};
        return Value::ofFlow(m == "BREAK" ? Flow::Break : Flow::OneBreak);
    }
    return Object::call(ctx, m, a);
}

// ---- CMC_Condition --------------------------------------------------------------

// CMC_Condition::resolveCondition 0x10006523 (N 0x1004f650 / W 0x1004fad0): CXString::equals
// 0x10002473, an inlined strcmp, so exact (case sensitive) names; 1 when none fits
static int conditionOperator(const std::string& op) {
    if (op == "EQUAL") return 1;
    if (op == "NOTEQUAL") return 2;
    if (op == "LESS") return 3;
    if (op == "LESSEQUAL") return 4;
    if (op == "GREATER") return 5;
    if (op == "GREATEREQUAL") return 6;
    // risp's CMC_Condition(scene, element) 0x1002ee20 tests the six above with equalsIgnoreCase (the loader upper-cased
    // the value already) and keeps 1 for any other, INSTANCEOF too
    if (op == "INSTANCEOF" && !engine::game().conditionNoInstanceOf) return 7;
    return 1;
}

Condition::Condition(Container* c, const CnvElement* e) : BasicCondition(c, e, TCondition) {
    if (e) {
        op = e->get("OPERATOR");
        operand1 = e->get("OPERAND1");
        operand2 = e->get("OPERAND2");
    }
    opCode = conditionOperator(op);
    // +0x50: new CMC_Behaviour(container, "", "temp"), never added to the container
    temp_ = std::make_unique<Behaviour>(c, "temp", "");
}

Condition::~Condition() = default;

BasicCondition::BasicCondition(std::string name, int type) : Object(nullptr, std::move(name), type) {}

Condition::Condition(Container*) : BasicCondition("temp", TCondition) { unwritten_ = true; }

void Condition::init() {
    Object::init();
    // riu: no entries, valid resolves the operand texts each time
    if (engine::game().lineInterp) return;
    if (unwritten_) {
        // the entries are built with +0x50 the heap left
        if (strictMode()) strictCrash("CMC_Condition::init 0x100501a0 (+0x50 never written)");
        return;
    }
    // CMC_Behaviour_Entry(operand, temp behaviour) for both operands
    e1_ = std::make_unique<Entry>(parseEntry(operand1, container_, temp_.get()));
    e2_ = std::make_unique<Entry>(parseEntry(operand2, container_, temp_.get()));
}

// the temp behaviour and both entries go; a CHECK after this runs the null entries (valid's
// strictCrash below)
void Condition::done() {
    // the delete of the heap's +0x50..+0x58
    if (unwritten_ && strictMode()) strictCrash("CMC_Condition::done 0x100502c0 (+0x50 never written)");
    unwritten_ = false;
    temp_.reset();
    e1_.reset();
    e2_.reset();
    Object::done();
}

// an expression read for its value (its equals / compare 0x10059b40 / 0x10059bd0 calculate first)
static Value settled(Value v) {
    while (v.lazy) v = v.lazy->riu ? v.lazy->riu() : calculate(*v.lazy->expr);
    return v;
}

// the dll's type of an entry's result: the object's own for a non-variable, else the variable's
static int typeOf(const Value& v) { return v.obj ? v.obj->type() : v.lazy ? (int)TExpression : (int)v.type; }

// CMC_Condition::valid(bool) 0x1004fc50 (body 0x1004fc50): both entries run with no object and
// no params; a null side compares nothing. when neither is an expression and their types differ
// the right one is converted to the left's type (vtable 0xbc) and a failed convert returns false
// at once, no signal and no flush. an expression on either side skips the convert and calculates
// itself inside its equals / compare (or the left's convert of it)
bool Condition::valid(bool signals) {
    if (engine::game().lineInterp) return validRiu(signals);
    bool ok = false;
    if (!e1_ || !e2_) {
        // valid before init runs CMC_Behaviour_Entry::run on a null entry
        if (strictMode()) strictCrash("CMC_Condition::valid 0x1004fc50");
    } else {
        Ctx ctx;
        ctx.cont = container_;
        ctx.beh = temp_.get();
        Value a = runEntry(*e1_, ctx);
        Value b = runEntry(*e2_, ctx);
        if (!a.isNull() && !b.isNull() && !a.isFlow() && !b.isFlow()) {
            int ta = typeOf(a), tb = typeOf(b);
            if (ta != TExpression && tb != TExpression && ta != tb) {
                // a non-variable right side is called past its vtable
                if (b.obj && strictMode()) strictCrash("CMC_Condition::valid 0x1004fcc7 (convert of a non variable)");
                b = ta >= (int)VType::Int && ta <= (int)VType::Dbl ? b.convert((VType)ta) : Value{};
                if (b.isNull()) return false;
            }
            // equals / compare of a non-variable left side: past its vtable
            if (a.obj && strictMode()) strictCrash("CMC_Condition::valid 0x1004fd02 (equals of a non variable)");
            a = settled(a);
            switch (opCode) {
            case 1: ok = a.equals(b); break;
            case 2: ok = !a.equals(b); break;
            case 3: ok = a.compare(b) < 0; break;
            case 4: ok = a.compare(b) < 1; break;
            case 5: ok = a.compare(b) > 0; break;
            case 6: ok = a.compare(b) > -1; break;
            default: break;  // INSTANCEOF has no case: false
            }
        }
    }
    if (signals) fire(ok, "CMC_Condition::valid 0x100633ed");
    return ok;
}

// riu's CMC_Condition::valid(bool) 0x10047570: both operands through the static resolveParameter (the condition as
// the object); when neither is an EXPRESSION (0xc) and their types differ the right one is converted to the left's
// type (vt 0x7c) and a null convert answers false at once, no flush, no signal. ops 1..6 (INSTANCEOF has no case:
// false), then the signal of the outcome
bool Condition::validRiu(bool signals) {
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    Value a = resolveParameterRiu(container_, this, operand1, true);
    Value b = resolveParameterRiu(container_, this, operand2, true);
#else
    // no riu in this build: lineInterp (riu's row) never runs this
    Value a, b;
#endif
    bool ok = false;
    if (!a.isNull() && !b.isNull()) {
        int ta = a.obj ? a.obj->type() : a.lazy ? (int)TExpression : (int)a.type;
        int tb = b.obj ? b.obj->type() : b.lazy ? (int)TExpression : (int)b.type;
        if (ta != TExpression && tb != TExpression && ta != tb) {
            if (b.obj && strictMode()) strictCrash("CMC_Condition::valid 0x10047570 (convert of a non variable)");
            b = ta >= (int)VType::Int && ta <= (int)VType::Dbl ? b.convert((VType)ta) : Value{};
            if (b.isNull()) return false;
        }
        if (a.obj && strictMode()) strictCrash("CMC_Condition::valid 0x10047570 (equals of a non variable)");
#if defined(BLOOMOO_HAS_risp)
        // risp: an expression on the left compares through CMC_Expression::compare 0x100314d0
        if (auto* r = engine::game().lineInterpRisp; r && a.lazy && opCode >= 3 && opCode <= 6) {
            int c = r->expressionCompare(a, b);
            ok = opCode == 3 ? c < 0 : opCode == 4 ? c < 1 : opCode == 5 ? c > 0 : c > -1;
            if (signals) fire(ok, "CMC_Condition::valid 0x1004777c");
            return ok;
        }
#endif
        a = settled(a);
        switch (opCode) {
        case 1: ok = a.equals(b); break;
        case 2: ok = !a.equals(b); break;
        case 3: ok = a.compare(b) < 0; break;
        case 4: ok = a.compare(b) < 1; break;
        case 5: ok = a.compare(b) > 0; break;
        case 6: ok = a.compare(b) > -1; break;
        default: break;
        }
    }
    if (signals) fire(ok, "CMC_Condition::valid 0x1004777c");
    return ok;
}

// ---- CMC_ComplexCondition -------------------------------------------------------

// both serializes: unreachable in RiKN/RiKwA (vt 0x98 runs only from CMC_Scene::serialize under
// STOREBINARY, no ^STOREBINARY( in either game, and no CONDITION / COMPLEXCONDITION element)
static void conditionStrings(XArchive& ar, std::string& a, std::string& b, std::string& c) {
    if (ar.storing) {
        ar.putString(a);
        ar.putString(b);
        ar.putString(c);
        return;
    }
    ar.getString(a);
    ar.getString(b);
    ar.getString(c);
}

void Condition::archive(XArchive& ar) {
    serializeBase(ar);
    conditionStrings(ar, operand1, operand2, op);
    if (!ar.storing) opCode = conditionOperator(op);
}

void ComplexCondition::archive(XArchive& ar) {
    serializeBase(ar);
    conditionStrings(ar, cond1, cond2, op);
    if (ar.storing) return;
    if (op == "AND") opCode = 1;
    if (op == "OR") opCode = 2;
}

ComplexCondition::ComplexCondition(Container*) : BasicCondition("temp", TComplexCondition) {}

ComplexCondition::ComplexCondition(Container* c, const CnvElement* e) : BasicCondition(c, e, TComplexCondition) {
    if (e) {
        op = e->get("OPERATOR");
        cond1 = e->get("CONDITION1");
        cond2 = e->get("CONDITION2");
    }
    // resolveOperator 0x10002c39
    if (op == "AND") opCode = 1;
    if (op == "OR") opCode = 2;
}

// vtable 0xa0 with signals on of a found object; 1 true, 0 false. anything but a condition is
// called through an unrelated slot 0xa0
static int subValid(Object* o) {
    auto* c = dynamic_cast<BasicCondition*>(o);
    if (!c) {
        if (strictMode()) strictCrash("CMC_ComplexCondition::valid 0x1004f4d2 (+0xa0 of a non condition)");
        return 0;
    }
    return c->valid(true) ? 1 : 0;
}

// CMC_ComplexCondition::valid 0x10003210 (body 0x1004f490): both objects are looked up first, and
// either missing answers false with no signal; then AND / OR short-circuit (the ctor's +0x8c is 1
// and resolveOperator only sets 1 or 2), then the signals
bool ComplexCondition::valid(bool signals) {
    // riu 0x10046820: CMC_Scene::getObject, the table and the parents, no "_0"
    const bool riu = engine::game().lineInterp;
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    Object* o1 = container_ ? riu ? sceneGetObjectRiu(container_, cond1) : container_->getObject(cond1) : nullptr;
    Object* o2 = container_ ? riu ? sceneGetObjectRiu(container_, cond2) : container_->getObject(cond2) : nullptr;
#else
    (void)riu;
    Object* o1 = container_ ? container_->getObject(cond1) : nullptr;
    Object* o2 = container_ ? container_->getObject(cond2) : nullptr;
#endif
    if (!o1 || !o2) return false;
    bool ok = false;
    if (opCode == 1) ok = subValid(o1) && subValid(o2);
    else if (opCode == 2) ok = subValid(o1) || subValid(o2);
    if (signals) fire(ok, "CMC_ComplexCondition::valid 0x1006226b");
    return ok;
}

// ---- EXPRESSION -------------------------------------------------------------------

int ExpressionObject::resolveOp(const std::string& op) {
    if (op == "+" || op == "ADD") return OpAdd;
    if (op == "-" || op == "SUB") return OpSub;
    if (op == "*" || op == "MUL") return OpMul;
    if (op == "@" || op == "DIV") return OpDiv;
    if (op == "%" || op == "MOD") return OpMod;
    return (int)engine::game().cxStringVtable;
}

// CMC_Variable(container, element, 0xc) N 0x10099fb0: CMC_Object, +0x48 -1, +0x4c TOINI, +0x4d TOINI
// or NETNOTIFY, initializeBehaviours; then +0x50 0, the two CXStrings, +0x7c 1, OPERAND1, OPERAND2,
// OPERATOR read, +0x54 a CXArray(0x65, 0.75) of [CXString(OPERAND1), CInteger(resolveOp(OPERATOR)),
// CXString(OPERAND2)], +0x78 a CMC_Behaviour("", "temp") of the container, never added to it
ExpressionObject::ExpressionObject(Container* c, const CnvElement* e) : Object(c, e ? e->name : "", TExpression) {
    if (e) {
        toIni = e->getBool("TOINI");
        netNotify = toIni || e->getBool("NETNOTIFY");
        initHandlers(c, e);
        operand1 = e->get("OPERAND1");
        operand2 = e->get("OPERAND2");
        opText = e->get("OPERATOR");
    }
    opCode = resolveOp(opText);
    // riu's CMC_Expression(scene, element) 0x1004c780: +0x5c from OPERATOR by CXString::equals against ADD SUB MUL
    // DIV MOD (0x100f2a28 / 0x100f295c / 0x100f2950 / 0x100f2944 / 0x100f2e18), 1 when none; no "+"-style names
    if (engine::game().lineInterp) {
        static const char* const kOps[] = {"ADD", "SUB", "MUL", "DIV", "MOD"};
        opCode = OpAdd;
        for (int i = 0; i < 5; i++)
            if (opText == kOps[i]) opCode = i + 1;
    }
    expr = std::make_shared<script::Expression>();
    expr->cont = c;
    expr->temp = std::make_unique<Behaviour>(c, "temp", "");
    expr->ops.push_back(opCode);
}

std::unique_ptr<ExpressionObject> ExpressionObject::plain(Container* c) {
    auto x = std::make_unique<ExpressionObject>(c, nullptr);
    x->setName("temp");
    x->opCode = 0;
    x->expr->ops.clear();
    x->Object::init();
    x->initDone_ = true;
    return x;
}

// ~CMC_Expression N 0x100599c0: every +0x54 element (texts and entries alike), the array, +0x78
ExpressionObject::~ExpressionObject() = default;

void ExpressionObject::init() {
    Object::init();
    // riu's CMC_Expression keeps OPERAND1 / OPERAND2 as texts (+0x44 / +0x50) and resolves them at each calculate
    if (engine::game().lineInterp) {
        initDone_ = true;
        return;
    }
    if (initDone_) {
        // a second init makes entries of the entries in the even slots: CMC_Behaviour_Entry's ctor
        // reads an entry as a CXString
        if (strictMode()) strictCrash("CMC_Expression::init 0x10059ff0 (the slots are entries already)");
        return;
    }
    initDone_ = true;
    expr->operands.push_back(script::parseEntry(operand1, container_, expr->temp.get()));
    expr->operands.push_back(script::parseEntry(operand2, container_, expr->temp.get()));
}

// calculate 0x10059c60 (vt 0xf0): before init the even slots are CXStrings, run as entries
Value ExpressionObject::value() const {
    // riu's calculate 0x1004d330: CMC_Behaviour::resolveParameter (the static one, the expression as the object) of
    // each operand text, then the first's calculate (vt 0x80) with the second and +0x5c, into +0x40
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    if (engine::game().lineInterp)
        return script::expressionOperandsRiu(container_, const_cast<ExpressionObject*>(this), operand1, operand2, opCode);
#endif
    if (!initDone_) {
        if (strictMode()) strictCrash("CMC_Expression::calculate 0x10059c60 (the operands are no entries before init)");
        return {};
    }
    Value v = script::calculate(*expr);
    while (v.lazy) v = v.lazy->riu ? v.lazy->riu() : script::calculate(*v.lazy->expr);
    v.flow = Flow::None;
    return v;
}

void ExpressionObject::archive(XArchive& ar) {
    serializeBase(ar);
    uint8_t ini = toIni ? 1 : 0, nn = netNotify ? 1 : 0;
    if (ar.storing) {
        ar.putBool(ini);
        ar.putBool(nn);
        return;
    }
    ar.getBool(ini);
    ar.getBool(nn);
    toIni = ini != 0;
    netNotify = nn != 0;
}

// CMC_Variable_Runner::run N 0x1009e290 on a type 0xc receiver: the methods that only make vcalls get
// CMC_Expression's slots (the RETs, calculate); the ones that test getType have no 0xc branch; the
// ones that read or write the receiver as a CMC_Integer / CMC_Double take its +0x50, the result
// pointer, and overwrite it (a later calculate flushes the forged pointer)
Value ExpressionObject::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    auto need = [&](size_t n, const char* fn) {
        if (a.size() >= n) return true;
        if (strictMode()) strictCrash(fn);
        return false;
    };
    // set 0x1009a890: argc > 0 and a parameter object, then vt 0xa0, a RET
    if (m == "SET") return {};
    // get 0x1009a8c0: no arm for 0xc, the receiver itself handed back
    if (m == "GET") {
        Value v = value();
        v.var = this;
        return v;
    }
    // add 0x1009aba0: vt 0xc0 calculate(arg, 1) (0x10059d30: calculate, then the result's), vt 0xa0
    // set (RET), a copy of the sum returned
    if (m == "ADD") {
        if (!need(1, "CMC_Variable_Runner::add 0x1009aba0")) return {};
        return value().calculate(a[0], OpAdd);
    }
    // sub 0x1009ac50 (not a STRING), mul, div, mod: set(calculate(arg, op)), null
    if (m == "SUB" || m == "MUL" || m == "DIV" || m == "MOD") {
        if (!need(1, "CMC_Variable_Runner::sub / mul / div / mod")) return {};
        (void)value().calculate(a[0], m == "SUB" ? OpSub : m == "MUL" ? OpMul : m == "DIV" ? OpDiv : OpMod);
        return {};
    }
    // vt 0xac inc, 0xb0 dec, 0xa4 clear, 0xa8 swap (the raw vector, no getParameter), 0xd0 resetINI:
    // RETs. setDefault 0x1009aee0: getParameter(0), vt 0xcc, a RET
    if (m == "INC" || m == "DEC" || m == "CLEAR" || m == "SWITCH" || m == "RESETINI") return {};
    if (m == "SETDEFAULT") {
        need(1, "CMC_Runner::getParameter 0x1007e540 (SETDEFAULT)");
        return {};
    }
    // the getType arms: STRING only (lower, upper, find, cut, replaceAt, insertAt, replace), DOUBLE
    // only (log, round), INTEGER / DOUBLE (clamp, power, length): no 0xc arm, null
    if (m == "LOWER" || m == "UPPER" || m == "FIND" || m == "CUT" || m == "REPLACEAT" || m == "INSERTAT" ||
        m == "REPLACE" || m == "LOG" || m == "ROUND" || m == "CLAMP" || m == "POWER" || m == "LENGTH")
        return {};
    // isUpperLetter 0x1009c640: a bool, false for any other type
    if (m == "ISUPPERLETTER") return Value::ofBool(false);
    // random 0x1009b3d0 (stored only into an INTEGER) and copyFile 0x1009def0 (parameters only): as
    // for any receiver that is no INTEGER
    if (m == "RANDOM" || m == "COPYFILE") {
        Variable tmp(container_, "", VType::Str);
        return tmp.call(ctx, m, a);
    }
    // abs, and, or, xor, not (no STRING), sqrt, sgn, arcTan, arcTanEX, sind (SINUS), cosd (COSINUS), maxa, mina:
    // CMC_Integer / CMC_Double getValue and setValue on the receiver's +0x50
    if (m == "ABS" || m == "AND" || m == "OR" || m == "XOR" || m == "NOT" || m == "SQRT" || m == "SGN" ||
        m == "ARCTAN" || m == "ARCTANEX" || m == "SINUS" || m == "COSINUS" || m == "MAXA" || m == "MINA") {
        if (strictMode()) strictCrash("CMC_Variable_Runner on a CMC_Expression (+0x50, its result pointer, read and overwritten)");
        return {};
    }
    return Object::call(ctx, m, a);
}

}
