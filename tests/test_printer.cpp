// CPrinter N 0x100d71a0 / 0x100d6f30 / 0x100d6dd0 / 0x100d6d00 (W 0x100d7220 / 0x100d6fb0 /
// 0x100d6e50 / 0x100d6d80, the same code): the calls it makes, through a device that logs them
#include "doctest.h"

#include "engine/printer.h"

#include <string>

using namespace bloomoo;
using engine::PrintBitmap;

namespace {

struct LogDevice : engine::PrintDevice {
    std::string log;
    int dlg = 1, doc = 1, hr = 3000, vr = 4000, caps = 1, page = 0, blt = 1;
    intptr_t dib = 77, mem = 55, wdc = 66;
    void add(const std::string& s) { log += s + ";"; }
    int printDlg(intptr_t owner, uint32_t flags, intptr_t& dc, intptr_t& devMode) override {
        add("dlg " + std::to_string(owner) + " " + std::to_string(flags));
        if (dlg) dc = 9, devMode = 8;
        return dlg;
    }
    void resetOrientation(intptr_t dc, intptr_t devMode, int o) override {
        add("orient " + std::to_string(dc) + " " + std::to_string(devMode) + " " + std::to_string(o));
    }
    int startDoc(intptr_t dc, const char* n) override {
        add("startdoc " + std::to_string(dc) + " " + n);
        return doc;
    }
    int endDoc(intptr_t dc) override { return add("enddoc " + std::to_string(dc)), 1; }
    int deleteDC(intptr_t dc) override { return add("deletedc " + std::to_string(dc)), 1; }
    int getDeviceCaps(intptr_t, int i) override { return i == 8 ? hr : i == 10 ? vr : i == 0x26 ? caps : -1; }
    intptr_t createDIBSection24(int w, int h, void** bits) override {
        add("dib " + std::to_string(w) + " " + std::to_string(h));
        *bits = this;
        return dib;
    }
    int getObject(intptr_t h, PrintBitmap& b) override {
        add("getobject " + std::to_string(h));
        b.width = 40, b.height = 20, b.bitsPixel = 24;
        return 0x18;
    }
    intptr_t createCompatibleDC(intptr_t) override { return add("compatdc"), mem; }
    intptr_t getWindowDC(intptr_t hwnd) override { return add("windowdc " + std::to_string(hwnd)), wdc; }
    intptr_t selectObject(intptr_t dc, intptr_t h) override {
        add("select " + std::to_string(dc) + " " + std::to_string(h));
        return 1;
    }
    int bitBlt(intptr_t d, int x, int y, int w, int h, intptr_t s, int sx, int sy, uint32_t rop) override {
        add("bitblt " + std::to_string(d) + " " + std::to_string(x) + " " + std::to_string(y) + " " +
            std::to_string(w) + " " + std::to_string(h) + " " + std::to_string(s) + " " + std::to_string(sx) +
            " " + std::to_string(sy) + " " + std::to_string(rop));
        return blt;
    }
    int deleteObject(intptr_t h) override { return add("deleteobject " + std::to_string(h)), 1; }
    int startPage(intptr_t) override { return add("startpage"), page; }
    int setStretchBltMode(intptr_t, int m) override { return add("stretchmode " + std::to_string(m)), 1; }
    int setBkMode(intptr_t, int m) override { return add("bkmode " + std::to_string(m)), 1; }
    uint32_t setTextColor(intptr_t, uint32_t c) override { return add("textcolor " + std::to_string(c)), 0; }
    int stretchDIBits(intptr_t dc, int x, int y, int w, int h, int sx, int sy, int sw, int sh, const void* bits,
                      int bw, int bh, uint16_t bpp, unsigned usage, uint32_t rop) override {
        add("stretch " + std::to_string(dc) + " " + std::to_string(x) + " " + std::to_string(y) + " " +
            std::to_string(w) + " " + std::to_string(h) + " " + std::to_string(sx) + " " + std::to_string(sy) +
            " " + std::to_string(sw) + " " + std::to_string(sh) + (bits == this ? " bits" : " ?") + " " +
            std::to_string(bw) + " " + std::to_string(bh) + " " + std::to_string(bpp) + " " +
            std::to_string(usage) + " " + std::to_string(rop));
        return 1;
    }
    int endPage(intptr_t) override { return add("endpage"), 1; }
};

}

TEST_CASE("CPrinter 0x100d71a0: a cancelled dialog only deletes the DC") {
    LogDevice d;
    d.dlg = 0;
    engine::Printer p(d, 5, nullptr, gfx::Rect{0, 0, 100, 50});
    CHECK(d.log == "dlg 5 1573132;deletedc 0;");
    CHECK(p.dc() == 0);
}

TEST_CASE("CPrinter 0x100d71a0: StartDocA at 0 or below prints nothing, +4 stays 0") {
    LogDevice d;
    d.doc = 0;
    engine::Printer p(d, 5, nullptr, gfx::Rect{0, 0, 100, 50});
    CHECK(d.log == "dlg 5 1573132;orient 9 8 2;startdoc 9 DocPrint;deletedc 9;");
    CHECK(p.dc() == 0);
}

TEST_CASE("CPrinter::print 0x100d6f30: fitted by height, centred, the window bitmap stretched") {
    LogDevice d;
    int redraws = 0;
    engine::Printer p(d, 5, [&] { redraws++; }, gfx::Rect{10, 20, 110, 70});
    CHECK(redraws == 1);
    CHECK(p.dc() == 9);
    // 100 x 50 on a 3000 x 4000 page: 0.75 below 2, the height 3000 / 2
    CHECK(d.log ==
          "dlg 5 1573132;orient 9 8 2;startdoc 9 DocPrint;dib 100 50;getobject 77;compatdc;windowdc 5;"
          "select 55 77;bitblt 55 0 0 100 50 66 10 20 13369376;select 55 1;deletedc 55;select 9 77;startpage;"
          "stretchmode 4;bkmode 1;textcolor 0;stretch 9 0 1250 3000 1500 0 0 40 20 bits 40 20 24 0 13369376;"
          "endpage;enddoc 9;deletedc 9;");
}

TEST_CASE("CPrinter::print 0x100d6f30: the size fitted by width (_ftol), the offsets halved toward zero") {
    int w = 0, h = 0;
    engine::Printer::fitToPage(gfx::Rect{0, 0, 30, 70}, 1000, 1000, w, h);
    CHECK(w == 428);  // 1000 * 0.428571.. truncated
    CHECK(h == 1000);
    engine::Printer::fitToPage(gfx::Rect{0, 0, 800, 600}, 4800, 3600, w, h);
    CHECK(w == 4800);  // equal ratios take the width branch
    CHECK(h == 3600);
    engine::Printer::fitToPage(gfx::Rect{0, 0, 10, 0}, 1000, 1000, w, h);
    CHECK(w == 1000);  // an empty height: the ratio is infinite, the height 0
    CHECK(h == 0);
    engine::Printer::fitToPage(gfx::Rect{0, 0, 0, 0}, 1000, 1000, w, h);
    CHECK(w == (int)0x80000000u);  // 0 / 0 is unordered: the width branch, _ftol of a nan
    CHECK(h == 1000);
}

TEST_CASE("CPrinter::print 0x100d6f30: no RC_BITBLT, or StartPage below 0, prints no page") {
    LogDevice d;
    d.caps = 0;
    engine::Printer p(d, 5, nullptr, gfx::Rect{0, 0, 100, 50});
    CHECK(d.log == "dlg 5 1573132;orient 9 8 2;startdoc 9 DocPrint;enddoc 9;deletedc 9;");
    LogDevice e;
    e.page = -1;
    engine::Printer q(e, 5, nullptr, gfx::Rect{0, 0, 100, 50});
    CHECK(e.log.find("startpage;enddoc 9;") != std::string::npos);
}

TEST_CASE("CPrinter::GetImageBitmap 0x100d6dd0: a failed BitBlt or window DC deletes the DIB, null") {
    LogDevice d;
    d.blt = 0;
    engine::Printer p(d, 5, nullptr, gfx::Rect{0, 0, 100, 50});
    // the null bitmap is still selected into the printer DC and the page printed
    CHECK(d.log.find("deletedc 55;deleteobject 77;select 9 0;startpage;") != std::string::npos);
    LogDevice e;
    e.wdc = 0;
    engine::Printer q(e, 5, nullptr, gfx::Rect{0, 0, 100, 50});
    CHECK(e.log.find("windowdc 5;deletedc 55;deleteobject 77;select 9 0;") != std::string::npos);
    LogDevice f;
    f.dib = 0;
    engine::Printer r(f, 5, nullptr, gfx::Rect{0, 0, 100, 50});
    CHECK(f.log.find("dib 100 50;select 9 0;") != std::string::npos);
}

TEST_CASE("the port's print device: no dialog, a cancel") {
    engine::NoPrintDevice d;
    intptr_t dc = 0, dm = 0;
    CHECK(d.printDlg(0, 0x18010c, dc, dm) == 0);
    CHECK(engine::printDevice() != nullptr);
}

#include "engine/engine.h"
#include "engine/scene.h"
#include "script/interp.h"

TEST_CASE("APPLICATION^PRINT 0x10038160: the rect (four arguments, else the screen) goes to a CPrinter") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    engine::Application app(eng, nullptr, "APP");
    script::Ctx ctx;
    ctx.cont = &app;
    LogDevice d;
    d.caps = 0;
    engine::PrintDevice* old = engine::printDevice();
    engine::printDevice() = &d;
    script::Args a{script::Value::ofInt(1), script::Value::ofInt(2), script::Value::ofInt(31),
                                 script::Value::ofInt(72)};
    CHECK(app.call(ctx, "PRINT", a).isNull());
    CHECK(d.log == "dlg 0 1573132;orient 9 8 2;startdoc 9 DocPrint;enddoc 9;deletedc 9;");
    // no argument: 0, 0 and the screen's size; fitted 800 x 600 into 4800 x 3600
    LogDevice e;
    e.hr = 4800, e.vr = 3600;
    engine::printDevice() = &e;
    script::Args none;
    app.call(ctx, "PRINT", none);
    CHECK(e.log.find("dib 800 600;") != std::string::npos);
    CHECK(e.log.find("stretch 9 0 0 4800 3600 ") != std::string::npos);
    engine::printDevice() = old;
}
