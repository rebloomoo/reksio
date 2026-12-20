// risp's CMC_Variable_Runner and CMC_Variable::onChange (RiSP-piklib61/PIKLib61.dll, read with rea ghidra, decompile and
// instruction listing). run 0x100410f0 compares the name against set, switch, clear, inc, dec, add, mul, resetINI and
// setDefault (equalsIgnoreCase), calls toDebug (vt 0x24, an empty body) with it, and gives back +0x1c, the variable
// itself, on every path, the CMC_Runner::run one too. the object methods it calls (CMC_Integer 0x10034630 .., CMC_String
// 0x1003cee0 .., CMC_Bool 0x1002c150 .., CMC_Double 0x1002f9b0 ..) do what the shared ones do but for CMC_Double::swap
#include "script/interp_risp.h"
#include "engine/game.h"
#include "engine/game_coll_risp.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "script/interp.h"

namespace bloomoo::engine {

using objects::Variable;
using script::Value;
using script::VType;

namespace {
// the variable itself, as CMC_Variable_Runner::run returns it
Value self(Variable& v) {
    Value r = v.value();
    r.var = &v;
    return r;
}

// CMC_Runner::getParameter 0x10038190 is CXVector::at 0x10064380 (null at or past the count): the handlers that read
// a parameter with no count test hand null on to a method that reads through it (getProperties, the type)
bool nullParam(const script::Args& a, size_t i, const char* fn) {
    if (i < a.size()) return false;
    if (objects::strictMode()) objects::strictCrash(fn);
    return true;
}
}

bool variableCallRisp(Variable& v, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    const bool tail = ctx.tail;
    ctx.tail = false;
    const VType t = v.vtype();
    if (m == "SET") {
        // getSize > 0, then set (vt 0x3c) with parameter 0 and CMC_Object::flush(param, true). each set skips the
        // assignment for a null parameter (the convert of another type can give none) and still calls onChange(old !=
        // new), so a null still signals ONBRUTALCHANGED
        if (!a.empty()) {
            // one getParameter 0 (the slot as it is)
            const Value p0 = a[0];
            if (p0.isNull()) v.onChange(false, tail);
            else v.set(p0, tail);
        }
    } else if (m == "SWITCH") {
        // getSize == 2, then swap (vt 0x44) with parameters 0 and 1. CMC_Integer 0x100346b0 / CMC_String 0x1003d030: the
        // first when it differs from the value, else the second, onChange(old != new). CMC_Bool 0x1002c1e0: the byte
        // negated, onChange(1). CMC_Double 0x1002fa70: getValue (fld [ecx+0x50]) of the parameters whatever their type,
        // equal or unordered takes the second, then one onChange (Variable::swapDbl)
        if (a.size() == 2) {
            if (t == VType::Bool) {
                v.toggle();
            } else if (t == VType::Dbl) {
                v.swapDbl(a[0], a[1], tail);
            } else {
                const Value x = a[0].convert(t);
                const bool same = t == VType::Str ? v.value().s == x.s : v.value().equals(x);
                v.set(same ? a[1] : a[0], tail);
            }
        }
    } else if (m == "CLEAR") {
        v.clear();
    } else if (m == "INC") {
        // CMC_Integer 0x10034920 (+1, onChange(1)), CMC_Double 0x1002fd70 (fadd 1.0), CMC_Bool 0x1002c430 (swap(0, 0)),
        // CMC_String: an empty body (0x1004bc40)
        v.inc();
    } else if (m == "DEC") {
        v.dec();
    } else if (m == "ADD" || m == "MUL") {
        // no count test: parameter 0 (null past the count), calculate (vt 0x5c) with 1 or 3, set (vt 0x3c) with the
        // result, flush(result, false / true)
        if (!nullParam(a, 0, m == "ADD" ? "CMC_Variable_Runner::run 0x10041305 (add of a null parameter)"
                                       : "CMC_Variable_Runner::run 0x1004137a (mul of a null parameter)"))
            v.set(v.value().calculate(a[0], m == "ADD" ? script::OpAdd : script::OpMul), tail);
    } else if (m == "RESETINI") {
        v.resetIni();
    } else if (m == "SETDEFAULT") {
        // getParameter(0) with no count test, setDefault (vt 0x64): CMC_Integer 0x100349c0 reads the type through it
        if (!nullParam(a, 0, "CMC_Variable_Runner::run 0x1004142e (setDefault of a null parameter)")) v.setDefault(a[0]);
    } else {
        script::runnerRunRisp(v, ctx, m, a);
    }
    out = self(v);
    return true;
}

// CMC_Variable::onChange 0x10040ef0: onSignal("onBrutalChanged^" + toString) (vt 0x38), and onSignal("onBrutalChanged")
// when no handler took it, on every call and with no flag test; then, for a change, the same with onChanged; then a
// TOINI variable (+0x48) has CConfig::PutString(scene name, its name, toString) on the window's config. no NETNOTIFY
void variableOnChangeRisp(Variable& v, bool changed, bool tail) {
    const bool lastBrutal = tail && !changed;
    if (!v.onSignalTail("ONBRUTALCHANGED^" + v.value().toStr(), lastBrutal)) v.onSignalTail("ONBRUTALCHANGED", lastBrutal);
    if (!changed) return;
    const bool lastChanged = tail && !v.toIni;
    if (!v.onSignalTail("ONCHANGED^" + v.value().toStr(), lastChanged)) v.onSignalTail("ONCHANGED", lastChanged);
    if (v.toIni) objects::iniPut(v.container() ? v.container()->name() : "", v.name(), v.value().toStr());
}

}
