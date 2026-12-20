#pragma once
// CSwitchButton of ric (RiC-Patched/PIKLIB8.dll, a CControl with two click graphics it switches between, and its
// CHotSpotSwitchButton, vtable 0x1010f8bc). unreachable in ric: both ctors (0x100d77d0, 0x100d78f0) have no
// reference but the export table (0x10121d2c, 0x10121d30), neither Czarodzieje.exe nor World.dll imports a
// CSwitchButton name, and no script type makes one. ported 1:1 over the engine's hotspot, unit and canvas,
// riu (RiU-piklib71/PIKLIB71.dll) has the same code over a layout 0xc longer: the rect is a CXRect inside the
// button (+0x28, ric a pointer at +0x2c), the fields from +0x3c on are ric's + 0xc, the hotspot is +0x78 (made by
// 0x10097700: CHotSpot(window, null, 3, ..), +0x48 the button, +0x4c 0, vtable 0x100b7758, SetActiveRect of the
// rect) and CControl's id / enabled are +0x14 / +0x18. ctors 0x10096f50 / 0x10097060 (SetID 0x100972c0 called,
// not inlined), ~CSwitchButton 0x10097180 (the hotspot deleted, the inline rect not), OnClick 0x100971f0,
// SetActiveRect 0x10097300, Force 0x10097460 (CGraphicsObject::IsVisible in place of ric's +0x138 read), the
// hotspot's FocusOn 0x10096d40 / FocusOff 0x10096dd0 / LButtonDown 0x10096e60 / LButtonUp 0x10096e30 (slots 0x58,
// 0x5c, 0x24, 0x28) read the same as ric's. unreachable in riu: the ctors have no reference but the export table,
// ReksioUfo.exe and Matrix.dll import no CSwitchButton name, no script type makes one.
// risp (RiSP-piklib61/PIKLib61.dll) is riu's code over a layout 0xc longer again (CControl is CControl(char*,
// CWindow*) 0x10015780 named "CButton": +0x1c the window, +0x20 the id, +0x24 enabled, +0x2c the notifiers; the rect
// +0x34, the hotspot +0x84 made by 0x100573a0 = riu's 0x10097700, vtable 0x100734fc whose FocusOn 0x10056350 /
// FocusOff 0x100563e0 / LButtonDown 0x10056470 / LButtonUp 0x10056440 sit at slots 0x54 / 0x58 / 0x24 / 0x28).
// ctors 0x10056560 / 0x10056c90, the copy ctor 0x10012b20 and operator= 0x10012c40 (the rect by value, the hotspot
// shared: switchButtonSharesRect stays false), ~CSwitchButton 0x10056dd0, SetActiveRect 0x10056f80 and Force
// 0x100570f0 (CSound4::IsPlaying called directly) read the same as riu's with the offsets masked. the element ctor
// CSwitchButton(CWindow*, CMElement*, CUnit6*) 0x10056690 has no twin and is not modelled: its only caller is
// CUnit6::resolveObjects 0x1005def0, which runs for the units of CUnitContainer6 0x1005f050's r*.dll scan (none
// shipped).
#include "engine/input.h"
#include "gfx/canvas.h"

#include <memory>

namespace bloomoo::engine {
class SoundPlayer;
}

namespace bloomoo::objects {

class SwitchButtonRicRiuRisp : public engine::DragTarget {
public:
    // CSwitchButton(CWindow*, int id, int flags) 0x100d77d0: CControl(window), +0x2c a new empty CXRect, +0x30 the
    // flags, +0x34 0x43, +0x38 0x66, the delete flags +0x3e / +0x3f and +0x41 1, the rest 0; +0x28 the window's
    // canvas (+0x50); +0x6c the hotspot (CHotSpot(window, null, 3, ..) 0x1002eb80: added to the hotspot list), its id
    // +0x14 and +0x18 the id
    SwitchButtonRicRiuRisp(engine::Input* in, gfx::Canvas* canvas, int id, int flags);
    // CSwitchButton(CWindow*, CXRect, int id, int flags) 0x100d78f0: the same, the rect copied into +0x2c first
    SwitchButtonRicRiuRisp(engine::Input* in, gfx::Canvas* canvas, const gfx::Rect& r, int id, int flags);
    // ~CSwitchButton 0x100d7a50: +0x2c and the hotspot (+0x6c) deleted; the graphics and sounds are not touched
    // (the delete flags +0x3e / +0x3f are never read)
    ~SwitchButtonRicRiuRisp() override;
    // ric's copy ctor 0x100161b0 and operator= 0x100162a0: every member copied, the rect (+0x2c) and the hotspot
    // pointers too: two buttons then share both and both delete them (GameProfile::switchButtonSharesRect); operator=
    // leaves the target's own rect and hotspot behind
    // riu's copy ctor 0x10013c80: every member copied, the CXRect by value (+0x28..+0x38) and the hotspot pointer
    // (+0x78): both buttons then use one hotspot, whose +0x48 still names the first, and both dtors delete it. no
    // hotspot is made or listed
    SwitchButtonRicRiuRisp(const SwitchButtonRicRiuRisp& o);
    // riu's operator= 0x10013d80: the same members over this one's (CXRect::operator= for the rect); this button's
    // own hotspot is not deleted and stays in the window's list
    SwitchButtonRicRiuRisp& operator=(const SwitchButtonRicRiuRisp& o);

    // CSwitchButton::OnClick(CXPoint, int, bool, int) 0x100d7ad0 (vt 0x70): +0x3c = the bool; draggable (+0x40) with
    // a unit: Enable(false) (vt 0x30), the accent (+0x5c), else the current graphic (+0x44), shown and handed to the
    // unit's startDragging (vt 0x68): 1 when it took it. else 0
    int onClick(int x, int y, bool state);
    // OnFocusOn / OnFocusOff (vt 0x68 / 0x6c, the one body 0x100160c0): 0
    int onFocusOnButton() { return 0; }
    int onFocusOffButton() { return 0; }
    void setID(int v);                   // SetID 0x100d7ba0: the hotspot's +0x14 and +0x18
    int getID() const { return hs->id; }  // GetID 0x100160d0: the hotspot's +0x14
    void setUnit(engine::Unit* u);       // setUnit 0x100d7bb0: the hotspot's +0x34, no null test
    void setDeleteFlags(bool g, bool s) { deleteGfx = g, deleteSnd = s; }  // 0x100d7bc0: +0x3e, +0x3f
    void setActiveRect(const gfx::Rect& r);  // 0x100d7be0: +0x2c, then CHotSpot::SetActiveRect
    // SetOnMove 0x100d7c70: put at +0x38 (shown as it is); the sound +0x60 either way
    void setOnMove(gfx::Drawable* g, engine::SoundPlayer* s);
    // SetOnClickA 0x100d7cb0: put at +0x38 + 1 and shown, the current graphic (+0x44); the sound +0x64 either way
    void setOnClickA(gfx::Drawable* g, engine::SoundPlayer* s);
    // SetOnClickB 0x100d7d00: put at +0x38 + 1 and hidden; the sound +0x68 either way
    void setOnClickB(gfx::Drawable* g, engine::SoundPlayer* s);
    bool force(bool p);           // Force 0x100d7d40
    void freeze(bool on);         // Freeze 0x100d7e40 (vt 0x74)
    void disableButVisible();     // DisableButVisible 0x100d7e60
    void enable(bool on);         // Enable 0x100d7e80 (vt 0x30)
    void accent(int which);       // Accent(_accent) 0x100d7ed0: 1 onMove, 3 click A, 4 click B into the hotspot
    void accent(gfx::Drawable* g);  // Accent(CGraphicsObject*) 0x100d7f30: +0x5c and the hotspot
    void tag(bool on);            // Tag 0x100d7f50
    bool getState() const { return state; }  // getState 0x100d7fc0: +0x3c
    // onAction 0x100d7fd0: CControl::onAction, the notifiers' onControlAction; a switch button has none
    void onAction(int x, int y) {}

    gfx::Drawable* getStandard() const { return current; }   // GetStandard 0x100160e0 (ICF): +0x44
    gfx::Drawable* getOnMove() const { return onMove; }      // 0x100160f0: +0x48
    gfx::Drawable* getOnClickA() const { return clickA; }    // 0x10016100: +0x4c
    gfx::Drawable* getOnClickB() const { return clickB; }    // 0x10016110: +0x50
    engine::SoundPlayer* getSOOnMove() const { return sndMove; }    // 0x10016120: +0x60
    engine::SoundPlayer* getSOOnClickA() const { return sndA; }     // 0x10016130: +0x64
    engine::SoundPlayer* getSOOnClickB() const { return sndB; }     // 0x10016140: +0x68
    bool isLocked() const { return locked; }                   // 0x10016150: +0x42
    bool isTagged() const { return current == clickB; }        // 0x10016160: +0x44 == +0x50
    void enableCursor(bool on) { hs->cursorEnabled = on; }      // 0x10016170: the hotspot's +0x31
    void enableDragging(bool on) { draggable = on; }          // 0x10016180: +0x40
    bool isDraggingEnabled() const { return draggable; }      // 0x10016190
    void lock(bool on) { locked = on; }                        // 0x100161a0: +0x42

    // CHotSpotSwitchButton (vtable 0x1010f8bc; +0x3c the button, +0x40 the move sound byte)
    int hotspotFocusOn(int x, int y);     // slot 0x60, 0x100d75c0
    void hotspotFocusOff(int x, int y);   // slot 0x64, 0x100d7650
    int hotspotLButtonDown(int x, int y);  // slot 0x2c, 0x100d76e0
    // slot 0x30 0x100d76b0 (OnLButtonUp, read on a seeded clone: the rc project has no function there)
    int hotspotLButtonUp(int x, int y);

    // DragTarget: the CControl notifications (no notifier here)
    void dragEnable(bool on) override { enable(on); }
    void onStartDragging(int, int) override {}
    void onDragging(int, int) override {}
    void onEndDragging(int, int) override {}
    void moveDragged(gfx::Drawable*, int, int) override {}

    engine::Input* input = nullptr;   // the window, for CHotSpot::Enable's EndActiveCursor and its unit
    gfx::Canvas* canvas = nullptr;    // +0x28
    // +0x6c (riu +0x78): a pointer the riu copies share
    std::shared_ptr<engine::HotSpot> hs = std::make_shared<engine::HotSpot>();
    // what belongs to that hotspot: +0x40 (riu +0x4c), the move sound byte, and whether a dtor deleted it
    struct HotState {
        bool moveSoundOn = false;
        bool deleted = false;
    };
    std::shared_ptr<HotState> hst = std::make_shared<HotState>();
    bool enabled = true;              // CControl +0x1c, 1 from CControl(CWindow*) 0x1001a2d0
    int id = 0;                       // CControl +0x18
    // *+0x2c: ric's is a pointer a copy shares (switchButtonSharesRect), riu's an inline CXRect (+0x28) a copy takes
    // by value
    std::shared_ptr<gfx::Rect> rectRef = std::make_shared<gfx::Rect>();
    gfx::Rect& rect() const { return *rectRef; }
    int flags = 0;                    // +0x30
    int event = 0x43;                 // +0x34
    int priority = 0x66;              // +0x38
    bool state = false;               // +0x3c
    bool frozen = false;              // +0x3d
    bool deleteGfx = true, deleteSnd = true;  // +0x3e, +0x3f
    bool draggable = false;           // +0x40
    bool flag41 = true;               // +0x41, nothing reads it
    bool locked = false;              // +0x42
    gfx::Drawable* current = nullptr;  // +0x44
    gfx::Drawable* onMove = nullptr;   // +0x48
    gfx::Drawable* clickA = nullptr;   // +0x4c
    gfx::Drawable* clickB = nullptr;   // +0x50
    gfx::Drawable* onMoveA = nullptr;  // +0x54, what Tag / the button down make +0x48; nothing sets it
    gfx::Drawable* onMoveB = nullptr;  // +0x58, the same
    gfx::Drawable* accentGfx = nullptr;  // +0x5c
    engine::SoundPlayer* sndMove = nullptr;  // +0x60
    engine::SoundPlayer* sndA = nullptr;     // +0x64
    engine::SoundPlayer* sndB = nullptr;     // +0x68

private:
    void hotspotEnable(bool on);
};

}
