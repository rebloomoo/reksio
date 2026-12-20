#pragma once
// PATH: CMC_Path (type 0x7e1), the node objects in a CXArray at +0x48 and DENSITY (+0x50), and its
// runner CMC_Path_Runner (N 0x1007c520 / W 0x1007c9b0, names N 0x1007c600 / W 0x1007ca90). the
// nodes are what the PATH filter kernel (N 0x100b6f40) walks, each read as a CMC_Vector.
// unreachable in RiKN/RiKwA: CMC_Path(container, element) is made only by
// CMC_ObjectsContainer::resolve 0x100239c0 for TYPE=PATH and the plain one only by the binary
// branch of CMC_Scene::loadCnv; no element of the 165 .cnv, .def, .class, .seq of either game has
// TYPE=PATH, and no FILTER has ACTION=PATH (no TYPE=FILTER)
#include "objects/object.h"

#include <vector>

namespace bloomoo::objects {

class Path : public Object {
public:
    // N 0x1007bd00 / W 0x1007c190: CMC_Object(container, element, 0x7e1), +0x50 1.0, NODES through
    // getPropertyListValue, +0x48 a new CXArray(0x65, 0.75), each item's getObject in the container
    // added (vt 0x2c, a missing one as null), the list released, initializeBehaviours. a missing
    // NODES is a null list, read at +0x1c. a null element is the plain ctor N 0x1007bc00: "temp",
    // 0x7e1, +0x50 1.0, +0x48 left as the heap had it (here empty)
    Path(Container* c, const script::CnvElement* e);

    // getBehavioursList N 0x1007be50 (W the vtable's 0x100033aa)
    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }
    // toString (vt 0x1c) N 0x1007bef0 / W 0x1007c380: "" then per node "[" += its vt 0x1c += "]"
    // (operator+=(char*) and operator+=(CXString&), N 0x100fc8e0 / W 0x100fd130)
    CxBuf toStringBuf() const override;
    // serialize (vt 0x98) N 0x1007c000 / W 0x1007c490: CMC_Object::serialize; storing << the count
    // and each node's getName; loading >> the count (into the slot that held the archive pointer),
    // a new CXArray (the old one leaked), per node a string and getObject of it in +0x3c, added
    void archive(XArchive& ar) override;

    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // the node at i, read as the dll reads +0x48's data: null for a null node, strict stops for one
    // outside the count or deleted since (fn names the reader)
    Object* node(int i, const char* fn) const;

    std::vector<ObjRef> nodes;  // +0x48
    double density = 1.0;       // +0x50
};

}
