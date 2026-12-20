#pragma once
// CDirectDrawSurface::Blt(CDirectDrawSurface* src, CXRect* srcRect, CXRect* dstRect) N 0x100b29a0 /
// W 0x100b33b0 (the same masked): the source's surface (+0x15c) IsLost (vt 0x60) DDERR_SURFACELOST:
// Restore (vt 0x6c); the rects as RECTs (null for none); this surface's Blt (vt 0x14) of
// (dstRect, src, srcRect, 0, 0); DDERR_SURFACELOST: Restore, the owner (+0x158) SetDestiny(this)
// and Redraw (vt 0xac), the Blt again. its one caller is CSecondaryDisplay::addSurface N
// 0x10026ae0 (lst 0x10026b96, the stub 0x100026a3), unreachable in RiKN/RiKwA (secondary.h).
// the port's surfaces are pixel buffers that are never lost. a Blt with flags 0 stretches when the
// rects differ in size and fails on a rect outside its surface: neither is modelled (the driver's),
// so both are strict stops, and the guard copies what falls inside at the destination's corner
#include "gfx/surface.h"

namespace bloomoo::gfx {

void ddsBlt(Surface& dst, const Surface& src, const Rect* srcRect, const Rect* dstRect);

}
