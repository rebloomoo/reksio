#pragma once
// CRefreshScreen's and CDirectDrawSurface's dead exports over the port's Canvas (the window's
// CRefreshScreen) and Surface (a CDirectDrawSurface's pixels). N and W the same code (W masked).
// unreachable in RiKN/RiKwA: each body's only reference is its stub, whose only one is the export
// table
#include "gfx/canvas.h"

#include <memory>

namespace bloomoo::gfx {

// validate N 0x1001cc80 / W 0x1001cfd0: a jmp to the region list's (+0x17c) vt 0x54, CRefreshRegion
// N 0x100c9500 (stub 0x1000745a; W 0x100c9580, stub 0x1000752c): +0x20 = 0, every rect deleted
// (vt 0(1)), removeAll
void refreshValidate(Canvas& c);
// getRefreshList N 0x1001cc90 (+0x17c), getRefreshCounter N 0x1001cca0 (+0x168),
// getRefreshDestiny N 0x1001ccb0 (+0x15c, the surface __redraw drew into last), GetLocalDestiny
// N 0x1001ccc0 (+0x178)
inline Canvas::RefreshRegions* refreshGetList(Canvas& c) { return &c.regions; }
inline int32_t refreshGetCounter(const Canvas& c) { return c.refreshCounter; }
inline Surface* refreshGetDestiny(const Canvas& c) { return c.lastFrame; }
inline Surface* refreshGetLocalDestiny(const Canvas& c) { return c.localDestiny; }

// new CDirectDrawSurface(window) (stub 0x100031b6) as _catch makes it; null is operator new's
// failure
struct DdsMaker {
    virtual ~DdsMaker() = default;
    virtual std::unique_ptr<Surface> make() = 0;
};
// refused: strictCrash, the guard null
DdsMaker& refusedDdsMaker();

// _catch N 0x100cb570 / W 0x100cb5f0: +0x174 set: +0x170 null: a new CDirectDrawSurface(+0x158)
// into it (a failed new: 0), then CDirectDrawSurface::Blt(+0x170, +0x174, 0, 0, null) (a null
// +0x170 reads its +0x15c through null: strictCrash, the guard skips the blit). returns +0x170.
// +0x174 is 0 from the ctor and never written, so the dll returns +0x170, 0
Surface* refreshCatch(Canvas& c, DdsMaker& make = refusedDdsMaker());
// _release N 0x100cb660 / W 0x100cb6e0: +0x170 set: deleted (vt 0(1)), 0
void refreshRelease(Canvas& c);
// setBackground(CDirectDrawSurface*) N 0x100cb840 / W 0x100cb8c0: the background manager's
// setBackground N 0x100ca300 inlined (the old surface deleted, +0x14 = s, mode 0, checkScrollMode):
// Canvas::setBackgroundSurface with the surface's own position. the current background itself
// is deleted before it is stored (a use after free: strictCrash, the guard as for any surface)
void refreshSetBackground(Canvas& c, const Surface* s, int x, int y);
// Empty N 0x100cbfd0 / W 0x100cc050: a jmp to the queue's (+0x190) vt 0x50, CValidationQuene::
// removeAll
inline void refreshEmpty(Canvas& c) { c.empty(); }
// GetFlags N 0x100cbfe0 / W 0x100cc060 and getIndex N 0x100cc140 / W 0x100cc1c0 over +0x190
inline int refreshGetFlags(const Canvas& c, const Drawable* d) { return c.elementFlags(d); }
inline int refreshGetIndex(const Canvas& c, const Drawable* d) { return c.indexOf(d); }

// CDirectDrawSurface::Blt N 0x100265d0 / W 0x10026920 (src, x, y, rect): the export forwards to
// CDirectDrawSurface::Blt N 0x100b2e00 (stub 0x1000196a), `bltFast`; a null rect is BltFast's
// whole source (the body tests the rect against the source only when there is one)
void ddsBltExport(Surface& dst, const Surface& src, int x, int y, const Rect* rect);

}
