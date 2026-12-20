#pragma once
// FIFO / LIFO: CMC_Fifo (type 0x7e2) and CMC_Lifo (0x7e3) on CMC_Quene, a CXFifoQuene or CXLifoQuene
// of pooled variables at +0x48, and their runner CMC_Quene_Runner (N 0x1007d0e0 / W 0x1007d570,
// names N 0x1007d1a0 / W 0x1007d630).
// unreachable in RiKN/RiKwA: CMC_Fifo / CMC_Lifo(container, element) are made only by
// CMC_ObjectsContainer::resolve 0x100239c0 for TYPE=FIFO / LIFO and the plain ones only by the
// binary branch of CMC_Scene::loadCnv; no element of the 165 .cnv, .def, .class, .seq of either
// game has TYPE=FIFO or TYPE=LIFO
#include "objects/object.h"

#include <deque>

namespace bloomoo::objects {

class Queue : public Object {
public:
    // CMC_Fifo N 0x1007cd00 / W 0x1007d190, CMC_Lifo N 0x1007ce80 / W 0x1007d310: CMC_Quene(container,
    // element, 0x7e2 / 0x7e3) N 0x1007ca10 (CMC_Object, the vtable, initializeBehaviours), then
    // +0x48 a new CXFifoQuene N 0x1002b910 / CXLifoQuene N 0x1002b960 (a CXVector(0x65, 0.75)).
    // a null element is the plain ctor: CMC_Quene(name "temp", type, container) N 0x1007c960, the
    // plain CMC_Fifo N 0x1007cc30 and CMC_Lifo N 0x1007cdb0, and both of those make a CXFifoQuene:
    // a LIFO loaded from a binary scene takes its elements out first in, first out
    Queue(Container* c, const script::CnvElement* e, bool lifo);
    // ~CMC_Quene N 0x1007caa0 (W 0x1007cf30): every element left flushed (freed to its pool), +0x48
    // deleted
    ~Queue() override = default;

    // getBehavioursList N 0x1007cb60 (vt 0x60 of all three vtables)
    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL", "ONEMPTY"}; }

    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // CXQuene::push N 0x1002b900 (CXVector::add) appends; CXFifoQuene::pop N 0x1002b940 takes the
    // first, CXLifoQuene::pop N 0x1002b990 the last, both 0 when empty
    void push(const Value& v) { items.push_back(v); }
    Value pop();

    bool lifoPop = false;  // the CXQuene at +0x48 is a CXLifoQuene
    std::deque<Value> items;
};

}
