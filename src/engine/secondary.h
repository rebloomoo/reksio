#pragma once
// CSecondaryDisplay (CWindow+0x74): a second window that shows what the first one presented,
// `delay` ms late. made only by CWindow::CreateSurface N 0x10100d00 / W 0x10101590 for a non-null
// second HWND, which the exe makes only with both the `window` and `delay <n>` (n > 0) command
// line tokens: unreachable with the shipped setup. the port has no second window: what the
// second window's client area would show is kept in `shown`
#include "gfx/surface.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace bloomoo::engine {

class SecondaryDisplay {
public:
    // CSurfaceInfo (0x1c bytes): +0 the CHiResTimer tick, +4 a CDirectDrawSurface with the
    // presented rect's pixels, +8 a CXRect (+0xc..+0x18) where it was
    struct Info {
        uint32_t time = 0;
        gfx::Surface surface;
        gfx::Rect rect;
    };
    // CSecondaryDisplay(HWND, CWindow*, int) N 0x100268d0 / W 0x10026c20: +0 the HWND, +8 the
    // window, +0x10 the delay, +0x14 1, +4 a CSurface(hwnd, the screen size), +0xc a
    // CXArray(0x65, 0.75)
    SecondaryDisplay(int screenW, int screenH, int delay);
    // ~CSecondaryDisplay N 0x10026dd0 / W 0x10027120: flush(-1, false), the list, the CSurface
    ~SecondaryDisplay();

    // addSurface (update) N 0x10026ae0 / W 0x10026e30, from CSurface::Blt(src, x, y, rect) N
    // 0x100cff40 in window mode: a new surface of the rect's size, Blt of that rect of src into
    // it, an info of now, the surface and the rect appended
    void update(const gfx::Surface& src, const gfx::Rect& r, uint32_t now);
    // redraw(CSurfaceInfo*) N 0x100269e0 / W 0x10026d30: the info's surface Blt (no source
    // rect, flags 0) to the client rect's origin plus the info's rect, x0, y0 and its size; a
    // lost surface is restored and the Blt tried again; +0x14 cleared
    void redraw(Info* info);
    // flush(n, bool) N 0x10026c70 / W 0x10026fc0: 0 nothing; -1 the whole list; over a copy of
    // the list, the first n infos: redraw when the bool, out of the list, surface and info freed
    void flush(int n, bool redrawThem);
    // getSurfaceToRedraw N 0x10026d30 / W 0x10027080 (lst): i walks from 0 while i + 1 < count - 1
    // and info[i]'s time + delay < now; c = the last i + 1. c > 1: info[c - 2] is kept, the c - 2
    // before it flushed with redraw, and it is returned; else info[0] when +0x14 is set (slot 0 of
    // an empty list is the CXArray's zeroed buffer: null), else null
    Info* surfaceToRedraw(uint32_t now);
    // redraw() N 0x10026e20 / W 0x10027170, from CWindow::Tick 0x101010d0 after Redraw(0)
    void redraw(uint32_t now);

    int delay() const { return delay_; }
    bool pending() const { return pending_; }
    const std::vector<std::unique_ptr<Info>>& list() const { return list_; }
    // the second window's client area (the port has no window of it)
    gfx::Surface shown;

private:
    int delay_;
    bool pending_ = true;
    std::vector<std::unique_ptr<Info>> list_;
};

}
