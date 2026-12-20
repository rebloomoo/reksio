#pragma once
// the DirectDraw objects CSurface and CDirectDrawSurface call, and the OS calls of CSurface::ShowFPS,
// as interfaces. the port makes none of them (CWindow::CreateSurface's new CSurface and new
// CDirectDrawSurface are refused, window.h), so the pointers the dll keeps stay null: a call through
// one is a read through null (strictCrash under BLOOMOO_STRICT=1, the guard skips it). the refused*
// objects refuse every call (strictCrash, the guard answers E_FAIL / false and writes nothing).
// unreachable in RiKN/RiKwA: the functions that call them have no reference but the export table
#include <cstdint>
#include <string>

namespace bloomoo::engine {

constexpr int32_t kDdErrSurfaceLost = (int32_t)0x887601c2;     // DDERR_SURFACELOST
constexpr int32_t kDdErrWasStillDrawing = (int32_t)0x8876021c; // DDERR_WASSTILLDRAWING
constexpr int32_t kEFail = (int32_t)0x80004005;                // what a refused call answers

// the DDSURFACEDESC2 (0x7c bytes) CSurface::Lock fills in: the fields it writes or reads, the rest
// zero (the memset)
struct DdSurfaceDesc {
    uint32_t size = 0;             // +0
    uint32_t flags = 0;            // +4
    uint32_t backBufferCount = 0;  // +0x14
    uintptr_t surface = 0;         // +0x24 lpSurface, what Lock hands back
    uint32_t caps = 0;             // +0x68 ddsCaps.dwCaps
};

// IDirectDrawSurface7 as the dll calls it (the vtable slots)
struct DdSurface {
    virtual ~DdSurface() = default;
    virtual int32_t getDC(uintptr_t* hdc) = 0;                                       // vt 0x44
    virtual int32_t isLost() = 0;                                                    // vt 0x60
    virtual int32_t lock(const void* rect, DdSurfaceDesc* desc, uint32_t flags, uintptr_t event) = 0;  // vt 0x64
    virtual int32_t releaseDC(uintptr_t hdc) = 0;                                    // vt 0x68
    virtual int32_t restore() = 0;                                                   // vt 0x6c
    virtual int32_t unlock(const void* rect) = 0;                                    // vt 0x80
};
DdSurface& refusedDdSurface();

// IDirectDraw7 as the dll calls it
struct DirectDraw {
    virtual ~DirectDraw() = default;
    virtual int32_t waitForVerticalBlank(uint32_t flags, uintptr_t event) = 0;  // vt 0x58
};
DirectDraw& refusedDirectDraw();

// kernel32 and gdi32 as CSurface::ShowFPS calls them
struct SurfaceOs {
    virtual ~SurfaceOs() = default;
    virtual bool queryPerformanceCounter(int64_t* out) = 0;    // false: *out not written
    virtual bool queryPerformanceFrequency(int64_t* out) = 0;
    virtual bool textOut(uintptr_t hdc, int32_t x, int32_t y, const std::string& text) = 0;
};
SurfaceOs& refusedSurfaceOs();

// CDirectDrawSurface (0x16c bytes, a CGraphicsObject) as its own exports read it: +0x158 the object
// it was made for (redrawn into it after a lost surface), +0x15c the IDirectDrawSurface7, +0x168
// the DC getDC took. the pixels are gfx::Surface's (gfx/refreshscreen.h has the Blt export).
// N and W the same code (W masked)
struct DdSurfaceParts {
    void* applied = nullptr;   // +0x158
    DdSurface* dds = nullptr;  // +0x15c
    uintptr_t dc = 0;          // +0x168

    // the ctors CDirectDrawSurface(CWindow*) N 0x100b26a0 / W 0x100b30b0 and (CWindow*, CXSize, bpp, bool)
    // N 0x100b27e0 / W 0x100b31f0 null +0x158..+0x168 (these members' defaults); the second's size, bpp
    // and create_surface are the port's gfx::Surface
    // GetDirectDrawSurfaceInterface N 0x100b2960 / W 0x100b3370 (port-rikn): +0x15c
    DdSurface* getDirectDrawSurfaceInterface() const { return dds; }
    // applyToRestore N 0x100b2c90 / W 0x100b36a0 (port-rikn): +0x158 = the object
    void applyToRestore(void* o) { applied = o; }
    // SetDirectDrawSurfaceInterface N 0x100b2970 / W 0x100b3380: +0x15c
    void setDirectDrawSurfaceInterface(DdSurface* s) { dds = s; }
    // getApplied N 0x100b2ca0 / W 0x100b36b0: +0x158
    void* getApplied() const { return applied; }
    // Release N 0x100b2980 / W 0x100b3390: +0x15c's Unlock(null) (vt 0x80), nothing released
    void release();
    // getDC N 0x100b2cb0 / W 0x100b36c0: +0x168 0: GetDC(&+0x168) (vt 0x44); returns +0x168
    uintptr_t getDC();
    // releaseDC N 0x100b2ce0 / W 0x100b36f0: ReleaseDC(+0x168) (vt 0x68), +0x168 = 0
    void releaseDC();
};

}
