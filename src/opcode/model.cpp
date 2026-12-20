// the quantized trees and the model of riwc's sekai.dll (opcode part). see tree.cpp for the rest of the trees
#include "sekai/num.h"
#include "opcode/ice.h"
#include "opcode/point.h"
#include "opcode/tree.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

// ============================ quantized trees ============================
// unreachable in riwc ([S-tree]): CreateTree 0x10021af8 is called with (1, 0)

// 0x1003725e ctor. unreachable in riwc: its only call site in 0x10021af8 is the (0, 1) branch
OptTree* fn_1003725e(OptTree* t) {
    fn_10038b60(t);
    t->nodes = nullptr;
    t->vt = &vt_1003d7a4;
    return t;
}
// 0x1003729d dtor. unreachable in riwc: called by 0x10038f90 only
void fn_1003729d(OptTree* t) {
    t->vt = &vt_1003d7a4;
    if (t->nodes != nullptr) {
        if (t->nodes != nullptr) fn_10038fc0((AABBQuantizedNode*)t->nodes, 3);
        t->nodes = nullptr;
    }
    fn_10023630();
    fn_10023630();
    fn_10038bc0(t);
}
// 0x10039030 quantized node dtor (empty). reached through 0x10038fc0 for the planes collider's array
void fn_10039030() { fn_10023630(); }
// 0x10039050 the collision node size. unreachable in riwc: called by 0x1003730f only
uint32_t fn_10039050() { return 0x1c; }
// 0x10039060 quantized node ctor. unreachable in riwc: called by 0x1003730f only
AABBQuantizedNode* fn_10039060(AABBQuantizedNode* n) {
    n->data = 0;
    return n;
}
// 0x10038fc0 vector/scalar deleting dtor of 0x10 byte elements (quantized nodes, the planes array)
AABBQuantizedNode* fn_10038fc0(AABBQuantizedNode* a, uint32_t flags) {
    if ((flags & 2) == 0) {
        fn_10039030();
        if (flags & 1) opDelete(a);
        return a;
    }
    if (flags & 1) {
        vecDelete(a, [](AABBQuantizedNode*) { fn_10039030(); });
    } else {
        for (uint32_t i = vecCount(a); i-- > 0;) fn_10039030();
    }
    return a;
}

// 0x10038fc0 again: the same body deletes the planes collider's array (0x10 byte elements)
Plane* fn_10038fc0(Plane* a, uint32_t flags) {
    if ((flags & 2) == 0) {
        fn_10039030();
        if (flags & 1) opDelete(a);
        return a;
    }
    if (flags & 1) {
        vecDelete(a, [](Plane*) { fn_10039030(); });
    } else {
        for (uint32_t i = vecCount(a); i-- > 0;) fn_10039030();
    }
    return a;
}

// the quantizer both quantized builds share in shape (0x1003730f, 0x10037f52, each inline in the dll): the
// largest |component| of centers and extents, the coefficients ((2^15 - 1) for centers, 2^15 - 1 or 2^16 - 1
// for extents) and, when 0x10040350 is set, an extents fix-up that grows each quantized extent until the
// dequantized box holds the float box
namespace {
// the maxima: fabs through 0x100239f0 (double on st0) compared with the stored max (test ah,0x41: only a
// larger one), then fabs again, stored
void quantMaxima(const uint8_t* src, uint32_t n, size_t stride, Point* cmax, Point* emax) {
    fn_100368f0(cmax, -3.40282347e+38f, -3.40282347e+38f, -3.40282347e+38f);
    fn_100368f0(emax, -3.40282347e+38f, -3.40282347e+38f, -3.40282347e+38f);
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < n; i++) {
            const fR* f = (const fR*)(src + i * stride);
            fR* m[6] = {&cmax->x, &cmax->y, &cmax->z, &emax->x, &emax->y, &emax->z};
            for (int k = 0; k < 6; k++) {
                if (fn_100239f0(f[k]) > X(*m[k])) *m[k] = fn_100239f0(f[k]).f();
            }
        }
    }
}
// (2^bits - 1) / max: fild dword, fdiv, stored; 0 when max is 0 (fcomp 0.0, test ah,0x40)
fR quantCoeff(int bits, fR mx) { return mx == 0.0f ? 0.0f : (fR)((1 << bits) - 1) / mx; }
fR invCoeff(fR c) { return c == 0.0f ? 0.0f : 1.0f / c; }
// the coefficients into the tree (+0xc dequantization of centers, +0x18 of extents)
void quantCoeffs(QuantizedTree* t, const Point& cmax, const Point& emax, fR cq[3], fR eq[3]) {
    const int cbits = 15;
    const int ebits = g_10040350 == 0 ? 16 : 15;
    cq[0] = quantCoeff(cbits, cmax.x);
    cq[1] = quantCoeff(cbits, cmax.y);
    cq[2] = quantCoeff(cbits, cmax.z);
    eq[0] = quantCoeff(ebits, emax.x);
    eq[1] = quantCoeff(ebits, emax.y);
    eq[2] = quantCoeff(ebits, emax.z);
    t->centerCoeff.x = invCoeff(cq[0]);
    t->centerCoeff.y = invCoeff(cq[1]);
    t->centerCoeff.z = invCoeff(cq[2]);
    t->extentsCoeff.x = invCoeff(eq[0]);
    t->extentsCoeff.y = invCoeff(eq[1]);
    t->extentsCoeff.z = invCoeff(eq[2]);
}
// one node: _ftol(coeff * component) for the 6 shorts (fld coeff, fmul component), then the fix-up
// (0x10037b0e..0x10037d1d): c dequantized once, e grown while c + e < max (test ah,1, a nan grows too) or
// c - e > min (test ah,0x41); a wrap to 0 gives 0xffff and stops
void quantNode(const QuantizedTree* t, const fR cq[3], const fR eq[3], const Point& c, const Point& e,
               int16_t center[3], uint16_t extents[3]) {
    center[0] = (int16_t)ftol(X(cq[0]) * X(c.x));
    center[1] = (int16_t)ftol(X(cq[1]) * X(c.y));
    center[2] = (int16_t)ftol(X(cq[2]) * X(c.z));
    extents[0] = (uint16_t)ftol(X(eq[0]) * X(e.x));
    extents[1] = (uint16_t)ftol(X(eq[1]) * X(e.y));
    extents[2] = (uint16_t)ftol(X(eq[2]) * X(e.z));
    if (g_10040350 == 0) return;
    Point mx, mn;
    fn_1002beb0(&c, &mx, &e);
    fn_100258e0(&c, &mn, &e);
    if (fn_100214a0() == 0) {
        for (uint32_t k = 0; k < 3; k++) {
            const fR cf = (fR)(int32_t)center[k];  // fild dword, fstp
            const fR qc = cf * (&t->centerCoeff.x)[k];
            bool more = true;
            do {
                const fR ef = (fR)(uint32_t)extents[k];
                const fR qe = ef * (&t->extentsCoeff.x)[k];
                const fR hi = qc + qe;
                bool grow = !(hi >= (&mx.x)[k]);
                if (!grow) {
                    const fR lo = qc - qe;
                    grow = lo > (&mn.x)[k];
                }
                if (grow) {
                    extents[k] = (uint16_t)(extents[k] + 1);
                } else {
                    more = false;
                }
                if (extents[k] == 0) {
                    extents[k] = 0xffff;
                    more = false;
                }
            } while (more);
        }
    }
    fn_10023630();
    fn_10023630();
}
}  // namespace

// 0x1003730f Build(source tree): a collision tree first, then each node quantized. unreachable in riwc: slot 1
// of vtable 0x1003d7a4 ([S-tree]). the _ftol sites 0x10037a29..0x10037af5
bool fn_1003730f(OptTree* tt, AABBTree* src) {
    QuantizedTree* t = (QuantizedTree*)tt;
    if (src == nullptr) return false;
    const uint32_t nbLeaves = fn_100260e0(src);
    const uint32_t nbNodes = fn_10036490(src);
    if (nbNodes != nbLeaves * 2 - 1) return false;
    t->nbNodes = nbNodes;
    if (t->nodes != nullptr) {
        if (t->nodes != nullptr) fn_10038fc0((AABBQuantizedNode*)t->nodes, 3);
        t->nodes = nullptr;
    }
    AABBCollisionNode* tmp = vecNew<AABBCollisionNode>(t->nbNodes, fn_10038cc0);
    if (tmp == nullptr) return false;
    uint32_t cur = 1;
    fn_10036bbd(tmp, 0, &cur, src);
    AABBQuantizedNode* q = vecNew<AABBQuantizedNode>(t->nbNodes, fn_10039060);
    t->nodes = q;
    if (q == nullptr) return false;
    Point cmax, emax;
    quantMaxima((const uint8_t*)tmp, t->nbNodes, sizeof(AABBCollisionNode), &cmax, &emax);
    fR cq[3], eq[3];
    quantCoeffs(t, cmax, emax, cq, eq);
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < t->nbNodes; i++) {
            quantNode(t, cq, eq, tmp[i].center, tmp[i].extents, q[i].center, q[i].extents);
            uintptr_t data = tmp[i].data;
            // an inner node's index: the byte offset divided by 0x10039050's node size (0x1c in the dll)
            if ((data & 1) == 0) {
                fn_10039050();
                data = (uintptr_t)&q[(data - (uintptr_t)tmp) / sizeof(AABBCollisionNode)];
            }
            q[i].data = data;
        }
    }
    if (tmp != nullptr) {
        if (tmp != nullptr) fn_10038c30(tmp, 3);
        tmp = nullptr;
    }
    fn_10023630();
    fn_10023630();
    fn_10023630();
    fn_10023630();
    return true;
}
// 0x10037e00 Refit: returns 0. unreachable in riwc: slot 2 of vtable 0x1003d7a4
bool fn_10037e00(OptTree*, const MeshInterface*) { return false; }
// 0x10037e0f Walk. unreachable in riwc: slot 3 of vtable 0x1003d7a4
bool fn_10037e0f(OptTree* t, WalkCb cb, void* user) {
    if (cb != nullptr) fn_10037e3f((const AABBQuantizedNode*)t->nodes, cb, user);
    return cb != nullptr;
}
// 0x10037e3f the walk's recursion. unreachable in riwc: called by 0x10037e0f only
void fn_10037e3f(const AABBQuantizedNode* n, WalkCb cb, void* user) {
    if (n != nullptr && cb(n, user) && fn_10023af0(n) == 0) {
        fn_10037e3f((const AABBQuantizedNode*)fn_10023a10(n), cb, user);
        fn_10037e3f((const AABBQuantizedNode*)fn_10023a30(n), cb, user);
    }
}
// 0x10038f70 GetUsedBytes. unreachable in riwc: slot 4 of vtable 0x1003d7a4
uint32_t fn_10038f70(OptTree* t) { return t->nbNodes << 4; }
// 0x10038f90 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d7a4
OptTree* fn_10038f90(OptTree* t, uint32_t flags) {
    fn_1003729d(t);
    if (flags & 1) opDelete(t);
    return t;
}
const VtTree vt_1003d7a4 = {fn_10038f90, fn_1003730f, fn_10037e00, fn_10037e0f, fn_10038f70};

// 0x10037ea1 ctor. unreachable in riwc: its only call site in 0x10021af8 is the (1, 1) branch ([S-tree])
OptTree* fn_10037ea1(OptTree* t) {
    fn_10038b60(t);
    t->nodes = nullptr;
    t->vt = &vt_1003d7b8;
    return t;
}
// 0x10037ee0 dtor. unreachable in riwc: called by 0x100390a0 only
void fn_10037ee0(OptTree* t) {
    t->vt = &vt_1003d7b8;
    if (t->nodes != nullptr) {
        if (t->nodes != nullptr) fn_100390d0((AABBQuantizedNoLeafNode*)t->nodes, 3);
        t->nodes = nullptr;
    }
    fn_10023630();
    fn_10023630();
    fn_10038bc0(t);
}
// 0x10039140 the no-leaf node size. unreachable in riwc: called by 0x10037f52 only
uint32_t fn_10039140() { return 0x20; }
// 0x10039150 quantized no-leaf node ctor. unreachable in riwc: called by 0x10037f52 only
AABBQuantizedNoLeafNode* fn_10039150(AABBQuantizedNoLeafNode* n) {
    n->posData = 0;
    n->negData = 0;
    return n;
}
// 0x100390d0 quantized no-leaf node vector/scalar deleting dtor. unreachable in riwc
AABBQuantizedNoLeafNode* fn_100390d0(AABBQuantizedNoLeafNode* a, uint32_t flags) {
    if ((flags & 2) == 0) {
        fn_10039030();
        if (flags & 1) opDelete(a);
        return a;
    }
    if (flags & 1) {
        vecDelete(a, [](AABBQuantizedNoLeafNode*) { fn_10039030(); });
    } else {
        for (uint32_t i = vecCount(a); i-- > 0;) fn_10039030();
    }
    return a;
}
// 0x10037f52 Build(source tree): a no-leaf tree first, then quantized. unreachable in riwc: slot 1 of vtable
// 0x1003d7b8 ([S-tree]). the _ftol sites 0x1003866f..0x1003873b
bool fn_10037f52(OptTree* tt, AABBTree* src) {
    QuantizedTree* t = (QuantizedTree*)tt;
    if (src == nullptr) return false;
    const uint32_t nbLeaves = fn_100260e0(src);
    const uint32_t nbNodes = fn_10036490(src);
    if (nbNodes != nbLeaves * 2 - 1) return false;
    t->nbNodes = nbLeaves - 1;
    if (t->nodes != nullptr) {
        if (t->nodes != nullptr) fn_100390d0((AABBQuantizedNoLeafNode*)t->nodes, 3);
        t->nodes = nullptr;
    }
    AABBNoLeafNode* tmp = vecNew<AABBNoLeafNode>(t->nbNodes, fn_10038da0);
    if (tmp == nullptr) return false;
    uint32_t cur = 1;
    fn_10036f03(tmp, 0, &cur, src);
    AABBQuantizedNoLeafNode* q = vecNew<AABBQuantizedNoLeafNode>(t->nbNodes, fn_10039150);
    t->nodes = q;
    if (q == nullptr) return false;
    Point cmax, emax;
    quantMaxima((const uint8_t*)tmp, t->nbNodes, sizeof(AABBNoLeafNode), &cmax, &emax);
    fR cq[3], eq[3];
    quantCoeffs(t, cmax, emax, cq, eq);
    if (fn_100214a0() == 0) {
        for (uint32_t i = 0; i < t->nbNodes; i++) {
            quantNode(t, cq, eq, tmp[i].center, tmp[i].extents, q[i].center, q[i].extents);
            uintptr_t data = tmp[i].posData;
            if ((data & 1) == 0) {
                fn_10039140();
                data = (uintptr_t)&q[(data - (uintptr_t)tmp) / sizeof(AABBNoLeafNode)];
            }
            q[i].posData = data;
            data = tmp[i].negData;
            if ((data & 1) == 0) {
                fn_10039140();
                data = (uintptr_t)&q[(data - (uintptr_t)tmp) / sizeof(AABBNoLeafNode)];
            }
            q[i].negData = data;
        }
    }
    if (tmp != nullptr) {
        if (tmp != nullptr) fn_10038d30(tmp, 3);
        tmp = nullptr;
    }
    fn_10023630();
    fn_10023630();
    fn_10023630();
    fn_10023630();
    return true;
}
// 0x10038ab1 Refit: returns 0. unreachable in riwc: slot 2 of vtable 0x1003d7b8
bool fn_10038ab1(OptTree*, const MeshInterface*) { return false; }
// 0x10038ac0 Walk. unreachable in riwc: slot 3 of vtable 0x1003d7b8
bool fn_10038ac0(OptTree* t, WalkCb cb, void* user) {
    if (cb != nullptr) fn_10038af0((const AABBQuantizedNoLeafNode*)t->nodes, cb, user);
    return cb != nullptr;
}
// 0x10038af0 the walk's recursion. unreachable in riwc: called by 0x10038ac0 only
void fn_10038af0(const AABBQuantizedNoLeafNode* n, WalkCb cb, void* user) {
    if (n != nullptr && cb(n, user)) {
        if (fn_10023af0(n) == 0) fn_10038af0((const AABBQuantizedNoLeafNode*)fn_10023a10(n), cb, user);
        if (fn_10023b10(n) == 0) fn_10038af0((const AABBQuantizedNoLeafNode*)fn_10023b30q(n), cb, user);
    }
}
// 0x10039080 GetUsedBytes. unreachable in riwc: slot 4 of vtable 0x1003d7b8
uint32_t fn_10039080(OptTree* t) { return t->nbNodes * 0x14; }
// 0x100390a0 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d7b8
OptTree* fn_100390a0(OptTree* t, uint32_t flags) {
    fn_10037ee0(t);
    if (flags & 1) opDelete(t);
    return t;
}
const VtTree vt_1003d7b8 = {fn_100390a0, fn_10037f52, fn_10038ab1, fn_10038ac0, fn_10039080};

// ============================ model ============================

// 0x10021a12 base ctor (vtable 0x1003d6bc)
Model* fn_10021a12(Model* m) {
    m->imesh = nullptr;
    m->flags = 0;
    m->source = nullptr;
    m->tree = nullptr;
    m->vt = &vt_1003d6bc;
    return m;
}
// 0x10021530 ctor
Model* fn_10021530(Model* m) {
    fn_10021a12(m);
    m->vt = &vt_1003d680;
    return m;
}
// 0x10021a6d ReleaseBase: the source tree (sdd 0x10021990), then the tree through its slot 0
void fn_10021a6d(Model* m) {
    if (m->source != nullptr) {
        if (m->source != nullptr) fn_10021990(m->source, 1);
        m->source = nullptr;
    }
    if (m->tree != nullptr) {
        if (m->tree != nullptr) m->tree->vt->sdd(m->tree, 1);
        m->tree = nullptr;
    }
}
// 0x10021573 Release
void fn_10021573(Model* m) { fn_10021a6d(m); }
// 0x10021a51 base dtor
void fn_10021a51(Model* m) {
    m->vt = &vt_1003d6bc;
    fn_10021a6d(m);
}
// 0x1002154f dtor
void fn_1002154f(Model* m) {
    m->vt = &vt_1003d680;
    fn_10021573(m);
    fn_10021a51(m);
}
// 0x10021770 scalar deleting dtor. unreachable in riwc: slot 0 of vtable 0x1003d680; the model lives inside
// the trimesh data and goes through the direct ~Model call in 0x1001a8d0 ([S-opcvt])
Model* fn_10021770(Model* m, uint32_t flags) {
    fn_1002154f(m);
    if (flags & 1) opDelete(m);
    return m;
}
// 0x10021cc0 base scalar deleting dtor. unreachable in riwc: slot 0 of the abstract vtable 0x1003d6bc
Model* fn_10021cc0(Model* m, uint32_t flags) {
    fn_10021a51(m);
    if (flags & 1) opDelete(m);
    return m;
}
// 0x100217a0 the mesh's triangle count
uint32_t fn_100217a0(const MeshInterface* m) { return m->nbTris; }
// 0x10021970 SetMeshInterface
void fn_10021970(Model* m, const MeshInterface* im) { m->imesh = im; }
// 0x10021990 source tree scalar deleting dtor
AABBTree* fn_10021990(AABBTree* t, uint32_t flags) {
    fn_10035c10(t);
    if (flags & 1) opDelete(t);
    return t;
}
// 0x100219c0 create-params ctor: limit 1, rules 0x22, no-leaf 1, quantized 1, keep 0, remap 0
CreateParams* fn_100219c0(CreateParams* p) {
    fn_10021830(&p->limit);
    p->imesh = nullptr;
    p->rules = 0x22;
    p->limit = 1;
    p->noLeaf = 1;
    p->quantized = 1;
    p->keepOriginal = 0;
    p->canRemap = 0;
    return p;
}
// 0x10021af8 CreateTree(noLeaf, quantized). riwc passes (1, 0) (0x10021586 at 0x100216a6..0x100216b7)
bool fn_10021af8(Model* m, uint8_t noLeaf, uint8_t quantized) {
    if (m->tree != nullptr) {
        // unreachable in riwc: Build releases the model first (0x10021573)
        if (m->tree != nullptr) m->tree->vt->sdd(m->tree, 1);
        m->tree = nullptr;
    }
    if (noLeaf == 0) {
        m->flags &= ~2u;
    } else {
        m->flags |= 2;
    }
    if (quantized == 0) {
        m->flags &= ~1u;
    } else {
        m->flags |= 1;
    }
    OptTree* t;
    if ((m->flags & 2) == 0) {
        if ((m->flags & 1) == 0) {
            // unreachable in riwc ([S-tree])
            t = (OptTree*)opNew(sizeof(OptTree));  // 0xc
            t = t == nullptr ? nullptr : fn_10036a10(t);
        } else {
            // unreachable in riwc ([S-tree])
            t = (OptTree*)opNew(sizeof(QuantizedTree));  // 0x24
            t = t == nullptr ? nullptr : fn_1003725e(t);
        }
    } else if ((m->flags & 1) == 0) {
        t = (OptTree*)opNew(sizeof(OptTree));  // 0xc
        t = t == nullptr ? nullptr : fn_10036d50(t);
    } else {
        // unreachable in riwc ([S-tree])
        t = (OptTree*)opNew(sizeof(QuantizedTree));  // 0x24
        t = t == nullptr ? nullptr : fn_10037ea1(t);
    }
    m->tree = t;
    return m->tree != nullptr;
}
// 0x10021586 Build(create params): slot 1 of vtable 0x1003d680, called by 0x1001a770 through the vtable
bool fn_10021586(Model* m, const CreateParams* p) {
    if (p->imesh == nullptr) return false;
    if (!fn_10021384(p->imesh)) return false;
    if (p->limit != 1) return false;  // unreachable in riwc: 0x1001a770 passes 1
    fn_100213bc(p->imesh);           // the count is not used
    fn_10021573(m);
    fn_10021970(m, p->imesh);
    const uint32_t nbTris = fn_100217a0(p->imesh);
    if (nbTris == 1) {
        m->flags |= 4;
        return true;
    }
    AABBTree* src = (AABBTree*)opNew(sizeof(AABBTree));  // 0x30
    m->source = src == nullptr ? nullptr : fn_10035bdc(src);
    if (m->source == nullptr) return false;
    AABBTreeBuilder b;
    fn_100217b0(&b);
    b.source = p->imesh;
    b.limit = p->limit;
    b.rules = p->rules;
    b.nbPrimitives = nbTris;
    if (!fn_10035c9e(m->source, &b)) {
        fn_10021920(&b);
        return false;
    }
    fn_10021920(&b);
    if (!fn_10021af8(m, p->noLeaf, p->quantized)) return false;
    if (!m->tree->vt->build(m->tree, m->source)) return false;
    if (p->keepOriginal == 0 && m->source != nullptr) {
        if (m->source != nullptr) fn_10021990(m->source, 1);
        m->source = nullptr;
    }
    return true;
}
// 0x10021740 GetUsedBytes: the tree's slot +0x10. unreachable in riwc: slot 2 of vtable 0x1003d680 ([S-opcvt])
uint32_t fn_10021740(Model* m) {
    if (m->tree == nullptr) return 0;
    return m->tree->vt->usedBytes(m->tree);
}
// 0x10021c9b Refit: the tree's slot +8 with the mesh. unreachable in riwc: slot 3 of vtables 0x1003d680 and
// 0x1003d6bc ([S-opcvt])
bool fn_10021c9b(Model* m) { return m->tree->vt->refit(m->tree, m->imesh); }

const VtModel vt_1003d6bc = {
    fn_10021cc0,
    [](Model*, const CreateParams*) -> bool { purecall(); },
    [](Model*) -> uint32_t { purecall(); },
    fn_10021c9b,
};
const VtModel vt_1003d680 = {fn_10021770, fn_10021586, fn_10021740, fn_10021c9b};

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
