#pragma once
// risp (PIKLib61): CXDialog 0x10016030..0x10016650 is the same code (risp-text, squashed compare: layout only; the
// ctor's and dtor's extra CPlaylistNotifier vtable is layout). unreachable in risp too (CMC_Dialog makes none)
// CXDialog of riu (RiU-piklib71/PIKLIB71.dll, 0xa4): a CUnit6 that takes the keyboard and the mouse from an owner
// unit while it runs, a modal loop of the window until +0xa0 is set. not the CXDialog of rikn / rikwa / riwc / ric
// (objects/dialog.h, a set of graphics and buttons). unreachable in riu: CMC_Dialog 0x10047f90 makes none, and the
// ctor's only reference is the export table (the census's reach closure).
// read with rea ghidra
#include "engine/input.h"

#include <memory>
#include <string>

namespace bloomoo::objects {

// what CXDialog asks of its window (+0x64) and the window's refresh screen (+0x68)
struct XDialogWindow {
    virtual ~XDialogWindow() = default;
    virtual void invalidate() = 0;                                              // CWindow::Invalidate
    virtual void registerKeyListener(engine::KeyListener* l) = 0;               // CWindow::registerKeyListener
    virtual void registerMouseListener(engine::MouseListener* l, int prio) = 0;  // registerMouseListener
    virtual void removeKeyListener(engine::KeyListener* l) = 0;
    virtual void removeMouseListener(engine::MouseListener* l) = 0;
    virtual void domodal() = 0;                                                 // CWindow::domodal
    virtual void refreshRemove(void* graphics) = 0;                             // CRefreshScreen::operator>>
};

class XDialog : public engine::Unit, public engine::KeyListener {
public:
    // the graphics object +0x9c holds (a CGraphicsObject the dialog deletes in done), shared by a memberwise copy
    struct Graphics {
        bool deleted = false;
    };

    // CXDialog(CWindow*, CUnit6*, bool) 0x10017470: CUnit6(window, "Dialog"), +0x9c 0, +0xa0 0, +0x98 the owner;
    // the bool is not read
    XDialog(XDialogWindow* window, engine::Unit* owner, bool);
    // the compiler's copy ctor 0x100176c0 and operator= 0x10017920: CUnit6 memberwise (its three strings deep),
    // +0x98, +0x9c (the graphics pointer: both delete it in done) and +0xa0 as they are
    XDialog(const XDialog&) = default;
    XDialog& operator=(const XDialog&) = default;
    // ~CXDialog 0x10017550: ~CUnit6 only (the graphics object is not deleted here)
    ~XDialog() override = default;

    // vt initialize(CUnitData*) 0x10017580: the owner's setActivity(false), Activate, the window's Invalidate,
    // registerKeyListener(this), registerMouseListener(this, 100000); true
    bool initialize();
    // vt done(CUnitData*) 0x100175f0: setActivity(false), the refresh screen >> +0x9c, +0x9c deleted (vt 0, 1)
    // and 0, the owner's setActivity(true), Invalidate, removeKeyListener, removeMouseListener, the byte +0x50 0;
    // true
    bool done();
    // vt domodal 0x10017680: +0xa0 = 0, then the window's domodal until +0xa0 is not 0 (no CXDialog function
    // sets it but the ctor and the copies: a loop of the window for good); true
    bool domodal();
    // Activate 0x100176b0: setActivity(true), the byte +0x50 1
    void Activate();

    XDialogWindow* window = nullptr;  // +0x64
    std::string name = "Dialog";      // the CUnit6's name
    engine::Unit* owner = nullptr;    // +0x98
    std::shared_ptr<Graphics> graphics;  // +0x9c
    int ended = 0;                    // +0xa0
    uint8_t flag50 = 0;               // +0x50, the byte Activate sets and done clears
    // a bound for the modal loop in the model: the window's domodal runs this many times at most, then it is a
    // strict stop (the dll never leaves)
    int modalLimit = 1000;
};

}  // namespace bloomoo::objects
