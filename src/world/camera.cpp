// the camera sub-object of CMC_World (+0x5c, vtable 0x10013818), World.dll 0x1000f800..0x1000fa9f. rea decompile, and
// the rea listing of 0x1000f8c0 for which sums are stored as floats and which stay on the x87 stack
#include "objects/x87_math.h"
#include "world/world.h"
#include "world/wnum.h"

namespace bloomoo::riwc::world {


// 0x1000f800: anchor and offsets 400/300 (0x43c80000, 0x43960000), background 0..800 x 0..600 with widths 800/600,
// everything else 0 except +0xa4/+0xa8, which nothing writes
Camera::Camera() {
    anchorX = 400.0f;
    offX = 400.0f;
    anchorY = 300.0f;
    offY = 300.0f;
    refX = 0;
    refY = 0;
    unused94 = 0;
    unused98 = 0;
    bkgX = 0;
    bkgY = 0;
    flags = 0;
    refId = 0;
    unused1c[0] = unused1c[1] = unused1c[2] = unused1c[3] = 0;
    maxY = 600.0f;
    widthY = 600.0f;
    minY = 0;
    maxX = 800.0f;
    minX = 0;
    widthX = 800.0f;
}

// 0x1000f8b0: only puts the vptr 0x10013818 back
Camera::~Camera() = default;

// 0x1000f890: the deleting dtor, slot 0 of 0x10013818. the camera lives inside CMC_World, nothing calls it with the
// delete bit; reached in riwc through the vtable the ctor stores ([W-vt] 1000f890<vt:10013818<1000f800)
void Camera::deletingDtor(Camera* self, uint8_t flags) {
    self->~Camera();
    if ((flags & 1) != 0) ::operator delete(self);
}

// 0x1000f8c0(x, y, dt), ret 0xc: dt is never read.
// px = x + 400 and py = 300 - y are stored as floats (0x1000f8dd, 0x1000f8f4); bx = (px - anchorX) * fx and by are
// stored (0x1000f91c, 0x1000f948). dx is stored as a float local (0x1000f96d, 0x1000f98d, or the 0 at 0x1000f995); dy
// stays on the x87 stack unrounded and is used as it is by bkgY and by py. the lower bounds are `<` (test ah,1: a nan
// counts as below), the upper ones `<=` (test ah,0x41: a nan counts as inside); maxX - 800 and maxY - 600 are not
// rounded either. offX = px - x (the x still on the stack) and offY = y + py
void Camera::update(float x, float y, float) {
    float px = wn::f(wn::fadd(x, 400.0));   // 0x1000f8cb
    float py = wn::f(wn::fsub(300.0, y));   // 0x1000f8e7
    const bool sx = (flags & 1) != 0;        // 0x1000f8da seta dl
    const bool sy = (flags & 2) != 0;        // 0x1000f8f1 seta bl
    const double fx = sx ? 1.0 : 0.0;        // 0x10013824 / 0x1001286c
    const float bx = wn::f(wn::fmul(wn::fsub(px, anchorX), fx));
    bkgX = bx;
    const double fy = sy ? 1.0 : 0.0;
    const float by = wn::f(wn::fmul(wn::fsub(py, anchorY), fy));
    bkgY = by;

    float dx;
    if (bx < minX || bx != bx || minX != minX) {  // 0x1000f956 fcomp, test ah,1 (c0 set by less and unordered)
        dx = wn::f(wn::fsub(minX, bx));
    } else {
        const double edge = wn::fsub(maxX, 800.0);       // 0x1000f976
        if (bx < edge || bx == edge || bx != bx || edge != edge) {  // 0x1000f980, test ah,0x41
            dx = 0;
        } else {
            dx = wn::f(wn::fsub(edge, bx));
        }
    }
    double dy;
    if (by < minY || by != by || minY != minY) {  // 0x1000f9a1
        dy = wn::fsub(minY, by);
    } else {
        const double edge = wn::fsub(maxY, 600.0);  // 0x1000f9b7
        if (by < edge || by == edge || by != by || edge != edge) {  // 0x1000f9c1
            dy = 0.0;
        } else {
            dy = wn::fsub(edge, by);
        }
    }
    bkgX = wn::f(wn::fadd(bx, dx));  // 0x1000f9e2
    bkgY = wn::f(wn::fadd(by, dy));  // 0x1000f9ee
    if (sx) px = wn::f(wn::fsub(anchorX, dx));  // 0x1000fa00
    if (sy) py = wn::f(wn::fsub(anchorY, dy));  // 0x1000fa11
    refX = px;
    refY = py;
    offX = wn::f(wn::fsub(px, x));  // 0x1000fa2e
    offY = wn::f(wn::fadd(y, py));  // 0x1000fa3e
}

// 0x1000fa50: +0xac = flags
void Camera::setFlags(uint32_t f) { flags = f; }

// 0x1000fa60: the four limits and the two widths nothing reads
void Camera::setBkgSize(float mnX, float mxX, float mnY, float mxY) {
    minX = mnX;
    widthX = std::fabs(wn::f(wn::fsub(mxX, mnX)));
    maxX = mxX;
    minY = mnY;
    maxY = mxY;
    widthY = std::fabs(wn::f(wn::fsub(mxY, mnY)));
}

}  // namespace bloomoo::riwc::world
