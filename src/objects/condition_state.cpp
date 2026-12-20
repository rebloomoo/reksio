// CMC_Condition and CMC_ComplexCondition in a save state (engine/state/registry.h). every field is
// the cnv's and no script call writes one: the block is what tells a changed definition, and the operands' lines
// as the start's init parsed them (a condition a script made has no form here). CMC_Expression: expression_state.cpp
#include "objects/behaviour_state.h"
#include "objects/condition.h"

namespace bloomoo::engine::state {

using objects::ComplexCondition;
using objects::Condition;

template <>
struct StateIo<Condition> {
    // version 1: OPERAND1, OPERAND2, OPERATOR (+0x5c, +0x6c, +0x7c) and the two operand entries (+0x54, +0x58) as texts
    static std::string made(Ctx& c, const Condition& o) {
        return o.operand1 + "\n" + o.op + "\n" + o.operand2 + "\n" + (o.e1_ ? boundText(c, *o.e1_) : "-") + "\n" + (o.e2_ ? boundText(c, *o.e2_) : "-") +
               (o.unwritten_ ? "\nunwritten" : "");
    }
    static void save(SaveCtx& c, Writer& w, const Condition& o) { w.str(made(c, o)); }
    static void load(LoadCtx& c, Reader& r, Condition& o) { c.sameAsStart("the condition " + c.pathOf(&o) + " as its operands were parsed", r.str(), made(c, o)); }
};

template <>
struct StateIo<ComplexCondition> {
    // version 1: CONDITION1, CONDITION2, OPERATOR (+0x5c, +0x6c, +0x7c)
    static std::string made(const ComplexCondition& o) { return o.cond1 + "\n" + o.op + "\n" + o.cond2; }
    static void save(SaveCtx&, Writer& w, const ComplexCondition& o) { w.str(made(o)); }
    static void load(LoadCtx& c, Reader& r, ComplexCondition& o) { c.sameAsStart("the condition " + c.pathOf(&o), r.str(), made(o)); }
};

void registerConditionState(Registry& reg) {
    reg.type<Condition>("CONDITION", 1, kObjs);
    reg.type<ComplexCondition>("COMPLEXCONDITION", 1, kObjs);
}

}
