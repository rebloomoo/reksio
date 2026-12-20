#pragma once
// BUTTON: CMC_Button + CButton + its CHotSpotButton, plus the MOUSE and KEYBOARD objects
#include "engine/input.h"
#include "objects/object.h"

#include <set>

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::objects {

// what the three input objects share from CMC_Object: the +0x34 signal flags (a behaviour of
// that signal was added once, the dll checks them before raising a signal) and +0x26 (an added
// behaviour replaces the old ones; 0 for MOUSE and KEYBOARD, OVERIDESIGNALS sets it)
class InputObject : public Object {
public:
    InputObject(Container* c, std::string name, int type, bool replace)
        : Object(c, std::move(name), type) {
        overrideSignals = replace;
    }
    // +0x26 is CMC_Object's one flag, so addBehaviour 0x1000183e (initHandlers too) appends
    // for MOUSE and KEYBOARD
    bool& replaceHandlers = overrideSignals;

protected:
    // ADDBEHAVIOUR / REMOVEBEHAVIOURFORCE / REMOVEALLBEHAVIOURS / OVERIDESIGNALS as they touch
    // the flags; true when the method was handled here
    bool flagCall(script::Ctx& ctx, const std::string& m, script::Args& a);
    // the +0x34 flag of the signal, or true where the dll raises without it (GameProfile::btnSignalsNoFlag)
    bool sigOn(const std::string& signal) const;
};

class Button : public InputObject, public engine::HotSpot, public engine::DragTarget {
public:
    Button(Container* c, const script::CnvElement* e);
    // CMC_Button(container) N 0x10046540 / W 0x10046990: CMC_Object("", 0x7d1) (the container is
    // not kept), the nine strings empty, +0x4c (the CButton) 0, +0xe0..+0xe4 not written. @CREATE
    // and the binary loadCnv make it; only createButton (serialize's load) gives it a CButton
    struct Bare {};
    Button(Container* c, Bare);
    ~Button() override;
    // +0x4c set: a CButton (and its hotspot) exists
    bool hasCButton = true;
    std::vector<std::string> signalNames() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    // CMC_Button::clone N 0x10046fe0 / W 0x10047430 (vt 0x18, port-rikn-2): new CMC_Button(+0x3c the container, the
    // CButton's vt 0x18 clone (cloneInto), "cloned"); unreachable in RiKN/RiKwA: no CLONE on a button
    std::unique_ptr<Object> cloneObject() override;

    // CButton
    void enable(bool on);          // CButton::Enable 0x1000393b
    void disableButVisible();      // 0x10002cc0
    // CButton::Set 0x10002a40 (gfx, arg, drop, noAlpha): arg is +0xa0, which goes on to the hotspot's +0x10 when gfx
    // is set. every caller in both dlls passes 0 for it (N 0x100298a7, createButton 0x100472a4, setStd 0x100480fe;
    // W 0x10029bf7, createButton 0x100476f4, setStd 0x1004854e), so +0xa0 and the hotspot's +0x10 stay the 0 they start at
    void setStd(gfx::Drawable* g, bool dropOld, bool noAlpha, void* arg = nullptr);
    void* setArg = nullptr;        // +0xa0, CButton::Set's second argument
    void setOnMove(gfx::Drawable* g, const std::string& sound);  // SetOnMove 0x10003eef
    void setOnClick(gfx::Drawable* g, const std::string& sound); // SetOnClick 0x10001064
    void setActiveRect(const gfx::Rect& r);  // SetActiveRect 0x100024c8
    void accent(gfx::Drawable* g, bool noAlpha);  // Accent 0x10006b6d
    // riwc's CButton::Accent(_accent) 0x10015420 (button_riwc.cpp): no caller in the dll
    void accentState(int which);
    bool force(bool pressed);      // CButton::Force 0x1000240f
    void syn();                    // CButton::SYN 0x100053a8

    // CMC_Button +0x50..+0xe4, what the element ctor N 0x10047490 reads and createButton uses
    struct Props {
        std::string accent, gfxStandard, gfxOnMove, gfxOnClick;  // +0x50 +0x60 +0x70 +0x80
        std::string sndStandard, sndOnMove, sndOnClick;           // +0x90 +0xa0 +0xb0
        std::string drag, rect;                                   // +0xc0 +0xd0
        bool enable = false, draggable = false;                   // +0xe0 +0xe1
        int priority = 0;                                         // +0xe4
    } props;
    // CMC_Button::createButton N 0x100470b0: the CButton from props
    void createButton();
    // CMC_Button(CWindow*, CMC_Scene*, CMElement*) of riu 0x10041570, what createButton does there (button_riu.cpp)
    void createButtonRiu(const script::CnvElement* e);
    // CMC_Button::serialize N 0x10047aa0 / W 0x10047ef0 (vt 0x98, the same listing):
    // CMC_Object::serialize, then << / >> the nine strings, the two bytes and the int of props;
    // loading ends in createButton. unreachable in RiKN/RiKwA: vt 0x98 runs only from
    // CMC_Scene::serialize under STOREBINARY (no ^STOREBINARY( in either game)
    void archive(XArchive& ar) override;

    bool btnEnabled = false;       // CButton+0x1c
    gfx::Rect btnRect;             // +0x2c..+0x38, the CButton's own copy of the rect
    bool pressed = false;          // +0x6c, Force
    bool frozen = false;           // +0x6d, Freeze; Enable(false) clears it
    bool soundLocked = false;      // +0x6e, LockSound
    // +0x6f / +0x70, the delete flags (SetDeleteFlags 0x1001a070, export only): the rect ctor
    // 0x100a2d60 sets +0x6f 1 and +0x70 0, createButton 0x100470b0 clears both. with +0x6f the
    // destructor 0x100a3130 hides, unlinks and deletes +0x7c / +0x80 / +0x84, with +0x70 it
    // deletes +0x98 / +0x9c. only a CREATEOBJECT button keeps +0x6f (unreachable in RiKN/RiKwA)
    bool deleteGfx = true;
    bool deleteSnd = false;
    // a graphic of the three went away while +0x6f was set: the dll's destructor then calls
    // into freed memory
    bool gfxFreed = false;
    bool hideStdOnMove = true;     // +0x71, 1 from the constructor 0x10003bf7
    gfx::Drawable* gfxStd = nullptr;     // +0x7c
    gfx::Drawable* gfxOnMove = nullptr;  // +0x80
    gfx::Drawable* gfxOnClick = nullptr; // +0x84
    gfx::Drawable* gfxAccent = nullptr;  // +0x88
    gfx::Drawable* gfxDrag = nullptr;    // +0x8c, what a drag lifts first
    int lastClickX = 0, lastClickY = 0;  // +0x90/+0x94
    std::string sndOnMove, sndOnClick;   // +0x98 / +0x9c CSound4, kept as SOUND names here
    bool draggable = false;        // +0xa5, ENABLEDRAGGING
    bool synHit = true;            // +0xa6
    bool moveSoundOn = false;      // CHotSpotButton+0x48
    bool playOnlyWhenSilence = false;  // +0xa4, 0 from the ctors: with a unit, OnFocusOn and Force play no sound
    int controlFlags = 0;          // CControl+0x20, 0 from CControl(CWindow*) N 0x100a4440
    // ric's CButton (0xb8) has a byte before each of its three graphics: +0x7c (standard +0x80), +0x84 (onMove
    // +0x88), +0x8c (onClick +0x90). set, Force / Enable / Freeze / the hotspot's focus and button handlers play or
    // stop the graphic's CPlayable (+0x13c: CAnimo's, vt 0x44 play, vt 0x48 stop(1)) instead of showing or hiding it.
    // both ctors (0x100143a0, 0x10014610) clear them and nothing in PIKLIB8 writes a 1 (the copy ctor 0x10015a80,
    // clone 0x10015d10 and operator= 0x10015eb0 copy them): false in every game. button_ric_risp.cpp
    bool stdPlays = false, movePlays = false, clickPlays = false;
    // CButton::Force of ric 0x10014c00 (button_ric_risp.cpp; riu and risp take it too), through GameProfile::buttonForce
    bool forceRic(bool p);
    // CPlayable::play (vt 0x44) / stop(true) (vt 0x48) of the graphic in place of Visible, for the bytes above
    void playablePlay(gfx::Drawable* g, const char* where);
    void playableStop(gfx::Drawable* g, const char* where);

    // the CButton and CControl exports no engine code calls (N 0x10019e60 .. 0x1001a1c0,
    // 0x100a3e00, 0x100a3f30, 0x100a4070; W the same code): unreachable in RiKN/RiKwA, no
    // reference but the export table (CButton::Move N 0x100a3e00: its stub's callers CButton::Move
    // N 0x1001a050 and CXDialog, neither on a path a script reaches). the CHotSpotButton +0xa8 is
    // this object's HotSpot part
    int getFlags() const { return controlFlags; }      // CControl::GetFlags N 0x10019e60: +0x20
    void setFlags(int f) { controlFlags = f; }         // CControl::SetFlags N 0x10019e70
    engine::HotSpot* getHotSpot() { return this; }     // getHotSpot N 0x100a4070: +0xa8
    // setUnit N 0x1001a010: the hotspot set: its +0x34
    void setButtonUnit(engine::Unit* u) { setUnit(u); }
    // enableCursor N 0x1001a030 / EnableCursor N 0x1001a0e0: the hotspot's +0x31 (no null test)
    void enableButtonCursor(bool on) { enableCursor(on); }
    // setMCButton N 0x1001a1c0: the hotspot's +0x3c
    void setButtonMCButton(void* b) { setMCButton(b); }
    // Move(int, int) N 0x1001a050 (W 0x1001a3a0): Move N 0x100a3e00 / W 0x100a45c0 (stub 0x1000711c):
    // +0x7c, +0x80, +0x84 each Move (vt 0x6c, dx, dy) when set; +0x88 when set and none of the
    // three; +0x8c when set and none of the three (an accent that is also +0x8c moves twice);
    // no accent: SetActiveRect of +0x2c..+0x38 moved by (dx, dy)
    void move(int dx, int dy);
    // CButton::Freeze(bool) (vt slot, N 0x100a3dd0, W 0x100a4590, WC 0x10015730, ric 0x10015710): +0x6d the
    // argument, then the onMove graphic (when set) Visible(argument); ric then, with +0x84 set, the onMove
    // graphic's CPlayable plays (on) or stops (off). unreachable in every game: the only references are the
    // CButton vtable and the export table (ric 0x10108d70, 0x10122b90)
    void freeze(bool on);
    // SetDeleteFlags N 0x1001a070: +0x6f, +0x70
    void setDeleteFlags(bool gfxFlag, bool sndFlag) {
        deleteGfx = gfxFlag;
        deleteSnd = sndFlag;
    }
    gfx::Drawable* getDragging() const { return gfxDrag; }      // GetDragging N 0x1001a090: +0x8c
    void hideStandardWhileOnMove(bool on) { hideStdOnMove = on; }  // N 0x1001a0a0: +0x71
    bool isSoundLocked() const { return soundLocked; }          // IsSoundLocked N 0x1001a100: +0x6e
    void lockSound(bool on) { soundLocked = on; }               // LockSound N 0x1001a110
    gfx::Drawable* getStandard() const { return gfxStd; }      // GetStandard N 0x1001a120: +0x7c
    gfx::Drawable* getOnMoveGfx() const { return gfxOnMove; }  // GetOnMove N 0x1001a130: +0x80
    gfx::Drawable* getOnClickGfx() const { return gfxOnClick; }  // GetOnClick N 0x1001a140: +0x84
    // GetSOOnMove N 0x1001a150 / GetSOOnClick N 0x1001a160: the CSound4 at +0x98 / +0x9c, here
    // the SOUND name kept in its place
    const std::string& getSOOnMove() const { return sndOnMove; }
    const std::string& getSOOnClick() const { return sndOnClick; }
    void setPlaySoundOnlyWhenSilence(bool on) { playOnlyWhenSilence = on; }  // N 0x1001a170: +0xa4
    void enableDragging(bool on) { draggable = on; }            // EnableDragging N 0x1001a180: +0xa5
    bool isDraggingEnabled() const { return draggable; }        // IsDraggingEnabled N 0x1001a190
    // getClick N 0x1001a1a0 (CXPoint*): +0x90, +0x94 into it
    void getClick(int* pt) const {
        pt[0] = lastClickX;
        pt[1] = lastClickY;
    }
    // static _release N 0x100a3f30 (CButton*): set: its vt 0 (the scalar deleting destructor, 1)
    static void release(Button* b) { delete b; }

    // port-rikn-2: the rest of CButton's members no code calls (N and W the same code, masked): unreachable in
    // RiKN/RiKwA, no reference but the export table and the vtables. the hot key strings and bytes no export of
    // either dll sets: +0x44 the key ("" from both ctors), +0x54 what was typed, +0x64 the byte that makes a match
    // end the unit, +0x68 its return code
    std::string hotKey, hotKeyTyped;  // +0x44, +0x54
    bool hotKeyEnds = false;          // +0x64
    int hotKeyRetCode = 0;            // +0x68
    int x3c = 0x47, x74 = 0;          // +0x3c (0x47 from the ctors), +0x74 (0)
    bool x40 = false;                 // +0x40
    // SetSound(int which, CSound4*) N 0x100a34b0 / W 0x100a3c70: 0 +0x98, 1 +0x9c, others nothing (the SOUND name
    // in place of the CSound4)
    void setSound(int which, const std::string& sound);
    // Accent(int which, bool) N 0x100a3a70 / W 0x100a4230: CHotSpot::Set 0x100f8460 of the hotspot (+0xa8) with
    // +0x7c (0), +0x80 (1) or +0x84 (2) and the bool; others nothing
    void accentOf(int which, bool noAlpha);
    // onKeyDown(char) N 0x100a3f50 / W 0x100a4710 (the CKeyListener part at +0x10): the key not "<ANY>": the char
    // appended to the typed text, which keeps its last key-length bytes (Right(len - min(key len, len))), upper
    // cased, and must equal the key; then with a unit on the hotspot (+0x34) and +0x64 set: setRetCode(+0x68)
    void onHotKey(char c);
    // CUnit6::setRetCode of the hotspot's unit with +0x68 when +0x64 is set: onKeyDown's end and CButton::onAction's
    // start (risp 0x10012d50, before CControl::onAction). risp's unit keeps the code in UnitRisp (+0xa4)
    void unitSetRetCode();
    int* unitRetCode = nullptr;
    // clone N 0x100a40b0 / W 0x100a4870: new CButton(window +0x14) and the copied members (+0x1c, +0x20, the rect,
    // +0x3c, +0x40, the two strings, +0x64, +0x68, +0x6c .. +0x71, +0x74 .. +0x8c, +0x98 .. +0xa5): into another
    // button's CButton part (not +0x90 / +0x94, +0xa6, nor the new hotspot)
    void cloneInto(Button& to) const;
    // clone of ric 0x10015d10 / riu 0x10013860 (button_ric_riu.cpp), through GameProfile::buttonClone: the new CButton
    // takes this one's id and the three bytes before the graphics are copied too
    void cloneIntoRicRiu(Button& to) const;

    // CHotSpotButton (vtable 0x1019bd54)
    int onMouseMove(int x, int y) override { return 0; }
    // CHotSpotButton vt 0x44 N 0x100a3a50 / W 0x100a4210 (port-rikn-2): the CButton's +0x1c set: Force(true); 0.
    // unreachable: OnMouseEvent dispatches only the types 1, 2, 4 and 8, none to this slot
    int onHotSpotVt44() {
        if (btnEnabled) force(true);
        return 0;
    }
    int onLButtonDown(int x, int y) override;
    int onLButtonUp(int x, int y) override;
    int onFocusOn(int x, int y) override;
    int onFocusOff(int x, int y) override;
    int onRButtonDown(int x, int y) override;

    // DragTarget
    void dragEnable(bool on) override { enable(on); }
    void onStartDragging(int x, int y) override;
    void onDragging(int x, int y) override;
    void onEndDragging(int x, int y) override;
    void moveDragged(gfx::Drawable* g, int dx, int dy) override;

    void forget(const gfx::Drawable* d) override;

private:
    template <class T>
    friend struct engine::state::StateIo;
    // +0xe0..+0xe4 never written (the bare ctor): what serialize stores is the heap's
    bool bareProps_ = false;
    int onClick(int x, int y);     // CButton::OnClick 0x10007950
    void playSound(const std::string& name);
    engine::Engine* eng() const;
};

// CUnit6::bringBackDraggingObjectPosition N 0x10028180 / W 0x100284d0: +0x50 (the dragged
// object) set: Invalidate (N vt 0x104, W vt 0x108: the same call, the vtable one slot longer in
// W), SetPosition(CXPoint) (vt 0x5c) back to +0x44 / +0x48, Invalidate again. unreachable in
// RiKN/RiKwA: no reference but the export table
void unitBringBack(engine::Unit& u);
// GameProfile::buttonForce of ric, riu and risp (button_ric_risp.cpp): Button::forceRic
bool buttonForceRic(Button& b, bool p);
// GameProfile::buttonClone of ric and riu (button_ric_riu.cpp): Button::cloneIntoRicRiu
void buttonCloneRicRiu(const Button& from, Button& to);
// GameProfile::btnRunner of riu (button_riu.cpp): MOUSE SHOW / HIDE / SET, KEYBOARD ISKEYDOWN as PIKLIB71 has them
bool btnRunnerRiu(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out);
// GameProfile::btnRunner of risp (button_risp.cpp): BUTTON ACCENT / SETSTD, MOUSE SHOW / HIDE / ENABLE / DISABLE /
// SET, KEYBOARD ENABLE / DISABLE as PIKLib61 has them
bool btnRunnerRisp(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out);
// the btn group's one risp runner entry (btnRunnerRisp, imageRunnerRisp, observerRunnerRisp), for the scene group's
// GameProfile::runnerRisp[6]
bool runnerRispBtn(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out);
// the BUTTON, MOUSE, KEYBOARD, IMAGE and CANVAS_OBSERVER names of the port's tables that PIKLib61's runs do not
// compare (button_risp.cpp); CMC_Runner's own names are not answered here
// riu's CButton hotspot (vtable 0x100b4414, made by 0x100131b0), slot 0x3c 0x10012cd0 (button_riu.cpp): with the
// button enabled (+0x18) Force(true) 0x100127c0, then 0. unreachable in riu: CHotSpot::OnMouseEvent 0x10027b40 sends
// events 1 / 2 / 4 / 8 to slots 0x20 / 0x24 / 0x28 / 0x2c and the rest to 0x1005f270, which calls no slot
int buttonHotspotSlot3cRiu(Button& b);
// riu's CKeyboard name lookup 0x1002a5a0 (button_riu.cpp), for the tests: the scan code, or -1
int keyCodeRiuForTest(const std::string& s);
// CUnit6::putOnCanvas(CXObject*, CMElement*) N 0x10027a10 and (CAnimo*, CMElement*) N 0x10027ab0
// (W 0x10027d60 / 0x10027e00, the same code): the priority 1000 when the element's ALWAYSONTOP
// is true, else its PRIORITY; TOCANVAS true: CRefreshScreen::put on +0x74 (the window's canvas).
// unreachable in RiKN/RiKwA: no reference but the export table
void unitPutOnCanvas(gfx::Canvas& canvas, gfx::Drawable* d, const script::CnvElement& e);

class Mouse : public InputObject, public engine::MouseListener {
public:
    Mouse(Container* c, const script::CnvElement* e);
    ~Mouse() override;
    std::vector<std::string> signalNames() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    bool onMouseMove(int x, int y) override;
    bool onClick(int button, int x, int y) override;
    bool onRelease(int button, int x, int y) override;
    bool onDblClick(int x, int y) override;

    bool enabled = true;        // +0x4c
    bool signals = true;        // +0x4d
    int x = 0, y = 0;           // +0x54/+0x58
    int lastClickX = 0, lastClickY = 0;  // +0x5c/+0x60
    bool shown = true;          // +0x64, SHOW / HIDE
    int cursorState = 1;        // riu +0x44: CMC_Mouse::set(int) 0x10058f00's last cursor, 1 from the ctor 0x10058dd0
    gfx::Rect activeRect;       // +0x6c..+0x78, SETACTIVERECT; x1 == x0 or y1 == y0 is everywhere
    int lastButton = 0;         // +0x7c

    // CMC_Mouse::setPosition 0x100060d7. caller: the calling script's container (the outro exception)
    void setPosition(int px, int py, const Container* caller = nullptr);
    // port-rikn-2 (N and W the same code, masked; unreachable in RiKN/RiKwA: no reference but the export table and
    // the vtable): set(int) N 0x1006c940 / W 0x1006cdd0: 1 SetMainCursor, 2 BeginWaitCursor, 3 BeginActiveCursor of
    // the window (+0x3c's +0x5c), others nothing
    void setCursorKind(int k);
    // move(dx, dy) N 0x1006cb00 / W 0x1006cf90: SetCursorPos(+0x54 + dx, +0x58 + dy), then +0x58 += dy, +0x54 += dx
    void moveBy(int dx, int dy);
    // onMouseMove(x, y, relative) N 0x1006cbc0 / W 0x1006d050: relative 1: the listener's vt 0 (onMouseMove) with
    // CXPoint +0x54 + (x, y); else with (x, y)
    void onMouseMoveRel(int px, int py, char rel);

private:
    bool inActive(int px, int py) const;
    engine::Engine* eng() const;
};

class Keyboard : public InputObject, public engine::KeyListener {
public:
    Keyboard(Container* c, const script::CnvElement* e);
    ~Keyboard() override;
    std::vector<std::string> signalNames() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    void onKeyDown(int code) override;
    void onKeyUp(int code) override;
    void onChar(unsigned char c) override;

    bool enabled = true;        // +0x5d
    std::string latestKey;      // +0x4c
    int latestChar = 0xff;      // +0x5c

private:
    engine::Engine* eng() const;
};

// an intended exception: the scene playing cutscenes is starting an outro one (engine::OutroCutscenes)
bool outroCutsceneStarting(const Container* caller);

}
