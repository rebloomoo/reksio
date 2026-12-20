#pragma once
// the CWindow and CApplication exports no engine code calls, over the parts of the two objects
// the port keeps no other way: the handles, the subsystem pointers, the surface and its error
// code. what the port has elsewhere stays there (Input: +0xa0, +0xb4, +0xc4; Application: the
// window drag +0xb8..+0xc0, +0x78, +0x79; folders(): +0x84). N and W the same code (W masked).
// the Win32 calls (MessageBoxA, GetWindowRect, ClientToScreen) go through WindowOs and the
// DirectDraw objects CreateSurface makes through SurfaceMaker; the port's own (refusedWindowOs,
// refusedSurfaceMaker) refuse each one (strictCrash under BLOOMOO_STRICT=1, the guard takes the
// call's failure). unreachable in RiKN/RiKwA: every function has no reference but the export
// table (its stub's only xref)
#include "engine/ddraw.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::engine {

// CSurface as the getters read it: +8 the error code, +0x18 the depth, +0x1c the screen pointer,
// +0x30 the secondary display. its own exports (engine/surface.cpp, port wave 9c) read the rest:
// +0x10 / +0x14 the screen size, +0x24 the IDirectDraw7, +0x28 the primary
// surface, +0x2c the back buffer. N and W the same code (W masked). unreachable in RiKN/RiKwA:
// every export below has no reference but the export table (its stub's only xref)
struct WindowSurface {
    int32_t error = 0;
    int32_t bpp = 0;
    uintptr_t screen = 0;
    void* secondary = nullptr;
    int32_t width = 0;               // +0x10
    int32_t height = 0;              // +0x14
    DirectDraw* ddraw = nullptr;     // +0x24
    DdSurface* primary = nullptr;    // +0x28
    DdSurface* backBuffer = nullptr; // +0x2c

    // setSecondaryDisplay N 0x1000ecd0 / W 0x1000ed10: +0x30
    void setSecondaryDisplay(void* s) { secondary = s; }
    // Width N 0x1000ece0 (+0x10), Height N 0x1000ecf0 (+0x14), GetScreenSize N 0x1000ed00 (both
    // into the CXSize), GetBPP N 0x1000ed20 (+0x18), GetScreenPtr N 0x1000ed30 (+0x1c)
    int32_t getWidth() const { return width; }
    int32_t getHeight() const { return height; }
    void getScreenSize(int32_t& w, int32_t& h) const {
        w = width;
        h = height;
    }
    int32_t getBpp() const { return bpp; }
    uintptr_t getScreenPtr() const { return screen; }
    // getDirectDrawInterface N 0x1000ed40 (+0x24), GetBackBufferInterface N 0x1000ed50 (+0x2c),
    // GetPrimaryBufferInterface N 0x1000ed60 (+0x28), IsFlippingEnabled N 0x1000eda0 (+0x2c != 0)
    DirectDraw* getDirectDrawInterface() const { return ddraw; }
    DdSurface* getBackBufferInterface() const { return backBuffer; }
    DdSurface* getPrimaryBufferInterface() const { return primary; }
    bool isFlippingEnabled() const { return backBuffer != nullptr; }
    // Blt N 0x1000ed70 / W 0x1000edb0 (src, x, y, rect): the export forwards to CSurface::Blt N
    // 0x100cff40 (stub 0x10007397), the window's present, which the platform does
    // (runtime.cpp); here the forwarding only, through the hook (none: nothing)
    void (*bltHook)(WindowSurface& self, void* src, int32_t x, int32_t y, const void* rect) = nullptr;
    void blt(void* src, int32_t x, int32_t y, const void* rect) {
        if (bltHook) bltHook(*this, src, x, y, rect);
    }
    // Lock N 0x100cfb00 / W 0x100cfb80: a zeroed DDSURFACEDESC2 (+0 0x7c, +4 1, +0x14 1, +0x68
    // 0x200), the primary's Lock(null, desc, 0, 0) (vt 0x64); DDERR_SURFACELOST: Restore (vt 0x6c)
    // and Lock again while DDERR_WASSTILLDRAWING; DDERR_WASSTILLDRAWING: Lock again while it says
    // so; then (any answer) +0x1c = the desc's lpSurface (0 when no Lock wrote it)
    void lock();
    // UnLock N 0x100cfbc0 / W 0x100cfc40: the primary's Unlock(null) (vt 0x80)
    void unlock();
    // EnumDisplayModes N 0x100cfbe0 / W 0x100cfc60: empty
    void enumDisplayModes() {}
    // ShowFPS(CXPoint, CDirectDrawSurface*) N 0x100cfbf0 / W 0x100cfc70: both arguments unread;
    // the frame counter 0x1024b25c 0: QueryPerformanceCounter into 0x1024b250; else the
    // frequency and the counter, a second gone since 0x1024b250 (now - then >= frequency, signed
    // 64 bit): 0x1024b24c = the frame count, the count -1. then "FPS: " + _itoa(0x1024b24c) +
    // "   ", GetDC of the primary (vt 0x44), TextOutA(dc, 10, 10), ReleaseDC (vt 0x68), the count + 1
    void showFps(int32_t x, int32_t y, void* dds, SurfaceOs& os = refusedSurfaceOs());
    // ShowFPS(ulong) N 0x100cfda0 / W 0x100cfe20: sprintf "FPS: %d   " into a 16 byte buffer, GetDC
    // of the primary, TextOutA(dc, 10, 10), ReleaseDC. a text of 16 bytes or more with its nul
    // (a value of 8 digits or more) runs over the stack cookie: the check at the end ends the
    // process (strictCrash, the guard returns)
    void showFps(uint32_t fps, SurfaceOs& os = refusedSurfaceOs());
    // waitForVB N 0x100d0130 / W 0x100d01b0: +0x24's WaitForVerticalBlank(1, 0) (vt 0x58)
    void waitForVB();
};

// the statics of ShowFPS(CXPoint, CDirectDrawSurface*): 0x1024b24c the shown count, 0x1024b250 /
// 0x1024b254 the counter the second started at, 0x1024b25c the frames since
struct FpsStatics {
    int32_t shown = 0;
    int64_t start = 0;
    int32_t frames = 0;
};
FpsStatics& fpsStatics();

// what CWindow+0x70 (the CRefreshScreen) is asked by the forwarding exports
struct RefreshScreenCalls {
    virtual ~RefreshScreenCalls() = default;
    virtual void setBackground(void* object) = 0;              // SetBackground(CGraphicsObject*) N 0x100cc860
    virtual void setBackgroundColor(void* color) = 0;          // SetBackground(CColor*) N 0x100cb830
    virtual void setBackgroundFile(const std::string& name) = 0;  // SetBackground(CXString) N 0x100cc870
    virtual void invalidate(void* object) = 0;                 // Invalidate(CGraphicsObject*) N 0x100cbbe0
    virtual void start() = 0;                                  // vt 100 (0x64), after the ctor
};

// user32 as CWindow calls it
struct WindowOs {
    virtual ~WindowOs() = default;
    virtual int messageBox(uintptr_t hwnd, const std::string& text, const std::string& caption, uint32_t type) = 0;
    virtual bool getWindowRect(uintptr_t hwnd, int32_t rect[4]) = 0;  // false: the rect is not written
    virtual bool clientToScreen(uintptr_t hwnd, int32_t point[2]) = 0;
};
// every call refused: strict stops, the guard answers 0 / false
WindowOs& refusedWindowOs();

// the objects CreateSurface makes; null is operator new's failure
struct SurfaceMaker {
    virtual ~SurfaceMaker() = default;
    virtual WindowSurface* surface() = 0;                    // new CSurface() (stub 0x100066ea)
    virtual void* directDrawSurface() = 0;                   // new CDirectDrawSurface() (stub 0x10006c62)
    virtual RefreshScreenCalls* refreshScreen(bool flag) = 0;  // new CRefreshScreen(window, false) (stub 0x10003026)
    virtual void* secondaryDisplay(uintptr_t hwnd2, int32_t delay) = 0;  // new CSecondaryDisplay(hwnd2, the main window, delay)
};
// every one refused: strict stops, the guard is operator new's null
SurfaceMaker& refusedSurfaceMaker();

struct WindowParts {
    int32_t error = 0;                       // +8
    uintptr_t hwnd = 0;                      // +0x10, the ctor's first argument
    void* application = nullptr;             // +0x18
    void* directDrawSurface = nullptr;       // +0x1c
    bool vmem = false;                       // +0x29, the command line's +0x1c
    uint8_t criticalSection[0x18] = {};      // +0x34, the CRITICAL_SECTION
    void* commandLine = nullptr;             // +0x50, the CCommandLine6
    int32_t commandLineDelay = 0;            // the command line's +0x38, CreateSurface's delay
    uintptr_t mainCursor = 0;                // +0x58
    uintptr_t activeCursor = 0;              // +0x5c
    uintptr_t waitCursor = 0;                // +0x60
    WindowSurface* surface = nullptr;        // +0x6c
    RefreshScreenCalls* refresh = nullptr;   // +0x70
    void* secondary = nullptr;               // +0x74
    void* dxMouse = nullptr;                 // +0x94
    std::vector<void*> mcListeners;          // +0xa4, a CXVector
    void* publicTrash = nullptr;             // +0xa8
    void* pollers = nullptr;                 // +0xb4 as getPollers hands it out

    // the getters N 0x1000f280 .. 0x1000f4b0 (W 0x1000f2c0 .. 0x1000f500)
    void* getCommandLineIfc() const { return commandLine; }          // N 0x1000f280: +0x50
    void* getDXMouseInterface() const { return dxMouse; }            // N 0x1000f2c0: +0x94
    void* getPublicTrashInterface() const { return publicTrash; }    // N 0x1000f2d0: +0xa8
    bool isVMem() const { return vmem; }                             // N 0x1000f2e0: +0x29
    void* getApplicationInterface() const { return application; }    // N 0x1000f2f0: +0x18
    RefreshScreenCalls* getRefreshScreenInterface() const { return refresh; }  // N 0x1000f320: +0x70
    uintptr_t getHwnd() const { return hwnd; }                       // N 0x1000f340: +0x10
    // N 0x1000f350 / 0x1000f360: +0x6c's +0x1c / +0x18; a null surface is a read through null:
    // strictCrash, the guard 0
    uintptr_t getScreenPtr() const;
    int32_t getBpp() const;
    void* getCriticalSectionHandle() { return criticalSection; }     // N 0x1000f370: this + 0x34
    WindowSurface* getSurface() const { return surface; }            // N 0x1000f380: +0x6c
    uintptr_t getMainCursor() const { return mainCursor; }           // N 0x1000f390: +0x58
    void setActiveCursor(uintptr_t c) { activeCursor = c; }          // N 0x1000f3a0: +0x5c
    void setWaitCursor(uintptr_t c) { waitCursor = c; }              // N 0x1000f3b0: +0x60
    void* getPollers() const { return pollers; }                     // N 0x1000f4b0: +0xb4

    // ShowError N 0x10100a70 / W 0x10101300 (caption by value): +8 non-zero: the text, built from
    // "Wystąpił błąd podczas inicjalizacji programu." (0x1019e1b4) and always replaced by the
    // code's (-0x3e6, -0x3e5, 3000, any other); MessageBoxA(+0x10, text, caption, 0); the caption
    // freed. +8 zero: nothing. the texts are cp1250 in the dll, utf-8 here
    void showError(const std::string& caption, WindowOs& os = refusedWindowOs()) const;
    static const char* errorText(int32_t code);

    // CreateSurface N 0x10100d00 / W 0x10101590 (hwnd2): +0x6c a new CSurface, +8 its +8; 0: +0x1c
    // a new CDirectDrawSurface, GetWindowRect(+0x10) and ClientToScreen(the main window's +0x10)
    // of a local rect nothing reads, +0x70 a new CRefreshScreen(this, false) and its vt 100;
    // hwnd2: +0x74 a new CSecondaryDisplay(hwnd2, the main window, +0x50's +0x38), also the
    // surface's +0x30. returns +8. a failed new is null: the CSurface's +8 and the refresh
    // screen's vt 100 are reads through null (strictCrash; the guard returns +8 as it is, or
    // skips the call)
    int32_t createSurface(uintptr_t hwnd2, uintptr_t mainHwnd, SurfaceMaker& make = refusedSurfaceMaker(),
                          WindowOs& os = refusedWindowOs());

    // SetBackground N 0x10101bd0 (CGraphicsObject*), 0x10101be0 (CColor*), 0x10101bf0 (CXString, a
    // copy handed on, the argument freed) and Invalidate N 0x10101ea0: +0x70's (a jmp, this the
    // refresh screen: a null one is a crash in the callee, strictCrash, the guard nothing)
    void setBackground(void* object);
    void setBackgroundColor(void* color);
    void setBackgroundFile(const std::string& name);
    void invalidate(void* object);

    // QuitOnError N 0x10101f90 (two CXStrings by value, a code between): both freed, nothing else
    static void quitOnError(const std::string&, int32_t, const std::string&) {}

    // registerMCListener N 0x10102000 / removeMCListener N 0x10102010: +0xa4's vt 0x2c add (an
    // append, no test) / vt 0x40 remove (the first match)
    void registerMCListener(void* l) { mcListeners.push_back(l); }
    void removeMCListener(void* l);

    // SetDisplayMode N 0x10102e60 (w, h, bpp): the arguments handed to SetDisplayMode N
    // 0x10100f00 (stub 0x10004b7e), the platform's full screen setup (app_main.cpp); here the
    // forwarding only, through the hook (none: nothing)
    void (*displayMode)(int32_t w, int32_t h, int32_t bpp) = nullptr;
    void setDisplayMode(int32_t w, int32_t h, int32_t bpp) {
        if (displayMode) displayMode(w, h, bpp);
    }

    // __get_virtualkey_code N 0x10100b80 (static; vk, lParam): the Win32 virtual keys to the
    // engine's negative codes: 0xd -0x32; 0x10 -0x2d with lParam 0x1d0001, else -0x2c; 0x11 -0x30
    // with lParam 0x2a0001, else -0x2f; 0x20 -0x27; 0x21 -0x34; 0x22 -0x33; 0x23 -0x35; 0x24
    // -0x36; 0x25 -0x2b; 0x26 -0x29; 0x27 -0x2a; 0x28 -0x28; 0x2d -0x38; 0x2e -0x37; any other the
    // key itself
    static int32_t virtualKeyCode(int32_t vk, int32_t lParam);
    // tranlateToChar N 0x10102020 (static; scancode): the DirectInput codes of A..Z, 0..9 and
    // space looked up in that order (the -1 end mark never compared): the character; none: 0
    static char translateToChar(int32_t scancode);
};

// the IDirectInputDevice CDXMouse+8 holds, as release and acquire call it
struct DinputDevice {
    virtual ~DinputDevice() = default;
    virtual uint32_t release() = 0;    // vt 8 Release
    virtual uint32_t acquire() = 0;    // vt 0x1c Acquire
    virtual uint32_t unacquire() = 0;  // vt 0x20 Unacquire
};

// CDXMouse's DirectInput exports. the port opens no device, so +8 stays null: acquire reads
// through it (strictCrash, the guard nothing). unreachable in RiKN/RiKwA: no reference but the
// export table
struct DxMouseParts {
    DinputDevice* device = nullptr;  // +8
    // release N 0x100d41f0 / W 0x100d4270: +8 set: Unacquire, Release, +8 = 0
    void release();
    // acquire N 0x100d4220 / W 0x100d42a0 (flag): 1 Acquire, anything else Unacquire (one call,
    // a tail jump either way)
    void acquire(char flag);
};

// CApplication's getters N 0x1000f990 .. 0x1000f9e0 (W 0x1000fb30 .. 0x1000fb80)
struct ApplicationParts {
    void* animoManager = nullptr;   // +0x14
    void* soundManager = nullptr;   // +0x18
    void* commandLine = nullptr;    // +0x1c
    void* mcApplication = nullptr;  // +0x4c
    uintptr_t instance = 0;         // +0x54
    void* getAnimoManagerIfc() const { return animoManager; }
    void* getSoundManagerIfc() const { return soundManager; }
    void* getCommandLine() const { return commandLine; }
    void* getMCApplicationIfc() const { return mcApplication; }
    uintptr_t getAppInstance() const { return instance; }
};

}
