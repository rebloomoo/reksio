// Sekai.dll as one module: the wrapper's ode seam (ode.h) bound to the ode port linked into the same dll
// (src/ode), and the dll's load: the initterm table 0x1003f004..0x1003f020 in its order, then the crt's
// imports pointed at windows xp's msvcrt (src/crt). the seam's handles are the ode port's structs under
// the wrapper's opaque names; each method calls the function of the same address with the same arguments.
#include "sekai/num.h"
#include "sekai/dll.h"

#include <cstddef>

#include "engine/crt.h"
#include "ode/ode.h"
#include "ode/opcode_seam.h"
#include "opcode/ice2.h"
#include "sekai/host.h"
#include "sekai/internal.h"
#include "sekai/ode.h"
#include "sekai/variant.h"
#include "sekai/sekai_ric.h"

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

namespace o = ::bloomoo::riwc::ode;

// the blocks the wrapper lays out on its stack and ode reads, the same bytes on both sides
static_assert(sizeof(S_mass) == sizeof(o::S_mass88));
static_assert(sizeof(S_feedback) == sizeof(o::S_feedback80));
static_assert(sizeof(S_contactC8) == sizeof(o::S_contactC8));
static_assert(alignof(S_contactC8) >= alignof(o::S_contactC8));
static_assert(offsetof(o::S_contactC8, geom) == 0x58);

namespace {

// the wrapper's opaque handle and ode's struct are one object
template <class To, class From>
To* as(From* p) {
    return reinterpret_cast<To*>(p);
}
template <class To, class From>
const To* as(const From* p) {
    return reinterpret_cast<const To*>(p);
}

// 0x1001a5b0 hands its data pointer and both geoms to the callback unchanged; the wrapper's callback takes its
// own handle type, so it goes through this one with the same three arguments
NearCallback g_near = nullptr;
void nearThunk(void* data, o::S_geom68* o1, o::S_geom68* o2) { g_near(data, as<S_geom68>(o1), as<S_geom68>(o2)); }

class LinkedOde final : public Ode {
public:
    int fn_1000c0f0(S_geom68* o1, S_geom68* o2, int flags, uint8_t* contactGeom, int skip) override {
        return o::fn_1000c0f0(as<o::S_geom68>(o1), as<o::S_geom68>(o2), flags, as<o::S_cgeom50>(contactGeom), skip);
    }
    void fn_1000caa0() override { o::fn_1000caa0(); }
    void fn_1000c720(S_geom68* g) override { o::fn_1000c720(as<o::S_geom68>(g)); }
    void fn_1000c750(S_geom68* g, S_body250* b) override { o::fn_1000c750(as<o::S_geom68>(g), as<o::S_body250>(b)); }
    S_body250* fn_1000c8b0(S_geom68* g) override { return as<S_body250>(o::fn_1000c8b0(as<o::S_geom68>(g))); }
    void fn_1000c8e0(S_geom68* g, dR x, dR y, dR z) override {
        o::fn_1000c8e0(as<o::S_geom68>(g), x, y, z);
    }

    S_body250* fn_1000cab0(S_world40* w) override { return as<S_body250>(o::fn_1000cab0(as<o::S_world40>(w))); }
    void fn_1000cc30(S_body250* b) override { o::fn_1000cc30(as<o::S_body250>(b)); }
    void fn_1000cd40(S_body250* b, void* data) override { o::fn_1000cd40(as<o::S_body250>(b), data); }
    void fn_1000cd80(S_body250* b, dR x, dR y, dR z) override {
        o::fn_1000cd80(as<o::S_body250>(b), x, y, z);
    }
    void fn_1000ce00(S_body250* b, const dR* r12) override { o::fn_1000ce00(as<o::S_body250>(b), r12); }
    void fn_1000ced0(S_body250* b, const dR* q4) override { o::fn_1000ced0(as<o::S_body250>(b), q4); }
    void fn_1000cf80(S_body250* b, dR x, dR y, dR z) override {
        o::fn_1000cf80(as<o::S_body250>(b), x, y, z);
    }
    void fn_1000cfe0(S_body250* b, dR x, dR y, dR z) override {
        o::fn_1000cfe0(as<o::S_body250>(b), x, y, z);
    }
    const dR* fn_1000d040(S_body250* b) override { return o::fn_1000d040(as<o::S_body250>(b)); }
    const dR* fn_1000d070(S_body250* b) override { return o::fn_1000d070(as<o::S_body250>(b)); }
    const dR* fn_1000d0a0(S_body250* b) override { return o::fn_1000d0a0(as<o::S_body250>(b)); }
    void fn_1000d0d0(S_body250* b, const S_mass* m) override {
        o::fn_1000d0d0(as<o::S_body250>(b), as<o::S_mass88>(m));
    }
    void fn_1000d160(S_body250* b, dR x, dR y, dR z) override {
        o::fn_1000d160(as<o::S_body250>(b), x, y, z);
    }
    void fn_1000d220(S_body250* b, dR fx, dR fy, dR fz, dR px, dR py, dR pz) override {
        o::fn_1000d220(as<o::S_body250>(b), fx, fy, fz, px, py, pz);
    }
    void fn_1000d330(S_body250* b, dR x, dR y, dR z) override {
        o::fn_1000d330(as<o::S_body250>(b), x, y, z);
    }
    void fn_1000d390(S_body250* b, dR x, dR y, dR z) override {
        o::fn_1000d390(as<o::S_body250>(b), x, y, z);
    }
    void fn_1000d3f0(S_body250* b) override { o::fn_1000d3f0(as<o::S_body250>(b)); }
    void fn_1000d420(S_body250* b) override { o::fn_1000d420(as<o::S_body250>(b)); }

    S_joint38* fn_1000d450(S_world40* w, S_jgroup* g) override {
        return as<S_joint38>(o::fn_1000d450(as<o::S_world40>(w), as<o::S_jgroup14>(g)));
    }
    S_joint38* fn_1000d560(S_world40* w, S_jgroup* g, const S_contactC8* c) override {
        return as<S_joint38>(o::fn_1000d560(as<o::S_world40>(w), as<o::S_jgroup14>(g), as<o::S_contactC8>(c)));
    }
    S_joint38* fn_1000d690(S_world40* w, S_jgroup* g) override {
        return as<S_joint38>(o::fn_1000d690(as<o::S_world40>(w), as<o::S_jgroup14>(g)));
    }
    void fn_1000d7a0(S_joint38* j) override { o::fn_1000d7a0(as<o::S_joint38>(j)); }
    S_jgroup* fn_1000d810() override { return as<S_jgroup>(o::fn_1000d810()); }
    void fn_1000d840(S_jgroup* g) override { o::fn_1000d840(as<o::S_jgroup14>(g)); }
    void fn_1000d890(S_jgroup* g) override { o::fn_1000d890(as<o::S_jgroup14>(g)); }
    void fn_1000d970(S_joint38* j, S_body250* b1, S_body250* b2) override {
        o::fn_1000d970(as<o::S_joint38>(j), as<o::S_body250>(b1), as<o::S_body250>(b2));
    }
    void fn_1000da90(S_joint38* j, S_feedback* f) override {
        o::fn_1000da90(as<o::S_joint38>(j), as<o::S_feedback80>(f));
    }
    S_feedback* fn_1000dad0(S_joint38* j) override { return as<S_feedback>(o::fn_1000dad0(as<o::S_joint38>(j))); }
    int fn_1000db00(S_body250* b1, S_body250* b2) override {
        return o::fn_1000db00(as<o::S_body250>(b1), as<o::S_body250>(b2));
    }
    S_world40* fn_1000db50() override { return as<S_world40>(o::fn_1000db50()); }
    void fn_1000dba0(S_world40* w) override { o::fn_1000dba0(as<o::S_world40>(w)); }
    void fn_1000dc40(S_world40* w, dR x, dR y, dR z) override {
        o::fn_1000dc40(as<o::S_world40>(w), x, y, z);
    }
    void fn_1000dc90(S_world40* w, dR erp) override { o::fn_1000dc90(as<o::S_world40>(w), erp); }
    void fn_1000dce0(S_world40* w, dR cfm) override { o::fn_1000dce0(as<o::S_world40>(w), cfm); }
    void fn_1000dd30(S_world40* w, dR h) override { o::fn_1000dd30(as<o::S_world40>(w), h); }

    S_geom68* fn_1000e430(S_space80* s, dR r) override {
        return as<S_geom68>(o::fn_1000e430(as<o::S_space80>(s), r));
    }
    void fn_1000e4a0(S_geom68* g, dR r) override { o::fn_1000e4a0(as<o::S_geom68>(g), r); }
    dR fn_1000e510(S_geom68* g) override { return o::fn_1000e510(as<o::S_geom68>(g)); }
    S_geom68* fn_1000e620(S_space80* s, dR lx, dR ly, dR lz) override {
        return as<S_geom68>(o::fn_1000e620(as<o::S_space80>(s), lx, ly, lz));
    }
    void fn_1000e6e0(S_geom68* g, dR lx, dR ly, dR lz) override {
        o::fn_1000e6e0(as<o::S_geom68>(g), lx, ly, lz);
    }
    void fn_1000e790(S_geom68* g, dR* out4) override { o::fn_1000e790(as<o::S_geom68>(g), out4); }
    S_geom68* fn_1000e890(S_space80* s, dR r, dR len) override {
        return as<S_geom68>(o::fn_1000e890(as<o::S_space80>(s), r, len));
    }
    void fn_1000e920(S_geom68* g, dR r, dR len) override { o::fn_1000e920(as<o::S_geom68>(g), r, len); }
    void fn_1000e9b0(S_geom68* g, dR* r, dR* len) override { o::fn_1000e9b0(as<o::S_geom68>(g), r, len); }
    S_geom68* fn_1000ea00(S_space80* s, dR a, dR b, dR c, dR d) override {
        return as<S_geom68>(o::fn_1000ea00(as<o::S_space80>(s), a, b, c, d));
    }

    void fn_100142f0(S_joint38* j, dR x, dR y, dR z) override {
        o::fn_100142f0(as<o::S_joint38>(j), x, y, z);
    }
    void fn_100143d0(S_joint38* j, dR x, dR y, dR z) override {
        o::fn_100143d0(as<o::S_joint38>(j), x, y, z);
    }
    void fn_10014630(S_joint38* j, int param, dR v) override { o::fn_10014630(as<o::S_joint38>(j), param, v); }
    void fn_100165b0(S_joint38* j, dR x, dR y, dR z) override {
        o::fn_100165b0(as<o::S_joint38>(j), x, y, z);
    }
    void fn_10016910(S_joint38* j, dR x, dR y, dR z) override {
        o::fn_10016910(as<o::S_joint38>(j), x, y, z);
    }
    void fn_10016b60(S_joint38* j, dR x, dR y, dR z) override {
        o::fn_10016b60(as<o::S_joint38>(j), x, y, z);
    }
    void fn_10016dc0(S_joint38* j, int param, dR v) override { o::fn_10016dc0(as<o::S_joint38>(j), param, v); }
    dR fn_10016e90(S_joint38* j) override { return o::fn_10016e90(as<o::S_joint38>(j)); }

    void fn_10018760(S_mass* m) override { o::fn_10018760(as<o::S_mass88>(m)); }
    void fn_10018b10(S_mass* m, dR mass, dR r) override { o::fn_10018b10(as<o::S_mass88>(m), mass, r); }
    void fn_10018cc0(S_mass* m, dR mass, int dir, dR r, dR len) override {
        o::fn_10018cc0(as<o::S_mass88>(m), mass, dir, r, len);
    }
    void fn_10018d50(S_mass* m, dR mass, dR lx, dR ly, dR lz) override {
        o::fn_10018d50(as<o::S_mass88>(m), mass, lx, ly, lz);
    }
    void fn_10018e90(dR* r12, dR ax, dR ay, dR az, dR angle) override {
        o::fn_10018e90(r12, ax, ay, az, angle);
    }
    void fn_10019120(dR* q4, dR ax, dR ay, dR az, dR angle) override {
        o::fn_10019120(q4, ax, ay, az, angle);
    }

    S_space80* fn_1001a3e0(S_space80* parent) override {
        return as<S_space80>(o::fn_1001a3e0(as<o::S_space80>(parent)));
    }
    void fn_1001a450(S_space80* s) override { o::fn_1001a450(as<o::S_space80>(s)); }
    void fn_1001a5b0(S_space80* s, void* data, NearCallback cb) override {
        const NearCallback outer = g_near;
        g_near = cb;
        o::fn_1001a5b0(as<o::S_space80>(s), data, nearThunk);
        g_near = outer;
    }
    S_trimeshdata* fn_1001a8a0() override { return as<S_trimeshdata>(o::fn_1001a8a0()); }
    void fn_1001a8d0(S_trimeshdata* d) override { o::fn_1001a8d0(as<o::S_tridata30>(d)); }
    void fn_1001a910(S_trimeshdata* d, const dR* verts, int vcount, const int32_t* idx, int icount) override {
        o::fn_1001a910(as<o::S_tridata30>(d), verts, vcount, idx, icount);
    }
    S_geom68* fn_1001ac30(S_space80* s, S_trimeshdata* d, void* cb1, void* cb2, void* cb3) override {
        return as<S_geom68>(o::fn_1001ac30(as<o::S_space80>(s), as<o::S_tridata30>(d), cb1, cb2, cb3));
    }
    void fn_1001ac70() override { o::fn_1001ac70(); }
};

}  // namespace

// save states: a collide's near callback is set (dll.h)
bool nearCallbackSet() { return g_near != nullptr; }

// the seam's code (sekai/ode.h): here, so that each build (sekai/num.h) has its own
Ode*& ode() {
    static Ode* o = nullptr;
    return o;
}

Ode& linkedOde() {
    static LinkedOde o;
    return o;
}

#ifndef BLOOMOO_X87NAN
const Variant*& variant() {
    static const Variant* v = nullptr;
    return v;
}
#else
// the engine picks the build per game in the plain build's variant() (sekaiVariantRic, num_plain.cpp): the same here
const Variant*& variant() {
    static const Variant* v = nullptr;
#ifdef BLOOMOO_HAS_ric
    v = sekaiVariantRic() ? &variantRic() : nullptr;
#endif
    return v;
}
#endif

void dllLoad() {
    static bool loaded = false;
    if (loaded) return;
    loaded = true;
    // msvcrt's imports are xp msvcrt's: atoi (0x100043a0, 0x10009db0) and atof (0x100048f0, 0x10009db0) through
    // host.h's hooks, whose defaults are; _ftol in each of the three parts (sekai/fpu.h, ode/x87.h, opcode/base.h call
    // riwc::crt::ftol); rand and srand (0x1003bfd1, 0x1003bfc0) here, the per thread state BlooMooDLL's RANDOM draws
    // from as well. sekai imports no time
    opcode::g_crtRand = engine::crtMsvcrtXp.rand;
    opcode::g_crtSrand = engine::crtMsvcrtXp.srand;
    // the initterm table 0x1003f004..0x1003f020: the wrapper's two statics, then OPCODE's six (bindOpcodeSeam runs
    // them after it fills ode's seam to OPCODE)
    fn_10007f70();
    fn_100099f0();
    o::bindOpcodeSeam();
    // ode is linked into the dll: the wrapper's seam is it
    ode() = &linkedOde();
}

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::sekai
