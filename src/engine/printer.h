#pragma once
// CPrinter: APPLICATION^PRINT's print dialog and the landscape print of a window rect
#include "gfx/surface.h"

#include <cstdint>
#include <functional>

namespace bloomoo::engine {

// what GetObjectA gives back for the DIB section (BITMAP, 0x18 bytes)
struct PrintBitmap {
    int type = 0, width = 0, height = 0, widthBytes = 0;
    uint16_t planes = 0, bitsPixel = 0;
    void* bits = nullptr;
};

// the comdlg32 / gdi32 / user32 calls CPrinter makes, one method per call. handles are plain
// numbers, 0 the null handle. the port has no printer: NoPrintDevice below
struct PrintDevice {
    virtual ~PrintDevice() = default;
    // PrintDlgA with lStructSize 0x42, the owner, Flags, nCopies 1, the rest 0: nonzero on OK,
    // the printer DC in dc and the DEVMODE handle in devMode (PD_RETURNDC)
    virtual int printDlg(intptr_t owner, uint32_t flags, intptr_t& dc, intptr_t& devMode) = 0;
    // GlobalLock(devMode), dmOrientation = orientation, ResetDCA(dc, it), GlobalUnlock(devMode)
    virtual void resetOrientation(intptr_t dc, intptr_t devMode, int orientation) = 0;
    virtual int startDoc(intptr_t dc, const char* docName) = 0;
    virtual int endDoc(intptr_t dc) = 0;
    virtual int deleteDC(intptr_t dc) = 0;
    virtual int getDeviceCaps(intptr_t dc, int index) = 0;
    // CreateDIBSection(null DC, BITMAPINFOHEADER{0x28, w, h, 1, 24, BI_RGB, 0, 1000, 1000, 0, 0},
    // DIB_RGB_COLORS, &bits, null, 0)
    virtual intptr_t createDIBSection24(int w, int h, void** bits) = 0;
    // GetObjectA(h, 0x18, out)
    virtual int getObject(intptr_t h, PrintBitmap& out) = 0;
    virtual intptr_t createCompatibleDC(intptr_t dc) = 0;
    virtual intptr_t getWindowDC(intptr_t hwnd) = 0;
    virtual intptr_t selectObject(intptr_t dc, intptr_t h) = 0;
    virtual int bitBlt(intptr_t dst, int x, int y, int w, int h, intptr_t src, int sx, int sy, uint32_t rop) = 0;
    virtual int deleteObject(intptr_t h) = 0;
    virtual int startPage(intptr_t dc) = 0;
    virtual int setStretchBltMode(intptr_t dc, int mode) = 0;
    virtual int setBkMode(intptr_t dc, int mode) = 0;
    virtual uint32_t setTextColor(intptr_t dc, uint32_t color) = 0;
    // StretchDIBits with a BITMAPINFOHEADER of biSize 0x28, biWidth / biHeight / biBitCount from
    // the BITMAP, biPlanes 1, the rest 0
    virtual int stretchDIBits(intptr_t dc, int x, int y, int w, int h, int sx, int sy, int sw, int sh,
                              const void* bits, int biWidth, int biHeight, uint16_t biBitCount, unsigned usage,
                              uint32_t rop) = 0;
    virtual int endPage(intptr_t dc) = 0;
};

// no print dialog and no print job here: PrintDlgA answers 0 (as a cancel), and under
// BLOOMOO_STRICT=1 it stops with a log line where the dll would open the dialog. nothing past
// it is reached, every other call answers 0
struct NoPrintDevice : PrintDevice {
    int printDlg(intptr_t owner, uint32_t flags, intptr_t& dc, intptr_t& devMode) override;
    void resetOrientation(intptr_t, intptr_t, int) override {}
    int startDoc(intptr_t, const char*) override { return 0; }
    int endDoc(intptr_t) override { return 0; }
    int deleteDC(intptr_t) override { return 0; }
    int getDeviceCaps(intptr_t, int) override { return 0; }
    intptr_t createDIBSection24(int, int, void**) override { return 0; }
    int getObject(intptr_t, PrintBitmap&) override { return 0; }
    intptr_t createCompatibleDC(intptr_t) override { return 0; }
    intptr_t getWindowDC(intptr_t) override { return 0; }
    intptr_t selectObject(intptr_t, intptr_t) override { return 0; }
    int bitBlt(intptr_t, int, int, int, int, intptr_t, int, int, uint32_t) override { return 0; }
    int deleteObject(intptr_t) override { return 0; }
    int startPage(intptr_t) override { return 0; }
    int setStretchBltMode(intptr_t, int) override { return 0; }
    int setBkMode(intptr_t, int) override { return 0; }
    uint32_t setTextColor(intptr_t, uint32_t) override { return 0; }
    int stretchDIBits(intptr_t, int, int, int, int, int, int, int, int, const void*, int, int, uint16_t, unsigned,
                      uint32_t) override {
        return 0;
    }
    int endPage(intptr_t) override { return 0; }
};

// the device every CPrinter of the port uses (a NoPrintDevice; tests put their own in)
PrintDevice*& printDevice();

// CPrinter, N and W the same code (N 0x100d71a0 / W 0x100d7220 and the methods below)
class Printer {
public:
    // CPrinter(CWindow*, CXRect) N 0x100d71a0 / W 0x100d7220: +0 the window, +4 0, the print
    // dialog; on OK landscape, StartDocA("DocPrint") and, when it gives more than 0, +4 the DC,
    // print(rect), EndDoc; then DeleteDC. hwnd is CWindow+0x10, redraw the window's
    // Invalidate(null) and vtable 0x28(1) that GetImageBitmap makes
    Printer(PrintDevice& dev, intptr_t hwnd, std::function<void()> redraw, const gfx::Rect& r);

    // CPrinter::print(CXRect) N 0x100d6f30 / W 0x100d6fb0
    void print(const gfx::Rect& r);
    // CPrinter::GetImageBitmap N 0x100d6dd0 / W 0x100d6e50
    intptr_t getImageBitmap(PrintBitmap& bm, void** bits, const gfx::Rect& r);
    // CPrinter::_init24bitdibsection N 0x100d6d00 / W 0x100d6d80
    intptr_t init24bitDibSection(int w, int h, PrintBitmap& bm, void** bits);

    // the scaled size of print: the rect fitted to the page by width or by height
    static void fitToPage(const gfx::Rect& r, int horzRes, int vertRes, int& w, int& h);

    intptr_t dc() const { return dc_; }

private:
    PrintDevice& dev_;
    intptr_t hwnd_;
    std::function<void()> redraw_;
    intptr_t dc_ = 0;  // +4
};

}
