#include "engine/window.h"

#include "objects/behaviour.h"

#include <algorithm>
#include <cstdio>

namespace bloomoo::engine {

namespace {
void refuse(const char* what) {
    if (objects::strictMode()) objects::strictCrash(what);
}

struct RefusedWindowOs : WindowOs {
    // CWindow::ShowError 0x10100a70 (W 0x10101300, riwc 0x100e8fc0): MessageBoxA(hwnd, text, caption, 0) and the
    // call goes on, the dll does not crash there. the box goes to stderr in both modes, as World's and Sekai's do;
    // MB_OK's box gives IDOK
    int messageBox(uintptr_t, const std::string& text, const std::string& caption, uint32_t) override {
        std::fprintf(stderr, "%s: %s\n", caption.c_str(), text.c_str());
        return 1;
    }
    bool getWindowRect(uintptr_t, int32_t*) override {
        refuse("GetWindowRect (refused: CWindow::CreateSurface 0x10100d00)");
        return false;
    }
    bool clientToScreen(uintptr_t, int32_t*) override {
        refuse("ClientToScreen (refused: CWindow::CreateSurface 0x10100d00)");
        return false;
    }
};

struct RefusedSurfaceMaker : SurfaceMaker {
    WindowSurface* surface() override {
        refuse("CSurface::CSurface (refused: DirectDraw, CWindow::CreateSurface 0x10100d00)");
        return nullptr;
    }
    void* directDrawSurface() override {
        refuse("CDirectDrawSurface::CDirectDrawSurface (refused: DirectDraw, CWindow::CreateSurface 0x10100d00)");
        return nullptr;
    }
    RefreshScreenCalls* refreshScreen(bool) override {
        refuse("CRefreshScreen::CRefreshScreen (refused: DirectDraw, CWindow::CreateSurface 0x10100d00)");
        return nullptr;
    }
    void* secondaryDisplay(uintptr_t, int32_t) override {
        refuse("CSecondaryDisplay::CSecondaryDisplay (refused: DirectDraw, CWindow::CreateSurface 0x10100d00)");
        return nullptr;
    }
};
}

WindowOs& refusedWindowOs() {
    static RefusedWindowOs o;
    return o;
}

SurfaceMaker& refusedSurfaceMaker() {
    static RefusedSurfaceMaker m;
    return m;
}

uintptr_t WindowParts::getScreenPtr() const {
    if (!surface) {
        refuse("CWindow::GetScreenPtr 0x1000f350 (+0x6c null)");
        return 0;
    }
    return surface->screen;
}

int32_t WindowParts::getBpp() const {
    if (!surface) {
        refuse("CWindow::GetBpp 0x1000f360 (+0x6c null)");
        return 0;
    }
    return surface->bpp;
}

const char* WindowParts::errorText(int32_t code) {
    if (code == -0x3e6) return "Nieprawidłowe działanie karty graficznej.";  // 0x1019e12c
    if (code == -0x3e5) return "Nieprawidłowe działanie karty dźwiękowej.";  // 0x1019e160
    if (code == 3000) return "Brak płyty CD.";                                // 0x1019dfac
    return "Nieznany błąd krytyczny.";                                       // 0x1019e194
}

void WindowParts::showError(const std::string& caption, WindowOs& os) const {
    if (error == 0) return;
    // the CXString made with 0x1019e1b4's text, then assigned the code's in every branch
    std::string text = "Wystąpił błąd podczas inicjalizacji programu.";
    text = errorText(error);
    os.messageBox(hwnd, text, caption, 0);
}

int32_t WindowParts::createSurface(uintptr_t hwnd2, uintptr_t mainHwnd, SurfaceMaker& make, WindowOs& os) {
    surface = make.surface();
    if (!surface) {
        refuse("CWindow::CreateSurface 0x10100d00 (the CSurface's +8 read through null)");
        return error;
    }
    error = surface->error;
    if (error != 0) return error;
    directDrawSurface = make.directDrawSurface();
    int32_t rect[4] = {};
    os.getWindowRect(hwnd, rect);
    os.clientToScreen(mainHwnd, rect);
    refresh = make.refreshScreen(false);
    if (!refresh) refuse("CWindow::CreateSurface 0x10100d00 (vt 100 of a null CRefreshScreen)");
    else refresh->start();
    if (hwnd2 != 0) {
        secondary = make.secondaryDisplay(hwnd2, commandLineDelay);
        surface->secondary = secondary;
    }
    return error;
}

void WindowParts::setBackground(void* object) {
    if (!refresh) return refuse("CRefreshScreen::SetBackground 0x100cc860 (this null: CWindow+0x70)");
    refresh->setBackground(object);
}

void WindowParts::setBackgroundColor(void* color) {
    if (!refresh) return refuse("CRefreshScreen::SetBackground 0x100cb830 (this null: CWindow+0x70)");
    refresh->setBackgroundColor(color);
}

void WindowParts::setBackgroundFile(const std::string& name) {
    if (!refresh) return refuse("CRefreshScreen::SetBackground 0x100cc870 (this null: CWindow+0x70)");
    refresh->setBackgroundFile(name);
}

void WindowParts::invalidate(void* object) {
    if (!refresh) return refuse("CRefreshScreen::Invalidate 0x100cbbe0 (this null: CWindow+0x70)");
    refresh->invalidate(object);
}

void WindowParts::removeMCListener(void* l) {
    auto it = std::find(mcListeners.begin(), mcListeners.end(), l);
    if (it != mcListeners.end()) mcListeners.erase(it);
}

void DxMouseParts::release() {
    if (!device) return;
    device->unacquire();
    device->release();
    device = nullptr;
}

void DxMouseParts::acquire(char flag) {
    if (!device) return refuse("CDXMouse::acquire 0x100d4220 (+8 null)");
    if (flag == 1) device->acquire();
    else device->unacquire();
}

int32_t WindowParts::virtualKeyCode(int32_t vk, int32_t lParam) {
    switch (vk) {
    case 0xd: return -0x32;
    case 0x10: return (lParam != 0x1d0001) - 0x2d;
    case 0x11: return (lParam != 0x2a0001) - 0x30;
    case 0x20: return -0x27;
    case 0x21: return -0x34;
    case 0x22: return -0x33;
    case 0x23: return -0x35;
    case 0x24: return -0x36;
    case 0x25: return -0x2b;
    case 0x26: return -0x29;
    case 0x27: return -0x2a;
    case 0x28: return -0x28;
    case 0x2d: return -0x38;
    case 0x2e: return -0x37;
    default: return vk;
    }
}

char WindowParts::translateToChar(int32_t scancode) {
    static const int32_t codes[] = {0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                    0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c,
                                    0x0b, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x39, -1};
    static const char chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ";
    for (int i = 0; codes[i] != -1; i++)
        if (codes[i] == scancode) return chars[i];
    return 0;
}

}
