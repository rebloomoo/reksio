#include "engine/printer.h"

#include "objects/behaviour.h"
#include "engine/game.h"
#include "objects/x87_math.h"

namespace bloomoo::engine {

int NoPrintDevice::printDlg(intptr_t, uint32_t, intptr_t&, intptr_t&) {
    // the dll opens the print dialog here; the port has none and answers as a cancel
    if (objects::strictMode()) objects::strictCrash("CPrinter::CPrinter 0x100d71a0 (PrintDlgA, no print dialog here)");
    return 0;
}

PrintDevice*& printDevice() {
    static NoPrintDevice none;
    static PrintDevice* dev = &none;
    return dev;
}

Printer::Printer(PrintDevice& dev, intptr_t hwnd, std::function<void()> redraw, const gfx::Rect& r)
    : dev_(dev), hwnd_(hwnd), redraw_(std::move(redraw)) {
    // +0 the window, +4 0. PRINTDLGA: lStructSize 0x42, hwndOwner CWindow+0x10, hDevMode and
    // hDevNames 0, Flags 0x18010c, the page numbers 0, nCopies 1, hInstance 0. hDC is not set
    // before the call: on a cancel the DeleteDC below gets what that stack slot held (0 here)
    dc_ = 0;
    intptr_t dc = 0, devMode = 0;
    if (dev_.printDlg(hwnd_, 0x18010c, dc, devMode) != 0) {
        // GlobalLock(hDevMode), dmOrientation 2 (DMORIENT_LANDSCAPE), ResetDCA, GlobalUnlock
        dev_.resetOrientation(dc, devMode, 2);
        // DOCINFOA cbSize 0x14, "DocPrint", no output, no datatype, fwType 0
        if (dev_.startDoc(dc, "DocPrint") > 0) {
            dc_ = dc;
            print(r);
            dev_.endDoc(dc);
        }
    }
    dev_.deleteDC(dc);
}

void Printer::fitToPage(const gfx::Rect& r, int horzRes, int vertRes, int& w, int& h) {
    // fild / fdivp at the default 53 bit precision: (x1 - x0) / (y1 - y0) against HORZRES /
    // VERTRES (fcomp, test ah 5, jp): below it the height is HORZRES / that ratio, else (also
    // unordered) the width VERTRES * the ratio, both through _ftol 0x1015b1c0
    const double ratio = (double)(r.x1 - r.x0) / (double)(r.y1 - r.y0);
    w = horzRes;
    h = vertRes;
    if ((double)horzRes / (double)vertRes < ratio)
        h = game().crt->ftol((double)horzRes / ratio);
    else
        w = game().crt->ftol((double)vertRes * ratio);
}

void Printer::print(const gfx::Rect& r) {
    // GetDeviceCaps HORZRES (8) and VERTRES (10)
    const int hr = dev_.getDeviceCaps(dc_, 8);
    const int vr = dev_.getDeviceCaps(dc_, 10);
    int w = 0, h = 0;
    fitToPage(r, hr, vr, w, h);
    // RASTERCAPS (0x26) & RC_BITBLT
    if ((dev_.getDeviceCaps(dc_, 0x26) & 1) == 0) return;
    PrintBitmap bm;
    void* bits = nullptr;
    intptr_t bmp = getImageBitmap(bm, &bits, r);
    // selected into the printer DC without a null test, never deleted
    dev_.selectObject(dc_, bmp);
    if (dev_.startPage(dc_) < 0) return;
    dev_.setStretchBltMode(dc_, 4);  // HALFTONE
    dev_.setBkMode(dc_, 1);          // TRANSPARENT
    dev_.setTextColor(dc_, 0);
    // centred: (HORZRES - w) / 2, (VERTRES - h) / 2, cdq / sub / sar, so toward zero
    dev_.stretchDIBits(dc_, (hr - w) / 2, (vr - h) / 2, w, h, 0, 0, bm.width, bm.height, bits, bm.width, bm.height,
                       bm.bitsPixel, 0, 0xcc0020);
    dev_.endPage(dc_);
}

intptr_t Printer::getImageBitmap(PrintBitmap& bm, void** bits, const gfx::Rect& r) {
    const int w = r.x1 - r.x0, h = r.y1 - r.y0;
    intptr_t dib = init24bitDibSection(w, h, bm, bits);
    if (dib == 0) return 0;
    intptr_t mem = dev_.createCompatibleDC(0);
    if (mem != 0) {
        // CWindow::Invalidate(null), then the window's vtable 0x28(1)
        if (redraw_) redraw_();
        bool ok = false;
        intptr_t src = dev_.getWindowDC(hwnd_);
        if (src != 0) {
            intptr_t old = dev_.selectObject(mem, dib);
            ok = dev_.bitBlt(mem, 0, 0, w, h, src, r.x0, r.y0, 0xcc0020) != 0;
            dev_.selectObject(mem, old);
        }
        // the window DC is not released
        dev_.deleteDC(mem);
        if (ok) return dib;
    }
    dev_.deleteObject(dib);
    return 0;
}

intptr_t Printer::init24bitDibSection(int w, int h, PrintBitmap& bm, void** bits) {
    intptr_t dib = dev_.createDIBSection24(w, h, bits);
    if (dib != 0) dev_.getObject(dib, bm);
    return dib;
}

}
