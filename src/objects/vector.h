#pragma once
// VECTOR: CMC_Vector (type 0x7e0), SIZE doubles at +0x4c (count at +0x48), and its runner
// CMC_Vector_Runner (N 0x100a0220 / W 0x100a09e0, names N 0x100a0410).
// unreachable in RiKN/RiKwA: CMC_Vector(container, element) is made only by
// CMC_ObjectsContainer::resolve 0x100239c0 for TYPE=VECTOR, CMC_Vector("clone") only by its own
// clone (vt 0x18) and the plain one only by the binary branch of CMC_Scene::loadCnv; no element of
// the 165 .cnv, .def, .class, .seq of either game has TYPE=VECTOR
#include "objects/object.h"

#include <vector>

namespace bloomoo::objects {

class Vector : public Object {
public:
    // N 0x1009f440 / W 0x1009fc00: CMC_Object(container, element, 0x7e0); +0x4c 0; VALUE through
    // getPropertyListValue (null without the property), SIZE through getPropertyIntValue into
    // +0x48, new double[SIZE] at +0x4c, each item toDouble of the list's i-th (0 without a list),
    // the list released, initializeBehaviours
    Vector(Container* c, const script::CnvElement* e);
    // the copy N 0x1009f350 / W 0x1009fb10: CMC_Object("clone", 0x7e0), the vtable; a source:
    // its container (+0x3c), count and doubles
    Vector(Container* c, const Vector& src);

    // getBehavioursList N 0x1009f620 (W the vtable's 0x1000795f)
    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }
    // clone (vt 0x18) N 0x1009f6c0 / W 0x1009fe80: new(0x50), the copy of this
    std::unique_ptr<Object> cloneObject() override;
    // toString (vt 0x1c) N 0x1009f750 / W 0x1009ff10: "", v[0] < 1.0: operator=("0."); +=
    // toString(v[0]); then per i from 1: += ",", v[0] (not v[i]) < 1.0: += "0.", += toString(v[i]).
    // v[0] is read with no count check
    CxBuf toStringBuf() const override;
    // serialize (vt 0x98) N 0x1009fd00 / W 0x100a04c0: CMC_Object::serialize; storing << +0x48 and
    // << each double (fixed point, 0x100f0600); loading >> +0x48, new double[it] (the old block
    // leaked), >> each (0x100f03b0)
    void archive(XArchive& ar) override;

    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // N 0x1009f8e0 (W 0x100a00a0): the first min(count, its count) doubles of o
    void assign(const Vector& o);
    // N 0x1009f980 / 0x1009f9c0 (W 0x100a0140 / 0x100a0180): only with equal counts, v[i] = o[i] +
    // v[i] / v[i] - o[i]
    void add(const Vector& o);
    void sub(const Vector& o);
    // N 0x1009fa00 (W 0x100a01c0): v[i] = -v[i]
    void neg();
    // N 0x1009fa30 (W 0x100a01f0): 0 unless the counts are equal, else the sum of v[i] * o[i]
    // from i 0 up, in one x87 register
    double dot(const Vector& o) const;
    // N 0x1009fb00 (W 0x100a02c0): v[i] = d * v[i]
    void mul(double d);
    // N 0x1009fb30 (W 0x100a02f0): the squares summed from i 0 up, _CIsqrt 0x1015b43c
    double len() const;
    // N 0x1009fbc0 (W 0x100a0380): len, then v[i] = v[i] / len
    void normalize();
    // N 0x1009fc00 (W 0x100a03c0): d = dot(n); out[i] = n[i] * (d + d) - v[i] for i < out's count
    void reflect(const Vector& n, Vector& out) const;
    // N 0x1009fc50 (W 0x100a0410): a new block of n doubles, the first n - count zeroed, the old
    // doubles copied from index n - count on (to the end), the old block deleted, count n
    void expand(int n);

    // port-rikn-2: CMC_Vector's inline members out of line, no reference at all (W twins port-rikwa's): getSize N
    // 0x1009f340 (+0x48), get(i) N 0x1009fdf0 (+0x4c [i], no bounds test), set(i, d) N 0x1009fe00, fill(d) N
    // 0x1009fe20 (each of the +0x48 doubles); an index outside the doubles reads or writes past the block: strict stop
    int getSize() const { return (int)v.size(); }
    double get(int i) const;
    void set(int i, double d);
    void fill(double d) {
        for (double& x : v) x = d;
    }

    std::vector<double> v;  // +0x48 the count, +0x4c the doubles
};

}
