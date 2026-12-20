#pragma once
// ric's Sekai.dll (RiC-Patched/Sekai.dll) where it differs from riwc's: sim_ric.cpp. everything else is the shared
// wrapper
#include "sekai/num.h"
#include "sekai/sekai.h"
#include "sekai/variant.h"

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

// ric's build: tick 0x10006da0, entity without gravEx, slot 0x10002e50 with 180.0f, the 8-argument Join 0x1000b3f0
const Variant& variantRic();

// 0x10006da0 the tick: one collide, one dWorldStep(dt), no gravEx ignore test
void fn_10006da0(fR dt);
// 0x10007a50 Join impl: a hinge with the axis fixed (0, 0, 1), set before the anchor
int32_t fn_10007a50(uint32_t id1, uint32_t id2, const fR* anchor, fR breakForce, fR lo, fR hi);

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::sekai
