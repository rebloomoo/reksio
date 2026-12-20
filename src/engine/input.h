#pragma once
// mouse and keyboard as the original sees them: CDXMouse / CKeyboard queues flushed once per
// frame into CWindow::OnMouseMove / OnLButtonDown / OnKeyDown and the CHotSpot statics
#include "engine/state/io.h"
#include "gfx/canvas.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::engine {

class Clock;
class Unit;

// CHotSpot: a clickable area, a rect or a graphics object
class HotSpot {
public:
    virtual ~HotSpot() = default;
    bool enabled = false;        // +0x30
    bool focused = false;        // +0x32
    gfx::Rect rect;              // +0x18
    gfx::Drawable* gfx = nullptr;  // +0x1c
    bool ignoreAlpha = false;    // +0x40
    int prio = 0;                // +0x38
    bool cursorEnabled = true;   // +0x31 (EnableCursor 0x10006f87), the active cursor over it
    bool unitBound = false;      // +0x34 holds the scene's default unit (CMC_Button::createButton)
    Unit* unit = nullptr;        // +0x34 itself, as getUnit / setUnit see it
    void* parent = nullptr;      // +0x10, SetParent
    int id = 0;                  // +0x14: the CButton ctors' id (createButton -1, the others 0)
    void* mcButton = nullptr;    // +0x3c, setMCButton

    // the CHotSpot exports no engine code calls (N 0x100169c0 .. 0x10016a70, 0x100f84d0; W the
    // same code): unreachable in RiKN/RiKwA, no reference but the export table
    int getID() const { return id; }                // GetID N 0x100169c0: +0x14
    void setID(int v) { id = v; }                   // SetID N 0x100169d0
    Unit* getUnit() const { return unit; }    // getUnit N 0x100169e0: +0x34
    // setUnit N 0x100169f0: +0x34 = the unit (unitBound follows it)
    void setUnit(Unit* u) {
        unit = u;
        unitBound = u != nullptr;
    }
    bool isEnabled() const { return enabled; }      // IsEnabled N 0x10016a40: +0x30
    void enableCursor(bool on) { cursorEnabled = on; }  // EnableCursor N 0x10016a50: +0x31
    void setParent(void* p) { parent = p; }         // SetParent N 0x10016a60: +0x10
    void setMCButton(void* b) { mcButton = b; }     // setMCButton N 0x10016a70: +0x3c
    // CHotSpot::Set N 0x100f84d0 (three arguments, none read): 0
    int set(void*, void*, void*) { return 0; }

    // CHotSpot::getPriority 0x100019dd: the graphics object's canvas priority when bound
    int priority(const gfx::Canvas& c) const {
        // risp's button hotspot 0x10013120 (GameProfile::buttonPrioFromStd): the standard graphic's, else 0
        if (prioStd) return *prioStd ? c.priority(*prioStd) : 0;
        return gfx ? c.priority(gfx) : prio;
    }
    gfx::Drawable* const* prioStd = nullptr;
    // CHotSpot::TestHit 0x100019f1 + CGraphicsObject::testHit 0x100033b4
    bool testHit(int x, int y) const;

    // a destroyed graphics object must not be touched again
    virtual void forget(const gfx::Drawable* d) {
        if (gfx == d) gfx = nullptr;
    }

    // CHotSpotButton vtable 0x1019bd54
    virtual int onMouseMove(int x, int y) { return 0; }
    virtual int onLButtonDown(int x, int y) { return 0; }
    virtual int onLButtonUp(int x, int y) { return 0; }
    virtual int onFocusOn(int x, int y) { return 0; }
    virtual int onFocusOff(int x, int y) { return 0; }
    virtual int onRButtonDown(int x, int y) { return 0; }
};

// CMouseListener
class MouseListener {
public:
    virtual ~MouseListener() = default;
    virtual bool onMouseMove(int x, int y) { return false; }
    virtual bool onClick(int button, int x, int y) { return false; }    // button 0 left, 1 right, 2 middle
    virtual bool onRelease(int button, int x, int y) { return false; }
    virtual bool onDblClick(int x, int y) { return false; }
    // the port's own, for the touch screen's tap toggle (platform/touchtoggle.h): whether onClick(0, x, y) would take
    // the click now, without doing anything. false where not told
    virtual bool takesClickAt(int x, int y) const { return false; }
    // vt 0x18 onSetFocus N 0x10015700 / vt 0x1c onLooseFocus N 0x10015710: empty
    virtual void onSetFocus() {}
    virtual void onLooseFocus() {}
};

// CKeyListener
class KeyListener {
public:
    virtual ~KeyListener() = default;
    virtual void onKeyDown(int code) {}
    virtual void onKeyUp(int code) {}
    virtual void onChar(unsigned char c) {}
};

// the CControl side of a drag (CButton): what the unit calls back
class DragTarget {
public:
    virtual ~DragTarget() = default;
    virtual void dragEnable(bool on) = 0;                      // vtable 0x30, CButton::Enable
    virtual void onStartDragging(int x, int y) = 0;            // 0x5c
    virtual void onDragging(int x, int y) = 0;                 // 0x60
    virtual void onEndDragging(int x, int y) = 0;              // 0x64
    virtual void moveDragged(gfx::Drawable* g, int dx, int dy) = 0;  // CGraphicsObject::Move 0x68
};

// the scene's default CUnit6 (CMC_Scene::getDefUnit 0x10001be0, made once, initialized by every
// scene) as far as buttons see it: its flags and the drag of one graphics object. it listens to
// the mouse at priority 100000
class Unit : public MouseListener {
public:
    // the ctor 0x10027b50 clears both; initialize 0x10027de0 sets +0x80, the scene's first redraw
    // (onInitialUpdate 0x10027fb0) +0x58, done 0x10028000 clears both
    bool active = false;      // +0x80 isActive 0x10004d95
    bool updated = false;     // +0x58 wasInitiallyUpdated 0x10006c03
    bool dragging = false;    // +0x34 isDragging 0x100068f2
    bool endOnClick = false;  // +0x35 setDraggingMode, never called by the dll
    DragTarget* target = nullptr;      // +0x4c
    gfx::Drawable* dragged = nullptr;  // +0x50
    int savedPriority = 0;             // +0x38
    int lastX = 0, lastY = 0;          // +0x3c / +0x40
    gfx::Canvas* canvas = nullptr;
    // CMC_Scene+0x110 (setDraggedName 0x10002f77), what SCENE^GETDRAGGEDNAME returns
    std::string draggedName;

    // onStartDragging 0x10006474
    bool startDragging(gfx::Canvas& c, gfx::Drawable* g, int x, int y, DragTarget* t);
    // onEndDragging 0x100051dc
    void endDragging(int x, int y);
    // done 0x10003a8a drops a drag without any signal
    void cancel();
    // +0x44 / +0x48: the dragged object's GetPosition (vt 0xd8) at onStartDragging, which only
    // bringBackDraggingObjectPosition reads (objects/button.cpp unitBringBack)
    int startX = 0, startY = 0;

    // the CUnit6 exports no engine code calls (N and W the same code): unreachable in RiKN/RiKwA,
    // no reference but the export table
    int retCode = 0;                   // +0x78, 0 from the ctor
    std::vector<std::string> retPath;  // +0x7c, a CXArray(0x65, 0.75) from the ctor
    void setActivity(bool on) { active = on; }       // setActivity N 0x10027f80: +0x80
    void exit() { retCode = 1; }                     // exit N 0x10027fa0: +0x78 = 1
    bool quitOnError(int) { return false; }          // quitOnError N 0x100280c0: false
    bool getDraggingMode() const { return endOnClick; }    // getDraggingMode N 0x100281e0: +0x35
    void setDraggingMode(bool on) { endOnClick = on; }      // setDraggingMode N 0x100281f0
    void* getDraggedData() const { return nullptr; }       // getDraggedData N 0x10028200: 0
    void setDraggedData(void*) {}                           // setDraggedData N 0x10028210: empty
    int getRetCode() const { return retCode; }              // getRetCode N 0x10028960: +0x78
    void setRetCode(int v) { retCode = v; }                 // setRetCode N 0x10028950 (port-rikn-2): +0x78 = v
    std::vector<std::string>* getRetPath() { return &retPath; }  // getRetPath N 0x10028a30: +0x7c
    // setCursor(CGraphicsObject*) N 0x10028a50 / W 0x10028da0 (vt only, no code caller): +0x8c,
    // which no unit code reads
    void* cursor8c = nullptr;
    void setCursor(void* g) { cursor8c = g; }

    bool onMouseMove(int x, int y) override;
    bool onClick(int button, int x, int y) override;
    bool onRelease(int button, int x, int y) override;
};

// CInputPoller added with CWindow::addIPoller 0x100057bd (joysticks): CWindow::Tick
// 0x100049c6 ticks each one, later flushSignals(true) queues into scripts
class Poller {
public:
    virtual ~Poller() = default;
    virtual void tick() = 0;
    virtual void flushSignals(bool fire) = 0;
};

// DirectInput scan codes the scripts know by name (CMC_Keyboard::getKeySignal 0x10002b26)
const char* keySignalName(int code);
// riu's getKeySignal 0x10057ac0 (keysignal_riu.cpp)
const char* keySignalNameRiu(int code);
// a graphics object's testHit (vt 0x50 in riwc, 0x60 in N): its class's own (Drawable::testHitOwn), else
// CGraphicsObject::testHit 0x100033b4 (riwc 0x10031890): the bounding box, then the alpha unless skipped
bool gfxTestHit(const gfx::Drawable* gfx, int x, int y, bool ignoreAlpha, bool inclusive = false);
// CKeyboard::isKeyPressed 0x10007342 name -> code, -1 unknown, -2 any shift, -3 any ctrl, -4 any alt;
// other names go by their first character (' ', '0'..'9', 'A'..'Z' only, case sensitive)
int keyCodeByName(const std::string& name);

// CKeyboard::getChar 0x100055ce: the character of a scan code, -1 for none. shift and alt as
// GetKeyState sees them, language as CKeyboard::initLanguage 0x10003efe picks the local table
int keyChar(int code, bool shift, bool alt, int language);
// the local table's vtable 0 on a character keyChar found (by the language as initLanguage picks the table)
int keyLocalChar(int c, bool alt, int language);
// the local table's filter (vtable 4): polish takes everything, czech / hungarian only letters
bool keyCharAccepted(int c, int language);

// CWindow cursor handles: +0x58 main, +0x5c active, +0x60 wait (nemo.exe loads all three)
enum CursorShape { CursorMain = 1, CursorActive = 2, CursorWait = 3 };

// one call of the host into the game's input (the window's mouse, keys, focus), as a movie of the tas tools holds it
// (platform/tas.h): what the game takes, in game coordinates, whatever the window or the host's mouse rate
struct HostEvent {
    enum Kind : uint8_t {
        Move,      // mouseMoved(a, b)
        Button,    // mouseButton(a, b != 0): a 0 left, 1 right, 2 middle
        Touch,     // touchButton(a, b != 0)
        Key,       // key(a, b != 0)
        DblClk,    // postLButtonDblClk(a, b)
        Focus,     // onActivateApp(a != 0)
        Arrive,    // pointerArrived()
        Locks,     // setLocks(a != 0, b != 0): caps lock, num lock
        Recentre,  // leaveRecentred(a, b)
        Repeat,    // keyRepeat(a): the system's repeated key down (ric)
        Relaunch,  // the tas tools': the game quit and started again (platform/tas.h), no call of the input's
    };
    Kind kind = Move;
    int a = 0, b = 0;
    bool operator==(const HostEvent& o) const { return kind == o.kind && a == o.a && b == o.b; }
};

// who may call the input's host entries (the tas tools): open (anyone, the default), record (each outermost call is
// told to tap and dropped: the pass that takes it makes it again), block (the host's calls are dropped: a movie plays)
enum class HostGate : uint8_t { Open, Record, Block };

class Input {
public:
    // the unit hears the mouse only from CUnit6::initialize on (unitInitialize)
    explicit Input(Clock& c) : clock_(c) {}

    // ---- platform side -----------------------------------------------------
    void mouseMoved(int x, int y);
    // the tas tools: the gate, what a recorded call is told to, and one event made again as the host's call
    HostGate gate = HostGate::Open;
    std::function<void(const HostEvent&)> tap;
    void apply(const HostEvent& e);
    // the caps and num lock the window reads from the system (sdl's mod state)
    void setLocks(bool caps, bool num);
    // input polls the passes made (CDXMouse::tick, a window message taken, the exe's poll): a pass that made none
    // took no input (the tas tools' lag count). no part of a state
    uint64_t polls = 0;
    // where the mouse already is when the game starts: only the position, no event comes of it
    void seedMouse(int x, int y) { mx_ = x; my_ = y; seeded_ = true; picked_ = true; }
    // the mouse is here, nothing told of it (a loaded state's point, state::placeMouse)
    void placeMouse(int x, int y) { mx_ = x; my_ = y; }
    // the game was picked in the launcher (the intended exceptions hold only then)
    bool picked() const { return picked_; }
    // both games open with MOUSE^SETPOSITION(50,550) in cutscenki: after a launcher pick that one
    // leaves the mouse where it is. true once, for the call that gets kept back
    bool takeSeed() { bool s = seeded_; seeded_ = false; return s; }
    // an intended exception: the start-up call kept back reports the pointer where it is as a
    // move, so a game that draws its own cursor from MOUSE ONMOVE (riwc and ric: G_CURSOR in
    // Game.cnv) shows it there and not at the animation's 0,0 until the hand is moved. the dll's
    // SetCursorPos gives no such move: riwc's CDXMouse and ric's exe poll (Czarodzieje.exe 0x4072c0)
    // read the device, which did not move, and ric's window procedure leaves WM_MOUSEMOVE to
    // DefWindowProcA
    void pointerArrived();
    bool seedWaiting() const { return seeded_; }
    void mouseButton(int button, bool down);
    // a finger's press (the touch gestures): as mouseButton, but under ric's mouseDirect an up that comes before a
    // poll saw the down waits for the next poll. GetDeviceState (Czarodzieje.exe 0x4072c0) reads the state once a
    // pass, so a press and release between two reads is never seen; a mouse click is that short only from a
    // script, a tap or a two finger right click easily is. a mouse keeps mouseButton's timing. an intended exception
    // the exe has no touch input, so this wait is the port's own
    void touchButton(int button, bool down);
    void key(int code, bool down);

    // ---- per frame (CWindow::Tick) ----
    // the pollers' tick (vtable 0), after the redraw and before the timers: CDXMouse::tick
    // turns the buffered device records into the queued entries
    void tick();
    // the pollers' flushSignals, after timers and animations
    void flush(const gfx::Canvas& canvas);

    // ---- registration -------------------------------------------------------
    void addHotSpot(HotSpot* h) { hotspots_.push_back(h); }
    void removeHotSpot(HotSpot* h);
    // the registered hotspots, in order (the web checks' bloomoo_hotspots reads them)
    const std::vector<HotSpot*>& hotSpots() const { return hotspots_; }
    // CWindow::registerMouseListener 0x10007545: a CSortedVector by priority (ascending, a new
    // one after equals), called from the top; a listener already in is not added again
    void addMouseListener(MouseListener* l, int priority = 0);
    void removeMouseListener(MouseListener* l);
    // checks: how often a listener is in the list
    int mouseListenerCount(const MouseListener* l) const {
        int n = 0;
        for (auto& e : mouseListeners_) n += e.l == l;
        return n;
    }
    void addKeyListener(KeyListener* l) { keyListeners_.push_back(l); }
    void removeKeyListener(KeyListener* l);
    // once (addIPoller checks the list), removeIPoller
    void addPoller(Poller* p);
    void removePoller(Poller* p);
    // CWindow::removeAllIPollers N 0x10102680 / W 0x10102f00: +0xb4's vt 0x54, CXArray::removeAll.
    // unreachable in RiKN/RiKwA: no reference but the export table
    void removeAllPollers() { pollers_.clear(); }
    // CWindow::setMouseCaption N 0x101031b0 / W 0x10103a50 (listener): +0xa0 not empty and its last
    // entry's listener (the top one) not this one: that one's vt 0x1c onLooseFocus,
    // removeMouseListener(listener), the listener's vt 0x1c onLooseFocus too, then
    // registerMouseListener(listener, 1000000). unreachable in RiKN/RiKwA: no reference but the
    // export table
    void setMouseCaption(MouseListener* l);
    // a graphics object is going away, drop references to it
    void forget(const gfx::Drawable* d);

    // CWindow+0x2a, MOUSE^ENABLE / DISABLE
    bool mouseEnabled = true;
    // CHotSpot::minPriority / maxPriority statics
    int minPriority = 0;
    int maxPriority = 10000000;
    // CKeyboard+0x18: CKeyboard(CWindow*) N 0x100d62b0 / W 0x100d6330 (the same) sets it to 1
    // (0x100d63d3), so a window starts with auto repeat on; both games turn it off in
    // __PRZYGODA_INIT__ (KEYBOARD^SETAUTOREPEAT(FALSE))
    bool autoRepeat = true;
    // ::ShowCursor display counter: MOUSE^SHOW / HIDE add or take one, shown while >= 0
    int cursorCount = 0;
    bool cursorVisible = true;
    void showCursor(bool on) {
        cursorCount += on ? 1 : -1;
        cursorVisible = cursorCount >= 0;
    }

    // ::SetCursor as the window calls it; cursorShape is the last one set
    bool windowActive = true;  // CWindow +0xc4 (Engine::activateApp)
    bool hasMainCursor = true, hasActiveCursor = true, hasWaitCursor = true;
    bool cursorLocked = false;        // +0x54 LockCursor 0x1000378d / UnLockCursor 0x10005e7f
    bool activeCursorLocked = false;  // +0x64 lockActiveCursor 0x1000768f
    int cursorShape = CursorMain;
    // SetMainCursor 0x100060a0, also EndWaitCursor 0x10006bf4 and EndActiveCursor 0x1000576d
    void setMainCursor() {
        if (hasMainCursor && !cursorLocked) cursorShape = CursorMain;
    }
    void endActiveCursor() { setMainCursor(); }
    void endWaitCursor() { setMainCursor(); }
    // BeginWaitCursor 0x10002077
    void beginWaitCursor() {
        if (hasWaitCursor && !cursorLocked) cursorShape = CursorWait;
    }
    // BeginActiveCursor 0x10005268
    void beginActiveCursor() {
        if (hasActiveCursor && !activeCursorLocked && !cursorLocked) cursorShape = CursorActive;
    }
    void lockActiveCursor(bool on) {
        endWaitCursor();
        activeCursorLocked = on;
    }

    // ClipCursor (CMC_Mouse::setClipRect 0x10004eee, reset 0x10002a63), window coordinates:
    // the cursor stays inside, right and bottom excluded
    bool clipOn = false;
    gfx::Rect clip;
    void clipCursor(const gfx::Rect* r);
    // the CMC_Mouse statics 0x10231900..0c: the rect setClipRect clipped to last
    gfx::Rect mouseClip;
    // CMC_Mouse::setClipRect 0x10004eee: kept in the statics, then ClipCursor
    void setClipRect(const gfx::Rect& r);
    // CMC_Mouse::reset 0x10002a63: the statics cleared only when asked, ClipCursor(NULL)
    void mouseReset(bool clear);
    // CMC_Mouse::restore 0x10006afa: the kept rect again, or none when it is empty
    void mouseRestore();

    // CWindow+0xc4 isActive / Activate: WM_ACTIVATEAPP through OnActivateApp 0x1000301c. the
    // ctor clears it and nemo.exe calls OnActivateApp(TRUE) right after (0x40800f)
    bool appActive = true;
    // CWindow::isActive N 0x1000f300 / Activate N 0x1000f310 (W 0x1000f340 / 0x1000f350): +0xc4.
    // unreachable in RiKN/RiKwA: no reference but the export table
    bool isActive() const { return appActive; }
    void activate(bool on) { appActive = on; }
    // WM_ACTIVATEAPP: OnActivateApp 0x1000301c and the exe's window procedure after it (input.cpp)
    int onActivateApp(bool active);
    // the engine's parts of it: the window's flag and the screen's onFocusOn / onFocusOff (Engine::activateApp),
    // before the mouse's; then the exe's Invalidate(NULL) (Engine::activated)
    std::function<void(bool)> activateScreen;
    std::function<void(bool)> activated;
    // WM_LBUTTONDBLCLK as nemo.exe's window procedure 0x406fa0 gets it: dispatched to
    // CWindow::OnLButtonDblClk before the next domodal, only while the window is active
    void postLButtonDblClk(int x, int y);
    // the messages taken since the last pass, delivered at the start of the next one
    void dispatchMessages();
    // CMC_Mouse::setPosition 0x100060d7 / move 0x100028ce: SetCursorPos only. no input event comes
    // of it (directinput reads the device, which did not move) and CDXMouse keeps its last
    // position (+0x10 / +0x14) until the next real move; the host pointer is warped there
    std::function<void(int, int)> warpCursor;
    // the system's pointer is locked (sdl's relative mode, a recentring scene on the desktop): SetCursorPos moves the
    // game's point as ever but not the hidden pointer, which stays put (no shake for macos to find it by)
    bool hostWarpOff = false;
    void setCursorPos(int x, int y);
    // setCursorPos's guard is on (not BLOOMOO_STRICT=1, not BLOOMOO_NOWARPMOVE=1)
    static bool warpMoves();
    // an intended exception: a scene that drew its own cursor away from a pointer it kept
    // recentring (GameProfile::recentredCursor, ric's magic) has ended with its cursor at x, y. the pointer goes there
    // and the game hears it there (a move at the next poll), so the next scene's cursor goes on from where it was
    // drawn and does not jump to the recentred pointer at the first move. nothing with the guard off
    void leaveRecentred(int x, int y);
    // a pass of the game begins (Runtime::frame): no move told in it yet (setCursorPos's guard)
    void passBegins() { moveTold_ = false; }
    // where the game's last SetCursorPos put the pointer; false when it never did
    bool lastWarp(int& x, int& y) const {
        x = warpX_;
        y = warpY_;
        return warped_;
    }

    // CKeyboard+0x634 local table, from the language (2 czech, 6 hungarian, else polish)
    int language = 0;
    // a game whose keyboard is its own (game().keyboardTick, riwc): the device records (code, down) since the
    // last tick, and that game's keyboard model, which its hooks keep
    std::vector<std::pair<int, bool>> keyRecords;
    std::shared_ptr<void> keyboardModel;

    // ric (GameProfile windowDomodal / mouseDirect): Czarodzieje.exe's loop 0x406bf0 takes one window message a pass
    // (GetMessageA; the window procedure 0x406a00 never validates WM_PAINT, so the queue is never empty and the loop
    // never waits) and polls the DirectInput mouse after it (0x4072c0)
    // GetKeyState(VK_CAPITAL)'s toggle, set by the platform
    bool capsLock = false;
    // num lock's toggle, set by the platform (TranslateMessage's keypad digits)
    bool numLock = true;
    // WM_KEYDOWN / WM_KEYUP or WM_SYSKEYDOWN / WM_SYSKEYUP for a key change (keyTranslates: a WM_CHAR follows it)
    int keyMessageType(int code, bool down) const;
    bool keyTranslates(int code) const;
    // a key held down: the system's repeated WM_KEYDOWN (no change of the device's state)
    void keyRepeat(int code);
    // the next message: WM_KEYDOWN / WM_KEYUP tick the keyboard (keyMessage), WM_LBUTTONDBLCLK reaches
    // OnLButtonDblClk while the window is active (+0x98); the rest goes to DefWindowProcA. false when none waited
    bool pumpMessage(const gfx::Canvas& c);
    // 0x4072c0, while the window is active: GetDeviceState (lX, lY since the last read, the buttons now),
    // GetCursorPos + ScreenToClient; OnMouseMove when lX + lY != 0, then each button whose state changed against
    // the exe's own bytes (0x411028 left, 0x41102a right, 0x411029 middle) down or up at the cursor, at once
    void pollMouseDirect(const gfx::Canvas& c);
    size_t waitingMessages() const { return winMsgs_.size(); }
    // riu's window procedure 0x100a23d0 for the next waiting message (game.h wndProcRiu); false when none waited
    bool dispatchRiu(const gfx::Canvas& c);
    // for the checks only (the page's ?tracecursor): each message the window procedure takes, its type and point. reads
    // only, unset in every run that is not asked for it
    std::function<void(int type, int x, int y)> messageTrace;
    // riu's global 0x102b55dd: CWindow::Tick 0x100a3c10 sets it after each frame, a WM_LBUTTONDOWN needs it and
    // clears it (one left press a frame)
    bool riuFrameRan = false;

    // the scene's default unit
    Unit& unit() { return unit_; }
    // CUnit6::initialize 0x10027de0 (W 0x10028130, the same): +0x80 = 1, then the key listener
    // (its onKeyDown is the edit box part, objects/editbox.cpp) and the mouse listener at 100000
    void unitInitialize();
    // CUnit6::done 0x10028000 (W 0x10028350): +0x34, +0x80, +0x58 = 0, both listeners removed
    void unitDone();

    int mouseX() const { return mx_; }
    int mouseY() const { return my_; }
    // CDXMouse +0x10 / +0x14, the point the button entries take (Input::tick)
    int dxPointX() const { return dxX_; }
    int dxPointY() const { return dxY_; }
    // CDXMouse::getPosition N 0x100a2cf0 / W 0x100a34b0 (CXPoint*): +0x10, +0x14 into it.
    // unreachable in RiKN/RiKwA: no reference but the export table
    void dxGetPosition(int* pt) const {
        pt[0] = dxX_;
        pt[1] = dxY_;
    }
    // the entries tick queued for the next flush (tests)
    size_t queuedMouseEntries() const { return mouseQueue_.size(); }
    bool buttonDown(int b) const { return b >= 0 && b < 3 && buttons_[b]; }
    bool keyDown(int code) const { return code >= 0 && code < 256 && keys_[code]; }
    // riu's keyboard poll 0x1002a200: GetDeviceState(0x100, +0x20) takes the device's table into the one ISKEYDOWN
    // (0x1002a5a0, byte +0x20 + code) and the poll's own walk read
    void pollKeyState() { std::copy(std::begin(keysDevice_), std::end(keysDevice_), std::begin(keys_)); }
    // GetTickCount where a poll reads it more than once in a pass (risp's keyboard poll FUN_10024d60, per key)
    uint32_t clockNow() const;
    // CKeyboard::isAnyKeyPressed 0x1000409d
    bool anyKeyDown() const;

    // CHotSpot::findAt 0x10002f54
    HotSpot* findAt(const gfx::Canvas& c, int x, int y) const;
    // the port's own, for the touch screen's tap toggle: a left press at x, y would go to l and l would take it (no
    // enabled hotspot hit there, no listener heard before l takes it: onLButtonDown's order)
    bool clickTakenBy(const gfx::Canvas& c, int x, int y, const MouseListener* l) const;
    // CWindow handlers, public for tests
    int onMouseMove(const gfx::Canvas& c, int x, int y);
    int onLButtonDown(const gfx::Canvas& c, int x, int y);
    int onLButtonUp(const gfx::Canvas& c, int x, int y);
    void onButton(int type, int x, int y);
    // CWindow::OnRButtonDown 0x10002414 / OnLButtonDblClk 0x1000748c
    int onRButtonDown(int x, int y);
    int onLButtonDblClk(int x, int y);
    void onKeyDown(int code);
    void onKeyUp(int code);
    // CWindow::OnChar 0x10006f5a
    void onChar(unsigned char c);

private:
    template <class T>
    friend struct state::StateIo;
    Clock& clock_;
    struct Signal {
        int type, x, y;  // 1 move, 2/3 left down/up, 4/5 middle, 6/7 right
    };
    std::vector<Signal> mouseQueue_;  // CDXMouse +0x1c, the entries of this pass
    // the device buffer since the last tick: 0 a move record, else the button entry type
    std::vector<int> mouseRecords_;
    int dxX_ = 0, dxY_ = 0;  // CDXMouse +0x10 / +0x14
    std::vector<std::pair<int, int>> dblClks_;  // posted WM_LBUTTONDBLCLK points
    std::vector<int> keyDowns_, keyUps_, keyChars_;  // CKeyboard +0x618 / +0x61c / +0x620
    uint32_t lastKeyFlush_ = 0;
    int mx_ = 0, my_ = 0;
    bool seeded_ = false;
    bool picked_ = false;
    bool buttons_[3] = {};
    bool keys_[256] = {};
    // riu: DirectInput's own table the device keeps; the poll's GetDeviceState copies it into keys_ (pollKeyState)
    bool keysDevice_[256] = {};
    std::vector<HotSpot*> hotspots_;
    struct ListenerEntry {
        MouseListener* l;
        int priority;
    };
    std::vector<ListenerEntry> mouseListeners_;
    Unit unit_;
    std::vector<KeyListener*> keyListeners_;
    std::vector<Poller*> pollers_;
    // ric: the window messages waiting (type: 0x100 / 0x101 keys, 0x200 a move, 0x201 .. 0x208 buttons, 0x203 a
    // double click at x, y), the DirectInput mouse's lX / lY since its last read, the exe's button bytes
    struct WinMsg {
        int type, x, y;
    };
    std::deque<WinMsg> winMsgs_;
    int relX_ = 0, relY_ = 0;
    bool warped_ = false;
    bool moveTold_ = false;  // a move told to the game in this pass (a poll's, a record's, a WM_MOUSEMOVE's)
    int warpX_ = 0, warpY_ = 0;
    bool arrived_ = false;  // ric: pointerArrived's move, told at the next poll
    int hostDepth_ = 0;  // the host's calls inside one another (touchButton's mouseButton): the outermost is told
    friend struct HostCall;
    uint8_t exeButtons_[3] = {};
    bool touchDown_[3] = {};     // touchButton: pressed since the last poll
    bool touchUpWaits_[3] = {};  // and released before it: the up is given after that poll
};

}
