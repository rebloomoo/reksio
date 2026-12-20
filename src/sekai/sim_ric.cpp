// ric's Sekai.dll (RiC-Patched/Sekai.dll, md5 7b155578...) where its wrapper differs from riwc's: the tick, the hinge
// Join and its 8-argument export, and the build's variant (sekai/variant.h). read with rea ghidra;
// the riwc twins are in sim.cpp,
// isekai.cpp and entity.cpp. ric's ode addresses are riwc's minus 0x6a0..0x700 (same code, pairs_rse_wse.tsv):
// 0x10019eb0 = 0x1001a5b0 collide, 0x1000d5d0 = 0x1000dd30 step, 0x1000d130 = 0x1000d890 empty, 0x1000d370 =
// 0x1000dad0 feedback, 0x1000ccf0 = 0x1000d450 hinge create, 0x1000d210 = 0x1000d970 attach, 0x10013cd0 = 0x100143d0
// axis, 0x10013bf0 = 0x100142f0 anchor, 0x10013f30 = 0x10014630 param; the entity's 0x10008170 = 0x10008550,
// 0x10008260 = 0x10008640, 0x10008300 = 0x100087b0, the contact callback 0x10006f50 = 0x10007100 (layout only)
#include "sekai/num.h"
#include "sekai/fpu.h"
#include "sekai/internal.h"
#include "sekai/sekai_ric.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

using namespace fpu;

static Ode& O() { return *ode(); }

// 0x10006da0 the tick (cdecl, dt the raw float): dt clamped to 0.03 (fcomp 0x1003d288, `test ah,1`); nothing without
// a simulation or for a dt "== 0.0 or unordered". per object from the last: vt +0x10 (riwc +0x14), vt +0xb8 (+0xbc)
// with dt, and a gravity centre that is active pulls every other active object but object 0 (0x10008170), with no
// ignore test (riwc asks the other's gravEx list, vt +200, first). then ONE pass: collide with 0x10006f50, dWorldStep
// with dt as a double, the contacts group emptied; then the joint-break test and the read back (vt +0x64, riwc +0x68).
// reached in ric: every WORLD scene's MOVEOBJECTS (ISekai::MoveObjects 0x1000a810)
void fn_10006da0(fR dt) {
    if (!c0(dt, 0.03f)) dt = 0.03f;
    if (!g().simInit || c3(dt, 0.0)) return;
    for (int32_t i = g().objects->count - 1; i >= 0; i--) {
        g().objects->data[i]->v14();
        g().objects->data[i]->vbc(dt);
        Entity* a = g().objects->data[i];
        if (a->gravCenter && a->v28()) {
            int32_t j = g().objects->count;
            while (--j > 0) {
                if (i == j) continue;
                if (!g().objects->data[j]->v28()) continue;
                g().objects->data[i]->fn_10008550(g().objects->data[j]);
            }
        }
    }
    O().fn_1001a5b0(g().space, nullptr, fn_10007100);
    O().fn_1000dd30(g().world, (dR)dt);
    O().fn_1000d890(g().group);
    for (int32_t i = g().objects->count - 1; i >= 0; i--) {
        Entity* e = g().objects->data[i];
        if (e->joint) {
            const S_feedback* f = O().fn_1000dad0(e->joint);
            if (f) {
                if (!e->fn_100087b0((fR)f->d[0], (fR)f->d[2], (fR)f->d[1]))
                    e->fn_100087b0((fR)f->d[8], (fR)f->d[10], (fR)f->d[9]);
            }
        }
        g().objects->data[i]->v68();
    }
}

// 0x10007a50 Join impl (id1, id2, anchor, breakForce, lo, hi): both ids looked up as every export does; no first
// object or one without a body gives E_FAIL. a hinge on obj1's body with the break force, attached to obj2's body
// (none for no obj2), the axis fixed (0, 0, 1) (0x10013cd0, pushes 0x3ff00000 0 0 0 0 0) set BEFORE the anchor
// (x, z, y), then lo and hi stops. riwc's 0x10007de0 takes the axis from the caller and sets it after the anchor.
// reached in ric: Miotly's WORLD^JOIN x8 through ISekai::Join 0x1000b3f0
int32_t fn_10007a50(uint32_t id1, uint32_t id2, const fR* anchor, fR breakForce, fR lo, fR hi) {
    Entity* a = lookup(id1);
    Entity* b = lookup(id2);
    if (!a) return kEFail;
    if (!a->vac()) return kEFail;
    S_joint38* j = O().fn_1000d450(g().world, nullptr);
    a->fn_10008640(j, breakForce);
    S_body250* bb = b ? b->vac() : nullptr;
    S_body250* ab = a->vac();
    O().fn_1000d970(j, ab, bb);
    O().fn_100143d0(j, 0.0, 0.0, 1.0);
    O().fn_100142f0(j, anchor[0], anchor[2], anchor[1]);
    O().fn_10014630(j, 0, lo);
    O().fn_10014630(j, 1, hi);
    return 0;
}

// 0x1000b3f0 ?Join@ISekai@@QAEJKKMMMMMM@Z (id1, id2, anchor xyz, breakForce, lo, hi): the anchor copied to the
// stack, then 0x10007a50
int32_t ISekai::Join(uint32_t id1, uint32_t id2, fR ax, fR ay, fR az, fR breakForce, fR lo, fR hi) {
    const fR anchor[3] = {ax, ay, az};
    return fn_10007a50(id1, id2, anchor, breakForce, lo, hi);
}

namespace {

int32_t join8(ISekai& s, uint32_t id1, uint32_t id2, fR ax, fR ay, fR az, fR breakForce, fR lo,
              fR hi) {
    return s.Join(id1, id2, ax, ay, az, breakForce, lo, hi);
}

}  // namespace

const Variant& variantRic() {
    // 0x10002e50's fmul float [0x1003d17c] is 0x43340000, 180.0f
    static const Variant v{fn_10006da0, true, 180.0f, join8};
    return v;
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::sekai
