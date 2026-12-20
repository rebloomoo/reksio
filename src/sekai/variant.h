#pragma once
// which Sekai.dll build runs: riwc's (RiWC-Patched/Sekai.dll, the shared code's own) or another game's whose wrapper
// differs (ric: RiC-Patched/Sekai.dll, sim_ric.cpp). the ode / opcode part and every other
// wrapper function are the same in both builds; only these differ. null keeps riwc's. the engine sets it per game
// before World.dll loads (objects/world_riwc_ric.cpp, GameProfile::worldDllVariant)
#include "sekai/num.h"
#include <cstdint>

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

class ISekai;

struct Variant {
    // the tick ISekai::MoveObjects calls (riwc 0x10006ef0; ric 0x10006da0)
    void (*tick)(fR dt);
    // the entity base ctor / dtor without the gravEx vector (ric 0x10007bf0 / 0x10007fb0: the entity has no
    // IVector<u32> at riwc's +0x144)
    bool noGravEx;
    // the float GetRotationX's slot multiplies the fpatan by (riwc 0x10002e50 57.295776f; ric's 0x10002e50 180.0f)
    fR rotationXScale;
    // the 8-argument ?Join@ISekai@@QAEJKKMMMMMM@Z export (ric 0x1000b3f0) World.dll imports; null where the build
    // has none (riwc's Join takes 11)
    int32_t (*join8)(ISekai& s, uint32_t id1, uint32_t id2, fR ax, fR ay, fR az, fR breakForce, fR lo,
                     fR hi);
};

// the running build's, null for riwc's
const Variant*& variant();

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::sekai
