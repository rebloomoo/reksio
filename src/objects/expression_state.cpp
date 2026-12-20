// CMC_Expression (ExpressionObject, condition.h) in a save state (engine/state/registry.h): it keeps no result,
// calculate reads its operands anew each time
#include "objects/condition.h"
#include "objects/object_state.h"

namespace bloomoo::engine::state {

using objects::ExpressionObject;

template <>
struct StateIo<ExpressionObject> {
    // version 1: +0x4c TOINI, +0x4d NETNOTIFY; +0x54 the operands and the operator and +0x7c as a text, told from
    // the start's (no method writes them)
    static std::string text(const ExpressionObject& o) {
        return o.operand1 + "\n" + o.opText + "\n" + o.operand2 + "\n" + std::to_string(o.opCode) + " " + std::to_string(o.still);
    }
    static void save(SaveCtx&, Writer& w, const ExpressionObject& o) {
        w.flag(o.toIni);
        w.flag(o.netNotify);
        w.str(text(o));
    }
    static void load(LoadCtx& c, Reader& r, ExpressionObject& o) {
        bool toIni = r.flag(), netNotify = r.flag();
        std::string saved = r.str();
        if (r.bad) return;
        o.toIni = toIni;
        o.netNotify = netNotify;
        c.sameAsStart("the operands of " + c.pathOf(&o), saved, text(o));
    }
};

void registerExpressionState(Registry& reg) { reg.type<ExpressionObject>("EXPRESSION", 1, kVars); }

}
