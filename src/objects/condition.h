#pragma once
// CONDITION / COMPLEXCONDITION: CMC_BasicCondition and its two kinds, run by
// CMC_BasicCondition_Runner (CHECK, BREAK, ONE_BREAK)
#include "objects/object.h"
#include "script/interp.h"

#include <memory>

namespace bloomoo::objects {

class Behaviour;

class BasicCondition : public Object {
public:
    // CMC_BasicCondition ctor 0x100072ed: handlers, then +0x48 / +0x4c from getSingleBehaviour
    // 0x1000136b of ONRUNTIMESUCCESS / ONRUNTIMEFAILED, which is null for any list with an entry. the pair
    // dlls (riwc, ric, riu, risp) keep getBehaviour's pair of each
    BasicCondition(Container* c, const script::CnvElement* e, int type);
    // CMC_BasicCondition(CXString name, int type) N 0x100401e0 / W 0x10040630 (the same listing):
    // CMC_Object(name, type), +0x48 / +0x4c 0, no container, no handlers
    BasicCondition(std::string name, int type);

    // getBehavioursList 0x100074c8
    std::vector<std::string> signalNames() const override {
        return {"ONINIT", "ONDONE", "ONSIGNAL", "ONRUNTIMESUCCESS", "ONRUNTIMEFAILED"};
    }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // vtable 0xa0; with signals the kept handler of the outcome runs (source this, its
    // params, condition checked)
    virtual bool valid(bool signals) = 0;

protected:
    void fire(bool ok, const char* fn);
    bool hasSuccess_ = false, hasFailed_ = false;
    Handler success_, failed_;
};

// CMC_Condition: OPERAND1 OPERATOR OPERAND2, each operand a behaviour line
class Condition : public BasicCondition {
public:
    // ctor 0x100063b6, resolveCondition 0x10006523
    Condition(Container* c, const script::CnvElement* e);
    // CMC_Condition(container) N 0x1004f7e0 / W 0x1004fc60 (the same listing): CMC_BasicCondition(
    // "temp", 10), the three strings empty, +0x8c 1; the container is not used and +0x50, +0x54,
    // +0x58 are never written (the heap's: init and done use them, strict stops). only the binary
    // loadCnv (0x10081a95) makes one: unreachable in RiKN/RiKwA (no application.bin)
    explicit Condition(Container* c);
    ~Condition() override;
    // init 0x10006e33: CMC_Object::init, then both operand entries are parsed
    void init() override;
    // done N 0x100502c0 / W 0x10050740: +0x50, +0x54, +0x58 deleted and zeroed, then
    // CMC_Object::done
    void done() override;
    // valid(bool) 0x1000370b
    bool valid(bool signals) override;
    // riu 0x10047570 (condition.cpp)
    bool validRiu(bool signals);
    // CMC_Condition::serialize N 0x100500e0 / W 0x10050560 (vt 0x98, the same listing):
    // CMC_BasicCondition's (0x10040480, CMC_Object::serialize), then << / >> +0x5c, +0x6c, +0x7c;
    // loading ends in resolveCondition. no entry is parsed again
    void archive(XArchive& ar) override;

    std::string operand1, operand2, op;  // +0x5c +0x6c +0x7c
    int opCode = 1;                      // +0x8c

private:
    template <class T>
    friend struct engine::state::StateIo;
    std::unique_ptr<Behaviour> temp_;    // +0x50, "temp" behaviour the entries run in
    std::unique_ptr<script::Entry> e1_, e2_;  // +0x54 / +0x58
    bool unwritten_ = false;                  // +0x50..+0x58 never set (the container ctor)
};

// CMC_ComplexCondition: CONDITION1 AND|OR CONDITION2
class ComplexCondition : public BasicCondition {
public:
    // ctor 0x10002cbb, resolveOperator 0x10002c39
    ComplexCondition(Container* c, const script::CnvElement* e);
    // CMC_ComplexCondition(container) N 0x1004f120 / W 0x1004f5a0 (the same listing):
    // CMC_BasicCondition("temp", 11), the three strings empty, +0x8c 1, the container not used.
    // only the binary loadCnv (0x10081ac0) makes one: unreachable in RiKN/RiKwA
    explicit ComplexCondition(Container* c);
    // valid(bool) 0x10003210
    bool valid(bool signals) override;
    // CMC_ComplexCondition::serialize N 0x1004f590 / W 0x1004fa10 (the same listing): as the
    // condition's, loading ends in resolveOperator
    void archive(XArchive& ar) override;

    std::string cond1, cond2, op;  // +0x5c +0x6c +0x7c
    int opCode = 1;                // 1 AND, 2 OR
};

// EXPRESSION: CMC_Expression(container, element) N 0x1005a100 / W 0x1005a580, a named CMC_Variable
// (type 0xc) of OPERAND1 OPERATOR OPERAND2, run by CMC_Variable_Runner. its vtable (N 0x10195244)
// answers set, clear, swap, inc, dec, setDefault, resetINI, store, restore, netstore, netrestore
// with a bare RET and every value question through calculate (vt 0xf0) and the result. unreachable
// in RiKN/RiKwA: no element of either game has TYPE=EXPRESSION
class ExpressionObject : public Object {
public:
    ExpressionObject(Container* c, const script::CnvElement* e);
    // CMC_Expression(container, CXString) N 0x1005a420 / W 0x1005a8a0 with "" (CMC_Scene::loadCnv's
    // binary branch): CMC_Variable("temp", 0xc), +0x50 0, the text split at "+-*@%" into +0x54
    // (none for "": no operand, no operator), +0x78 a CMC_Behaviour("", "temp"), then init
    // (CMC_Object::init, no handler yet; no slot to make an entry of)
    static std::unique_ptr<ExpressionObject> plain(Container* c);
    ~ExpressionObject() override;
    // CMC_Variable::getBehavioursList N 0x1009a260
    std::vector<std::string> signalNames() const override {
        return {"ONINIT", "ONDONE", "ONSIGNAL", "ONCHANGED", "ONBRUTALCHANGED", "ONNETCHANGE"};
    }
    // CMC_Expression::init N 0x10059ff0: CMC_Object::init, then each even slot of +0x54 made a
    // CMC_Behaviour_Entry(text, +0x78) in place
    void init() override;
    bool isVariable() const override { return true; }
    // read as a value: convert / clone / getResult go through calculate 0x10059c60 first
    Value value() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    // vt 0x98 is CMC_Variable::serialize N 0x1009a7a0: CMC_Object's, then the bytes +0x4c, +0x4d
    void archive(XArchive& ar) override;
    // CMC_Expression::resolveOp N 0x10059da0 / W 0x1005a220 (CXString::equals, case sensitive): "+"
    // or ADD 1, "-" or SUB 2, "*" or MUL 3, "@" or DIV 4, "%" or MOD 5; anything else answers the
    // dword its argument starts with, the CXString's vtable pointer (N 0x101917d0, W 0x101917d8)
    static int resolveOp(const std::string& op);
    std::string operand1, operand2, opText;  // the +0x54 texts and OPERATOR
    int opCode = 0;                         // +0x54 [1], the CInteger
    bool toIni = false, netNotify = false;  // +0x4c, +0x4d
    bool still = true;                      // +0x7c, isStill: 1 from this ctor
    // CMC_Expression::isStill N 0x1001ea60 / W 0x1001edb0 (port-rikn-2): the byte +0x7c; unreachable: no dll caller
    bool isStill() const { return still; }
    std::shared_ptr<script::Expression> expr;

private:
    bool initDone_ = false;
};

}
