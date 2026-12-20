// the scale step of CMC_Canvas_Runner::save and CMC_CanvasObserver_Runner::save in riwc and ric (riwc and ric, read
// with rea ghidra): the scales as doubles into CGraphicsObject::Scale (gfx/scale_riwc_ric.cpp)
#include "objects/savescale_riwc_ric.h"

#include "engine/game_riwc.h"
#include "formats/image.h"

namespace bloomoo::objects {

// the save handlers' scale test (riwc 0x1005c69d / 0x1005eca6, ric 0x10057291 / 0x100599fa): fcomp with 1.0 and test ah, 0x40, so
// a NaN counts as 1.0; Scale only when sx or sy is neither
static bool saveScales(double sx, double sy) {
    auto one = [](double v) { return v == 1.0 || v != v; };
    return !(one(sx) && one(sy));
}

// CMC_Canvas_Runner::save riwc 0x1005c500 / ric 0x100570f0 (the same once the offsets are masked): file, sx, sy as doubles (1.0 without), the rect x0, y0, x1,
// y1 read as soon as there are more than 3 arguments. a rect with width and height: a new
// CGraphicsObject, Copy of the CCanvas (+0x4c) and crop; else the CCanvas itself. Scale(sx, sy)
// 0x10030520, Save(file, 0) (vt 0xbc), and then the object is deleted: without a crop that is the
// canvas's own CCanvas, which the CMC_Canvas still points at
bool canvasSaveScaleRiwc(formats::Bitmap& target, double sx, double sy, bool isCopy) {
    if (saveScales(sx, sy)) gfx::scaleRiwc(target, sx, sy);
    return !isCopy;
}

// CMC_CanvasObserver_Runner::save riwc 0x1005eb00 / ric 0x10059850 (ric read with its listing): the same order on a Copy 0x1002d670 of the surface
// last drawn into (+0x140), cropped for a rect with width and height (0x1002d4c0), Scale, Save,
// delete
void observerSaveScaleRiwc(formats::Bitmap& copy, double sx, double sy) {
    if (saveScales(sx, sy)) gfx::scaleRiwc(copy, sx, sy);
}

}
