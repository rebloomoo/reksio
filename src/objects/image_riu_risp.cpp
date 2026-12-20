// the IMAGE code riu and risp share (PIKLIB71 / PIKLib61, read with rea ghidra): CMC_Image_Runner's in-place LOAD
#include "objects/image.h"
#include <cstdio>
#include "engine/engine.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "objects/sequence.h"

namespace bloomoo::objects {


// CMC_Image_Runner::load 0x100547a0 (listing): getImage (0x100282b0), getParameterString(0) (vt 0x38), CImage vt 0x98
// Load(name, true) (0x100547bd PUSH 1) on that CImage, the string flushed. no CMC_Image::load, no resources: the
// CImage's pixels, size, position and name are the new file's, the rest of it (visibility, opacity, anchor, clip,
// flips, the monitor flag, releaseAfterUse) is as it was. unreachable in riu: no riu script calls LOAD on an IMAGE
void imageLoadInPlaceRiu(Image& im, const std::string& file) {
    Image* p = im.img_;
    touchFreedGfx(p, "CMC_Image_Runner::load 0x100547a0 (vt 0x98 of a CImage already deleted)");
    const bool vis = p->visible;
    const uint8_t op = p->opacity;
    const int ax = p->anchorX, ay = p->anchorY;
    const gfx::Rect cl = p->clip;
    const bool fh = p->flippedH, fv = p->flippedV;
    const bool mon = p->monitorCollisions;
    const bool rau = p->releaseAfterUse;
    p->initImage(file, true, true);
    p->visible = vis;
    p->opacity = op;
    p->anchorX = ax;
    p->anchorY = ay;
    p->clip = cl;
    p->flippedH = fh;
    p->flippedV = fv;
    p->monitorCollisions = mon;
    p->releaseAfterUse = rau;
}

}
