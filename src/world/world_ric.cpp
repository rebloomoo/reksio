// ric's World.dll (RiC-Patched/World.dll, md5 db8b068d...) where CMC_World differs from riwc's: the link helper of
// JOIN. read with rea ghidra (decompiles and listings)
#include "objects/x87_math.h"
#include "world/world.h"
#include "world/wnum.h"

namespace bloomoo::riwc::world {


// 0x100033e0: JOIN's link helper, ISekai::Join with 8 arguments (ric's ?Join@ISekai@@QAEJKKMMMMMM@Z, iat 0x100116dc):
// the anchor flipped (fsub 400.0f 0x10011884, 300.0f 0x10011888 fsub y) and the two limits times 0.017453292f
// (0x10011b48), each fstp dword as its argument. riwc's 0x100033e0 passes the axis as three more floats. reached in
// ric: Miotly's WORLD^JOIN x8 (0x1000e500)
void CMC_World::joinRic(ulong a, ulong b, float x, float y, float e, float f, float lo, float hi) {
    const double rad = 0.017453292f;
    sekai_->Join(a, b, flipX(x), flipY(y), e, f, wn::f(wn::fmul(lo, rad)), wn::f(wn::fmul(hi, rad)));
}

}  // namespace bloomoo::riwc::world
