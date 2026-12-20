// CSurface's and CDirectDrawSurface's exports over the DirectDraw interfaces (engine/ddraw.h).
// unreachable in RiKN/RiKwA: no reference but the export table
#include "engine/game.h"
#include "engine/window.h"

#include "objects/behaviour.h"

#include <cstdio>

namespace bloomoo::engine {

namespace {
void refuse(const char* what) {
    if (objects::strictMode()) objects::strictCrash(what);
}

struct RefusedDdSurface : DdSurface {
    int32_t getDC(uintptr_t*) override {
        refuse("IDirectDrawSurface7::GetDC (refused: DirectDraw)");
        return kEFail;
    }
    int32_t isLost() override {
        refuse("IDirectDrawSurface7::IsLost (refused: DirectDraw)");
        return kEFail;
    }
    int32_t lock(const void*, DdSurfaceDesc*, uint32_t, uintptr_t) override {
        refuse("IDirectDrawSurface7::Lock (refused: DirectDraw)");
        return kEFail;
    }
    int32_t releaseDC(uintptr_t) override {
        refuse("IDirectDrawSurface7::ReleaseDC (refused: DirectDraw)");
        return kEFail;
    }
    int32_t restore() override {
        refuse("IDirectDrawSurface7::Restore (refused: DirectDraw)");
        return kEFail;
    }
    int32_t unlock(const void*) override {
        refuse("IDirectDrawSurface7::Unlock (refused: DirectDraw)");
        return kEFail;
    }
};

struct RefusedDirectDraw : DirectDraw {
    int32_t waitForVerticalBlank(uint32_t, uintptr_t) override {
        refuse("IDirectDraw7::WaitForVerticalBlank (refused: DirectDraw)");
        return kEFail;
    }
};

struct RefusedSurfaceOs : SurfaceOs {
    bool queryPerformanceCounter(int64_t*) override {
        refuse("QueryPerformanceCounter (refused: CSurface::ShowFPS 0x100cfbf0)");
        return false;
    }
    bool queryPerformanceFrequency(int64_t*) override {
        refuse("QueryPerformanceFrequency (refused: CSurface::ShowFPS 0x100cfbf0)");
        return false;
    }
    bool textOut(uintptr_t, int32_t, int32_t, const std::string&) override {
        refuse("TextOutA (refused: CSurface::ShowFPS)");
        return false;
    }
};
}

DdSurface& refusedDdSurface() {
    static RefusedDdSurface s;
    return s;
}

DirectDraw& refusedDirectDraw() {
    static RefusedDirectDraw d;
    return d;
}

SurfaceOs& refusedSurfaceOs() {
    static RefusedSurfaceOs o;
    return o;
}

FpsStatics& fpsStatics() {
    static FpsStatics s;
    return s;
}

void WindowSurface::lock() {
    DdSurfaceDesc desc;
    desc.size = 0x7c;
    desc.flags = 1;
    desc.backBufferCount = 1;
    desc.caps = 0x200;
    if (!primary) {
        refuse("CSurface::Lock 0x100cfb00 (+0x28 null)");
        return;
    }
    int32_t hr = primary->lock(nullptr, &desc, 0, 0);
    if (hr == kDdErrSurfaceLost)
        primary->restore();
    else if (hr != kDdErrWasStillDrawing) {
        screen = desc.surface;
        return;
    }
    do hr = primary->lock(nullptr, &desc, 0, 0);
    while (hr == kDdErrWasStillDrawing);
    screen = desc.surface;
}

void WindowSurface::unlock() {
    if (!primary) {
        refuse("CSurface::UnLock 0x100cfbc0 (+0x28 null)");
        return;
    }
    primary->unlock(nullptr);
}

void WindowSurface::waitForVB() {
    if (!ddraw) {
        refuse("CSurface::waitForVB 0x100d0130 (+0x24 null)");
        return;
    }
    ddraw->waitForVerticalBlank(1, 0);
}

void WindowSurface::showFps(int32_t, int32_t, void*, SurfaceOs& os) {
    DdSurface* s = primary;  // read first (ebx)
    FpsStatics& st = fpsStatics();
    if (st.frames == 0)
        os.queryPerformanceCounter(&st.start);
    else {
        // the two locals are the stack's when a call fails: 0 here
        int64_t freq = 0, now = 0;
        os.queryPerformanceFrequency(&freq);
        os.queryPerformanceCounter(&now);
        int64_t gone = (int64_t)((uint64_t)now - (uint64_t)st.start);
        if (gone >= freq) {
            st.shown = st.frames;
            st.frames = -1;
        }
    }
    // "FPS: " (0x1019cec8), the _itoa text strcat'ed (its buffer right after: the copy runs
    // forward over a gap of 11 bytes, as a plain copy), "   " (0x1019cec4) at the end
    // risp 0x10056000 (fpsTextNoPad): "FPS: " (0x100a2764) and the _itoa text only, no "   " after it
    std::string text = "FPS: " + std::to_string(st.shown) + (game().fpsTextNoPad ? "" : "   ");
    if (!s) {
        refuse("CSurface::ShowFPS 0x100cfbf0 (+0x28 null)");
        return;
    }
    uintptr_t dc = 0;  // the stack's when GetDC fails: 0 here
    s->getDC(&dc);
    os.textOut(dc, 10, 10, text);
    s->releaseDC(dc);
    st.frames++;
}

void WindowSurface::showFps(uint32_t fps, SurfaceOs& os) {
    DdSurface* s = primary;
    char buf[32];
    std::snprintf(buf, sizeof buf, "FPS: %d   ", (int32_t)fps);  // 0x1019ced0
    std::string text = buf;
    if (!s) {
        refuse("CSurface::ShowFPS 0x100cfda0 (+0x28 null)");
        return;
    }
    uintptr_t dc = 0;
    s->getDC(&dc);
    os.textOut(dc, 10, 10, text);
    s->releaseDC(dc);
    // sprintf into 16 bytes at esp + 8, the cookie right after
    if (text.size() + 1 > 16) refuse("CSurface::ShowFPS 0x100cfda0 (the text runs over the stack cookie)");
}

void DdSurfaceParts::release() {
    if (!dds) {
        refuse("CDirectDrawSurface::Release 0x100b2980 (+0x15c null)");
        return;
    }
    dds->unlock(nullptr);
}

uintptr_t DdSurfaceParts::getDC() {
    if (dc == 0) {
        if (!dds) {
            refuse("CDirectDrawSurface::getDC 0x100b2cb0 (+0x15c null)");
            return dc;
        }
        dds->getDC(&dc);
    }
    return dc;
}

void DdSurfaceParts::releaseDC() {
    if (!dds) {
        refuse("CDirectDrawSurface::releaseDC 0x100b2ce0 (+0x15c null)");
        return;
    }
    dds->releaseDC(dc);
    dc = 0;
}

}
