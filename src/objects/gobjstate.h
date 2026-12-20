#pragma once
// the CGraphicsObject part of a TEXT (CMultilineText6), CANVAS (CCanvas), PATTERN (CPattern) or
// VIRTUALGRAPHICSOBJECT (CVirtualGraphicsObject) as the static and dynamic filters reach it. the
// four classes keep the base slots the filters call: GetDataPtr (vt 0x4c, +0x44), unpack (0x2c),
// Size (0xcc, +0x38 / +0x3c), setSize (0xd0), GetPosition (0xd8, +0x7c / +0x80), SetPosition
// (0x60 -> 0x64, the anchor +0x84 / +0x88 subtracted, 0 here), SetOpacity (0x3c, +0xf8),
// getPosition (0xd4) and setPosition (0x58); only Move (vt 0x6c) is CMultilineText6's own
// (0x100c4b40). the slots, N: CGraphicsObject 0x1019296c, CMultilineText6 0x1019b78c, CCanvas
// 0x10198aec, CPattern 0x10193954, CVirtualGraphicsObject 0x1019cf54 (W the same slots, the
// Invalidate slot +4). the CANVAS_OBSERVER's screen (CRefreshScreen, gfx::ScreenObject) is a fifth:
// its vtable keeps the same base slots, its +0x44 null
#include "formats/image.h"
#include "gfx/canvas.h"

#include <memory>

namespace bloomoo::objects {

// one of the kinds above (an IMAGE and an ANIMO have their own paths)
bool gobjOther(const gfx::Drawable* d);
// Size (vt 0xcc)
void gobjSize(const gfx::Drawable* d, int& w, int& h);
// Width / Height (vt 0xc4 / 0xc8): +0x38 / +0x3c, the VGO's ask its mask (0x100049a8)
int gobjWidth(const gfx::Drawable* d);
int gobjHeight(const gfx::Drawable* d);
// GetDataPtr (vt 0x4c) with +0xb0 as its alpha: the CCanvas's buffer, the CPattern's own (made by
// CGraphicsObject(window, w, h, bpp) 0x100bce10, never drawn: CPattern::Redraw 0x100c6870 draws the
// cells straight onto its destiny); null for a CMultilineText6 and a CVirtualGraphicsObject (the
// CGraphicsObject(window) ctor's 0, their redraws draw their lines / the source)
formats::Bitmap* gobjData(gfx::Drawable* d);
// what a backup keeps of +0x44 / +0xb0 (the pointers; a CCanvas buffer is a copy here)
std::shared_ptr<formats::Bitmap> gobjDataRef(gfx::Drawable* d);
// +0x44 and +0xb0 replaced (null: no data)
void gobjSetData(gfx::Drawable* d, std::shared_ptr<formats::Bitmap> b);
// setSize (vt 0xd0, 0x100bb8f0): +0x38 / +0x3c only
void gobjSetSize(gfx::Drawable* d, int w, int h);
// GetPosition (vt 0xd8, 0x100132e0)
void gobjPosition(const gfx::Drawable* d, int& x, int& y);
// SetPosition (vt 0x60 -> 0x64, 0x100b93d0): +0x7c / +0x80 minus the anchor (0), the collision
// inspector told when +0x140
void gobjSetPosition(gfx::Drawable* d, int x, int y);
// Move (vt 0x6c): CGraphicsObject::Move 0x100b9420 adds to +0x7c / +0x80 (the bounding boxes
// invalidated, the inspector told); CMultilineText6::Move 0x100c4b40 moves the justify rect and
// justifies again (setJustify vt 0x124 with +0x184, +0x180)
void gobjMove(gfx::Drawable* d, int dx, int dy);
// the clipping rect (+0x58..+0x64)
gfx::Rect gobjClip(const gfx::Drawable* d);
// SetOpacity (vt 0x3c, 0x10012f20): +0xf8
void gobjSetOpacity(gfx::Drawable* d, uint8_t o);

}
