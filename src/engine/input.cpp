#include "engine/input.h"
#include "objects/behaviour.h"

#include "engine/game.h"
#include "engine/rvecstatics.h"
#include "engine/timers.h"
#include "objects/freedgfx.h"
#include "script/xstring.h"

#include <algorithm>
#include <cstdlib>

namespace bloomoo::engine {

// a call of the host into the input (Input::gate): the outermost one is told to the tap when recording, and dropped
// when the gate blocks (a movie plays); calls it makes itself (touchButton's mouseButton, the clip's move) go through
struct HostCall {
    Input& in;
    bool blocked = false;
    HostCall(Input& in, HostEvent e) : in(in) {
        if (in.hostDepth_ == 0) {
            // recording queues the call too: the movie's pass makes it, the same way a playback does
            if (in.gate == HostGate::Record && in.tap) in.tap(e);
            if (in.gate != HostGate::Open) {
                blocked = true;
                return;
            }
        }
        in.hostDepth_++;
    }
    ~HostCall() {
        if (!blocked) in.hostDepth_--;
    }
};

void Input::apply(const HostEvent& e) {
    const HostGate g = gate;
    gate = HostGate::Open;
    switch (e.kind) {
    case HostEvent::Move: mouseMoved(e.a, e.b); break;
    case HostEvent::Button: mouseButton(e.a, e.b != 0); break;
    case HostEvent::Touch: touchButton(e.a, e.b != 0); break;
    case HostEvent::Key: key(e.a, e.b != 0); break;
    case HostEvent::DblClk: postLButtonDblClk(e.a, e.b); break;
    case HostEvent::Focus: onActivateApp(e.a != 0); break;
    case HostEvent::Arrive: pointerArrived(); break;
    case HostEvent::Locks: setLocks(e.a != 0, e.b != 0); break;
    case HostEvent::Recentre: leaveRecentred(e.a, e.b); break;
    case HostEvent::Repeat: keyRepeat(e.a); break;
    case HostEvent::Relaunch: break;  // (the tas tools' own: app_main.cpp ends the game for it)
    }
    gate = g;
}

void Input::setLocks(bool caps, bool num) {
    HostCall hc(*this, {HostEvent::Locks, caps ? 1 : 0, num ? 1 : 0});
    if (hc.blocked) return;
    capsLock = caps;
    numLock = num;
}

bool HotSpot::testHit(int x, int y) const {
    if (!enabled) return false;
    // riu's TestHit 0x10028070: CXRect::IsInRect 0x10089ae0 / 0x10089b10, the right and bottom edges included, for
    // the active rect and for the graphic's box
    const bool inclusive = game().hotspotRectInclusive;
    auto in = [inclusive](const gfx::Rect& r, int px, int py) {
        return inclusive ? px >= r.x0 && px <= r.x1 && py >= r.y0 && py <= r.y1 : r.contains(px, py);
    };
    if (rect.x1 != rect.x0 && rect.y1 != rect.y0) return in(rect, x, y);
    if (!gfx) return false;
    objects::touchFreedGfx(gfx, "CHotSpot::TestHit 0x100019f1 (a graphic ~CButton 0x100a3130 deleted)");
    return gfxTestHit(gfx, x, y, ignoreAlpha, inclusive);
}

bool gfxTestHit(const gfx::Drawable* gfx, int x, int y, bool ignoreAlpha, bool inclusive) {
    // the class's own slot first (riwc's VIRTUALGRAPHICSOBJECT 0x100e8b30)
    if (int own = gfx->testHitOwn(x, y, ignoreAlpha); own >= 0) return own != 0;
    // CGraphicsObject::testHit: inside the bounding box, then the alpha unless told to skip it. riu's CHotSpot::TestHit
    // 0x10028070 tests the box with the right and bottom edges included (inclusive)
    const gfx::Rect b = gfx->boundingBox();
    if (inclusive ? !(x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1) : !b.contains(x, y)) return false;
    // riwc 0x10031890 takes no flag: the alpha test whenever +0xb0 is set (0x100318ed)
    if (gfx->hasAlpha() && (!ignoreAlpha || game().testHitAlwaysAlpha)) return gfx->alphaAt(x, y) != 0;
    return true;
}

// the jump table of CMC_Keyboard::getKeySignal; the keypad digits share the digit names. ric's 0x1007a890 has no
// digit cases at all: the digit row and the keypad give "" (keySignalNoDigits)
const char* keySignalName(int code) {
    if (engine::game().keySignalNoDigits && ((code >= 0x02 && code <= 0x0b) || code == 0x47 || code == 0x48 ||
                                             code == 0x49 || (code >= 0x4b && code <= 0x4d) || (code >= 0x4f && code <= 0x52)))
        return "";
    switch (code) {
    case 0x01: return "ESC";
    case 0x02: case 0x4f: return "1";
    case 0x03: case 0x50: return "2";
    case 0x04: case 0x51: return "3";
    case 0x05: case 0x4b: return "4";
    case 0x06: case 0x4c: return "5";
    case 0x07: case 0x4d: return "6";
    case 0x08: case 0x47: return "7";
    case 0x09: case 0x48: return "8";
    case 0x0a: case 0x49: return "9";
    case 0x0b: case 0x52: return "0";
    case 0x0f: return "TAB";
    case 0x10: return "Q";
    case 0x11: return "W";
    case 0x12: return "E";
    case 0x13: return "R";
    case 0x14: return "T";
    case 0x15: return "Y";
    case 0x16: return "U";
    case 0x17: return "I";
    case 0x18: return "O";
    case 0x19: return "P";
    case 0x1c: return "ENTER";
    case 0x1d: return "LCTRL";
    case 0x1e: return "A";
    case 0x1f: return "S";
    case 0x20: return "D";
    case 0x21: return "F";
    case 0x22: return "G";
    case 0x23: return "H";
    case 0x24: return "J";
    case 0x25: return "K";
    case 0x26: return "L";
    case 0x2a: return "LSHIFT";
    case 0x2c: return "Z";
    case 0x2d: return "X";
    case 0x2e: return "C";
    case 0x2f: return "V";
    case 0x30: return "B";
    case 0x31: return "N";
    case 0x32: return "M";
    case 0x36: return "RSHIFT";
    case 0x38: return "LALT";
    case 0x39: return "SPACE";
    case 0x3a: return "CAPSLOCK";
    case 0x3b: return "F1";
    case 0x3c: return "F2";
    case 0x3d: return "F3";
    case 0x3e: return "F4";
    case 0x3f: return "F5";
    case 0x40: return "F6";
    case 0x41: return "F7";
    case 0x42: return "F8";
    case 0x43: return "F9";
    case 0x44: return "F10";
    case 0x57: return "F11";
    case 0x58: return "F12";
    case 0x9d: return "RCTRL";
    case 0xb8: return "RALT";
    case 0xc7: return "HOME";
    case 0xc8: return "UP";
    case 0xc9: return "PGUP";
    case 0xcb: return "LEFT";
    case 0xcd: return "RIGHT";
    case 0xcf: return "END";
    case 0xd0: return "DOWN";
    case 0xd1: return "PGDN";
    case 0xd2: return "INSERT";
    case 0xd3: return "DELETE";
    default: return "";
    }
}

int keyCodeByName(const std::string& name) {
    std::string n = script::lower(name);
    if (n == "left") return 0xcb;
    if (n == "up") return 0xc8;
    if (n == "down") return 0xd0;
    if (n == "right") return 0xcd;
    if (n == "lshift") return 0x2a;
    if (n == "rshift") return 0x36;
    if (n == "shift") return -2;
    if (n == "lctrl") return 0x1d;
    if (n == "rctrl") return 0x9d;
    if (n == "ctrl") return -3;
    if (n == "lalt") return 0x38;
    if (n == "ralt") return 0xb8;
    if (n == "alt") return -4;
    if (n == "space") return 0x39;
    // anything else: a jump table on the first character only, no length check and no case
    // folding ('a' or '!' stay -1, which reads the byte before the key array: the top byte
    // of the device pointer, never 0x80 in user space)
    if (name.empty()) return -1;
    char c = name[0];
    if (c == ' ') return 0x39;
    if (c == '0') return 0x0b;
    if (c >= '1' && c <= '9') return c - '1' + 2;
    if (c >= 'A' && c <= 'Z') {
        static const int letters[26] = {0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                        0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c};
        return letters[c - 'A'];
    }
    return -1;
}

// the polish table (vtable 0x1019d1a4, 0x100d5cc0): alt + letter gives the cp1250 letter
static int polishChar(int c, bool alt) {
    if (!alt) return c;
    switch (c) {
    case 'A': return 0xa5;
    case 'C': return 0xc6;
    case 'E': return 0xca;
    case 'L': return 0xa3;
    case 'N': return 0xd1;
    case 'O': return 0xd3;
    case 'S': return 0x8c;
    case 'X': return 0x8f;
    case 'Z': return 0xaf;
    case 'a': return 0xb9;
    case 'c': return 0xe6;
    case 'e': return 0xea;
    case 'l': return 0xb3;
    case 'n': return 0xf1;
    case 'o': return 0xf3;
    case 's': return 0x9c;
    case 'x': return 0x9f;
    case 'z': return 0xbf;
    default: return c;
    }
}

// czech / hungarian (0x100d5e10 / 0x100d5ed0): qwertz, y and z swap places
static int qwertzChar(int c) {
    switch (c) {
    case 'Y': return 'Z';
    case 'Z': return 'Y';
    case 'y': return 'z';
    case 'z': return 'y';
    default: return c;
    }
}

// the local table's vtable 0 (CKeyboard +0x634, riwc +0x630): czech / hungarian swap y and z, polish takes alt
int keyLocalChar(int c, bool alt, int language) {
    return language == 2 || language == 6 ? qwertzChar(c) : polishChar(c, alt);
}

int keyChar(int code, bool shift, bool alt, int language) {
    static const char top[] = "QWERTYUIOP";
    static const char mid[] = "ASDFGHJKL";
    static const char low[] = "ZXCVBNM";
    int c = -1;
    bool letter = true;
    if (code >= 0x10 && code <= 0x19) c = top[code - 0x10];
    else if (code >= 0x1e && code <= 0x26) c = mid[code - 0x1e];
    else if (code >= 0x2c && code <= 0x32) c = low[code - 0x2c];
    else {
        letter = false;
        switch (code) {
        case 0x02: case 0x4f: c = '1'; break;
        case 0x03: case 0x50: c = '2'; break;
        case 0x04: case 0x51: c = '3'; break;
        case 0x05: case 0x4b: c = '4'; break;
        case 0x06: case 0x4c: c = '5'; break;
        case 0x07: case 0x4d: c = '6'; break;
        case 0x08: case 0x47: c = '7'; break;
        case 0x09: case 0x48: c = '8'; break;
        case 0x0a: case 0x49: c = '9'; break;
        case 0x0b: case 0x52: c = '0'; break;
        case 0x0c: case 0x4a: c = '-'; break;
        case 0x0d: c = '='; break;
        case 0x4e: c = '+'; break;
        // the listing's second compare (0x100d520a, W 0x100d528a) below 3: no scan code is this
        case (int)0x8100044eu: c = '+'; break;
        case 0x1a: c = '('; break;
        case 0x1b: c = ')'; break;
        case 0x33: c = ','; break;
        case 0x34: c = '.'; break;
        case 0x35: c = '/'; break;
        case 0x39: c = ' '; break;
        default: break;
        }
    }
    if (c != -1) {
        // letters are upper case only with shift; caps lock is read and ignored
        if (letter && !shift) c += 0x20;
        c = keyLocalChar(c, alt, language);
    }
    if (shift) {
        switch (c) {
        case ',': return '<';
        case '.': return '>';
        case '/': return '?';
        case '1': return '!';
        default: break;
        }
    }
    return c;
}

bool keyCharAccepted(int c, int language) {
    if (language != 2 && language != 6) return true;
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

uint32_t Input::clockNow() const { return clock_.now(); }

bool Input::anyKeyDown() const {
    for (bool k : keys_)
        if (k) return true;
    return false;
}

// the cursor moves (GetCursorPos sees it at once) and the device buffer gets a move record.
// records in a row are one: CDXMouse::tick reads the cursor, not the record, for each of them
void Input::mouseMoved(int x, int y) {
    HostCall hc(*this, {HostEvent::Move, x, y});
    if (hc.blocked) return;
    if (engine::game().wndProcRiu) {
        // riu: the cursor moves and the window gets one WM_MOUSEMOVE waiting at most, at the cursor's latest place
        if (clipOn) {
            x = std::clamp(x, clip.x0, std::max(clip.x0, clip.x1 - 1));
            y = std::clamp(y, clip.y0, std::max(clip.y0, clip.y1 - 1));
        }
        mx_ = x;
        my_ = y;
        for (auto& m : winMsgs_)
            if (m.type == 0x200) {
                m.x = x;
                m.y = y;
                return;
            }
        winMsgs_.push_back({0x200, x, y});
        return;
    }
    if (engine::game().mouseDirect) {
        // ric: the device counts the motion (lX, lY, the clip aside), the cursor moves, and the window gets a
        // WM_MOUSEMOVE, one waiting at most (the system merges them)
        relX_ += x - mx_;
        relY_ += y - my_;
        if (clipOn) {
            x = std::clamp(x, clip.x0, std::max(clip.x0, clip.x1 - 1));
            y = std::clamp(y, clip.y0, std::max(clip.y0, clip.y1 - 1));
        }
        mx_ = x;
        my_ = y;
        bool waiting = false;
        for (auto& m : winMsgs_)
            if (m.type == 0x200) waiting = true;
        if (!waiting) winMsgs_.push_back({0x200, x, y});
        return;
    }
    if (engine::game().mouseMoveEachRecord) {
        // riwc: DirectInput buffers a record per axis that moved, X (DIMOFS_X 0) before Y (DIMOFS_Y 4) as the
        // data format 0x1011945c lists them (objects at 0x100ecca0), and tick 0x1001d5e0 queues an entry for
        // each: a diagonal move is two records, a straight one one, no move none. records are not merged
        const bool dx = x != mx_, dy = y != my_;
        if (clipOn) {
            x = std::clamp(x, clip.x0, std::max(clip.x0, clip.x1 - 1));
            y = std::clamp(y, clip.y0, std::max(clip.y0, clip.y1 - 1));
        }
        mx_ = x;
        my_ = y;
        if (dx) mouseRecords_.push_back(0);
        if (dy) mouseRecords_.push_back(0);
        return;
    }
    if (clipOn) {
        x = std::clamp(x, clip.x0, std::max(clip.x0, clip.x1 - 1));
        y = std::clamp(y, clip.y0, std::max(clip.y0, clip.y1 - 1));
    }
    mx_ = x;
    my_ = y;
    if (mouseRecords_.empty() || mouseRecords_.back() != 0) mouseRecords_.push_back(0);
}

void Input::touchButton(int button, bool down) {
    if (button < 0 || button > 2) return;
    HostCall hc(*this, {HostEvent::Touch, button, down ? 1 : 0});
    if (hc.blocked) return;
    if (!engine::game().mouseDirect) {
        mouseButton(button, down);
        return;
    }
    if (down) {
        touchUpWaits_[button] = false;
        touchDown_[button] = true;
        mouseButton(button, true);
    } else if (touchDown_[button]) {
        touchUpWaits_[button] = true;
    } else {
        mouseButton(button, false);
    }
}

void Input::mouseButton(int button, bool down) {
    if (button < 0 || button > 2) return;
    HostCall hc(*this, {HostEvent::Button, button, down ? 1 : 0});
    if (hc.blocked) return;
    buttons_[button] = down;
    if (engine::game().mouseDirect || engine::game().wndProcRiu) {
        // ric: GetDeviceState sees the state at the next poll; the window gets the button's message
        static const int msg[3] = {0x201, 0x204, 0x207};
        winMsgs_.push_back({msg[button] + (down ? 0 : 1), mx_, my_});
        return;
    }
    // DIMOFS_BUTTON0 -> 2/3, BUTTON1 (right) -> 6/7, BUTTON2 (middle) -> 4/5
    static const int downType[3] = {2, 6, 4};
    mouseRecords_.push_back(downType[button] + (down ? 0 : 1));
}

// CDXMouse::tick 0x100d42b0 (W 0x100d4330, the same), the buffer since the last pass in order.
// an X or Y record (DIMOFS_X 0 / DIMOFS_Y 4): GetCursorPos + ScreenToClient, the cursor now;
// updateSignal 0x100d4250 moves the queued move entry there, and only when none is queued a new
// one {1, pt} is added and +0x10 / +0x14 = pt. a button record (0xc / 0xd / 0xe) queues its entry
// at +0x10 / +0x14: the cursor of the first move record of this pass when one came before it,
// else of the last pass that queued a move (0, 0 from the ctor 0x100d49d0 before any). the
// queue is emptied by flushSignals, so a move after a press in the same pass moves the entry
// queued before the press and leaves +0x10 alone; a press with moves before and after it takes
// where the cursor is at the tick, not where it was pressed
void Input::tick() {
    polls++;
    // riwc's CWindow::Tick 0x100e9ae0 ticks the keyboard (0x10035fb0) before the mouse
    if (game().keyboardTick) game().keyboardTick(*this, clock_.now());
    for (int r : mouseRecords_) {
        if (r == 0) moveTold_ = true;
        if (r == 0 && engine::game().mouseMoveEachRecord) {
            // riwc 0x1001d5e0 (listing 0x1001d8ae..0x1001d973): no updateSignal, every X or Y record
            // reads the cursor, sets +0xc / +0x10 and queues a new {1, pt}
            dxX_ = mx_;
            dxY_ = my_;
            mouseQueue_.push_back({1, mx_, my_});
            continue;
        }
        if (r == 0) {
            bool queued = false;
            for (auto& s : mouseQueue_)
                if (s.type == 1) {
                    s.x = mx_;
                    s.y = my_;
                    queued = true;
                    break;
                }
            if (!queued) {
                dxX_ = mx_;
                dxY_ = my_;
                mouseQueue_.push_back({1, mx_, my_});
            }
        } else {
            mouseQueue_.push_back({r, dxX_, dxY_});
        }
    }
    mouseRecords_.clear();
}

void Input::clipCursor(const gfx::Rect* r) {
    clipOn = r != nullptr;
    if (!r) return;
    clip = *r;
    // the cursor is pulled inside right away
    int x = std::clamp(mx_, clip.x0, std::max(clip.x0, clip.x1 - 1));
    int y = std::clamp(my_, clip.y0, std::max(clip.y0, clip.y1 - 1));
    if (x != mx_ || y != my_) mouseMoved(x, y);
}

void Input::pointerArrived() {
    HostCall hc(*this, {HostEvent::Arrive, 0, 0});
    if (hc.blocked) return;
    if (engine::game().mouseDirect) {
        arrived_ = true;
        return;
    }
    // one record: riwc queues an entry for it, rikn / rikwa merge it with a move already buffered
    if (engine::game().mouseMoveEachRecord || mouseRecords_.empty() || mouseRecords_.back() != 0) mouseRecords_.push_back(0);
}

void Input::setCursorPos(int x, int y) {
    // SetCursorPos keeps to ClipCursor's rect
    if (clipOn) {
        x = std::clamp(x, clip.x0, std::max(clip.x0, clip.x1 - 1));
        y = std::clamp(y, clip.y0, std::max(clip.y0, clip.y1 - 1));
    }
    warped_ = true;
    warpX_ = x;
    warpY_ = y;
    // ric: the exe's poll (Czarodzieje.exe 0x4072c0) takes the point from GetCursorPos, which is there at once; the
    // device did not move (no lX, lY)
    if (engine::game().mouseDirect) {
        mx_ = x;
        my_ = y;
    }
    if (warpCursor && !hostWarpOff) warpCursor(x, y);
    // riu, risp: the system posts a WM_MOUSEMOVE at the new point for every SetCursorPos, the same point again
    // included (wine 10 does, as windows; checked with a test program under wineslot.sh), and their window
    // procedure takes it: so do they here, in both modes
    if (engine::game().wndProcRiu) {
        mouseMoved(x, y);
        return;
    }
    // an intended exception: SetCursorPos makes no device motion, so the dlls'
    // polls (CDXMouse::tick's records, Czarodzieje.exe 0x4072c0's lX + lY) tell no move and a cursor the scripts
    // draw from MOUSE ONMOVE stays where it was until the hand moves. the guard tells one move at the warp's point at
    // the next poll, unless a move was told in this pass already (the warp came of it: magic's ONMOVE recentres
    // each time). BLOOMOO_STRICT=1, or BLOOMOO_NOWARPMOVE=1 for this guard alone (the compares with the original,
    // tools/winetrace/scenediff.sh): the dll's way
    if (warpMoves() && !moveTold_) {
        if (engine::game().mouseDirect) arrived_ = true;
        else mouseMoved(x, y);
    }
}

bool Input::warpMoves() {
    static const bool noWarpMove = std::getenv("BLOOMOO_NOWARPMOVE") != nullptr;
    return objects::guardsOn() && !noWarpMove;
}

void Input::leaveRecentred(int x, int y) {
    HostCall hc(*this, {HostEvent::Recentre, x, y});
    if (hc.blocked) return;
    if (!warpMoves()) return;
    // a move this pass or not, the game hears the pointer where its cursor already is
    moveTold_ = false;
    setCursorPos(x, y);
}

void Input::setClipRect(const gfx::Rect& r) {
    mouseClip = r;
    clipCursor(&r);
}

void Input::mouseReset(bool clear) {
    if (clear) mouseClip = {};
    clipCursor(nullptr);
}

void Input::mouseRestore() {
    if (mouseClip.x1 - mouseClip.x0 == 0 || mouseClip.y1 - mouseClip.y0 == 0) clipCursor(nullptr);
    else clipCursor(&mouseClip);
}

// WM_ACTIVATEAPP: the dll's CWindow::OnActivateApp, then what the exe's window procedure does after it. riwc's
// 0x100ea390 (rikn's 0x10101b20 the same on +0xc4): same state nothing; on: the screen's onFocusOn (+0x70 vt 0x11c),
// CMC_Mouse::restore, ResumeThread(+0x30); off: SuspendThread(+0x30), the screen's onFocusOff (vt 0x120),
// CMC_Mouse::reset(false). the screen's part and the flag are the engine's (activateScreen, Engine::activateApp),
// before the mouse's. the thread +0x30 (riwc 0x100e8f30, CreateThread in the ctor 0x100e91f0): Sleep(100), and only
// while +0xac is 1 the keyboard tick 0x10035fb0, the mouse tick 0x1001d5e0 and the joystick's vt 0xa4 inside the
// critical section +0x34; it tests the byte itself, so suspended or not it polls nothing while the window is
// inactive, and the port polls in the pass (CWindow::Tick, which runs nothing then: tickOnlyWhenActive). the
// suspension itself is not modelled
int Input::onActivateApp(bool active) {
    HostCall hc(*this, {HostEvent::Focus, active ? 1 : 0, 0});
    if (hc.blocked) return 0;
    // riu 0x100a45d0 (risp 0x10062a90 on +0x130): the flag (the one Tick and the window procedure test),
    // SetCapture on, ReleaseCapture off; no screen call, no CMC_Mouse restore / reset, no same state test. their
    // window procedures (riu 0x100a23d0, risp 0x10060b50: 0x1c -> vt 0x30 (OnActivateApp), DefWindowProcA) do
    // nothing after it
    if (game().wndProcRiu) {
        appActive = active;
        windowActive = active;
        if (activateScreen) activateScreen(active);
        return 0;
    }
    if (activateScreen) activateScreen(active);
    // ric 0x100e1600: +0x98 written and the mouse restored or reset whatever the state was
    if (appActive != active || game().activateAppAlways) {
        appActive = active;
        if (active) mouseRestore();
        else mouseReset(false);
    }
    // the exe's window procedure after the call (ric 0x406acf, riwc 0x402455)
    if (activated) activated(active);
    return 0;
}

// FUN_00406fa0 case 0x203: `if (window[0xc4] == 1) OnLButtonDblClk(LOWORD, HIWORD, wParam)`
void Input::postLButtonDblClk(int x, int y) {
    HostCall hc(*this, {HostEvent::DblClk, x, y});
    if (hc.blocked) return;
    // ric's window procedure 0x406a00 tests +0x98 when it handles the message (riu's 0x100a23d0 +0xec)
    if (game().windowDomodal || game().wndProcRiu) {
        winMsgs_.push_back({0x203, x, y});
        return;
    }
    if (appActive) dblClks_.push_back({x, y});
}

void Input::keyRepeat(int code) {
    if (!game().windowDomodal || code <= 0 || code >= 256 || !keys_[code]) return;
    HostCall hc(*this, {HostEvent::Repeat, code, 0});
    if (hc.blocked) return;
    winMsgs_.push_back({keyMessageType(code, true), code, 0});
}

// the system's choice: WM_SYSKEYDOWN / WM_SYSKEYUP (0x104 / 0x105) for F10, the alt keys and any key while alt is
// down, else WM_KEYDOWN / WM_KEYUP (0x100 / 0x101). the window procedure 0x406a00 ticks the keyboard on the latter only
int Input::keyMessageType(int code, bool down) const {
    const bool sys = code == 0x44 || code == 0x38 || code == 0xb8 || keys_[0x38] || keys_[0xb8];
    return (sys ? 0x104 : 0x100) + (down ? 0 : 1);
}

// TranslateMessage's test, a key that gives a character on a us layout (the system's ToAscii): the typing keys of
// the main block (digits, letters, punctuation, space), escape, backspace, tab, enter, the keypad's operators and
// enter, its digits and point with num lock on; with ctrl down the letters still give their control codes, the rest
// none
bool Input::keyTranslates(int code) const {
    const bool ctrl = keys_[0x1d] || keys_[0x9d];
    const bool letter = (code >= 0x10 && code <= 0x19) || (code >= 0x1e && code <= 0x26) || (code >= 0x2c && code <= 0x32);
    if (ctrl) return letter;
    if (letter) return true;
    if (code >= 0x01 && code <= 0x0f) return true;
    if ((code >= 0x1a && code <= 0x1c) || (code >= 0x27 && code <= 0x29) || code == 0x2b || (code >= 0x33 && code <= 0x35))
        return true;
    if (code == 0x37 || code == 0x39 || code == 0x4a || code == 0x4e || code == 0x9c || code == 0xb5) return true;
    if ((code >= 0x47 && code <= 0x49) || (code >= 0x4b && code <= 0x4d) || (code >= 0x4f && code <= 0x53)) return numLock;
    return false;
}

// Czarodzieje.exe 0x406bf0: TranslateMessage / DispatchMessageA of what GetMessageA gave. the window procedure
// 0x406a00: WM_KEYDOWN (0x100) and WM_KEYUP (0x101) call CKeyboard::tick 0x10030f70 on the window's keyboard,
// WM_LBUTTONDBLCLK (0x203) CWindow::OnLButtonDblClk at LOWORD, HIWORD of lParam when +0x98 is 1; the mouse's other
// messages go to DefWindowProcA. the WM_CHAR TranslateMessage adds for a key is not kept here (DefWindowProcA too)
bool Input::pumpMessage(const gfx::Canvas& c) {
    polls++;
    if (winMsgs_.empty()) return false;
    WinMsg m = winMsgs_.front();
    winMsgs_.pop_front();
    // TranslateMessage (Czarodzieje.exe 0x406bf0, before DispatchMessageA): a WM_KEYDOWN / WM_SYSKEYDOWN of a key that
    // gives a character posts WM_CHAR / WM_SYSCHAR. a posted message comes out of GetMessageA before the input ones, so
    // it is the next pass's message; the window procedure 0x406a00 has no case for it (DefWindowProcA)
    if ((m.type == 0x100 || m.type == 0x104) && keyTranslates(m.x)) winMsgs_.push_front({m.type + 2, m.x, 0});
    if (m.type == 0x100 || m.type == 0x101) {
        if (auto f = game().keyMessage) f(*this, clock_.now());
    } else if (m.type == 0x203) {
        if (windowActive) onLButtonDblClk(m.x, m.y);
    }
    return true;
}

// Czarodzieje.exe 0x4072c0 (listing 0x4072c0..0x4074c7): the window's +0x98 and the device (0x411030) first;
// GetDeviceState(0x14, DIMOUSESTATE), a failure: Acquire, and Acquire again while it answers DIERR_INPUTLOST, then
// nothing. GetCursorPos, ScreenToClient into 0x411020 / 0x411024. ADD ESI, ECX: lX + lY, not zero: OnMouseMove(pt, 0)
// (a move whose lX and lY cancel out is not told). then rgbButtons[0] (left), [1] (right), [2] (middle) against the
// exe's bytes: down and the byte 0: OnXButtonDown(pt, 0), the byte 1; up and the byte 1: OnXButtonUp, the byte 0. a
// middle press returns at once
void Input::pollMouseDirect(const gfx::Canvas& c) {
    polls++;
    if (!windowActive) return;
    const int rel = relX_ + relY_;
    relX_ = relY_ = 0;
    const bool arrived = arrived_;
    arrived_ = false;
    const int x = mx_, y = my_;
    if (rel != 0 || arrived) {
        moveTold_ = true;
        onMouseMove(c, x, y);
    }
    if (buttons_[0]) {
        if (!exeButtons_[0]) {
            onLButtonDown(c, x, y);
            exeButtons_[0] = 1;
        }
    } else if (exeButtons_[0] == 1) {
        onLButtonUp(c, x, y);
        exeButtons_[0] = 0;
    }
    if (buttons_[1]) {
        if (!exeButtons_[1]) {
            onRButtonDown(x, y);
            exeButtons_[1] = 1;
        }
    } else if (exeButtons_[1] == 1) {
        onButton(7, x, y);
        exeButtons_[1] = 0;
    }
    if (buttons_[2]) {
        if (!exeButtons_[2]) {
            onButton(4, x, y);
            exeButtons_[2] = 1;
        }
    } else if (exeButtons_[2] == 1) {
        onButton(5, x, y);
        exeButtons_[2] = 0;
    }
    // a finger's release that came before this poll (touchButton): given now, the next poll sees it
    for (int b = 0; b < 3; b++) {
        touchDown_[b] = false;
        if (touchUpWaits_[b]) {
            touchUpWaits_[b] = false;
            mouseButton(b, false);
        }
    }
}

// riu's window procedure 0x100a23d0 (no ghidra function; its instructions read one by one with rea, the two jump
// tables 0x100a2a58 / 0x100a2a6c and 0x100a2a7c with read_bytes). with the window (0x102b55d0) set:
//   WM_MOUSEMOVE: with +0xec set and the point inside CWindow::GetGlobalRect 0x100018a0 (+0x88 .. +0x94, ends
//   included: the ctor 0x100a2fe0's 0, 0, 800, 600), OnMouseMove 0x100a3dc0 at the point less the rect's corner;
//   WM_LBUTTONDOWN: with the global 0x102b55dc clear, 0x102b55dd set and +0xec set, OnLButtonDown 0x100a3e40, then
//   0x102b55dd = 0; WM_LBUTTONUP / WM_LBUTTONDBLCLK / WM_RBUTTONDOWN / WM_RBUTTONUP / WM_MBUTTONDOWN / WM_MBUTTONUP:
//   with 0x102b55dc clear and +0xec set, OnLButtonUp 0x100a3ee0 / OnLButtonDblClk 0x100a3f80 / OnRButtonDown
//   0x100a4100 / OnRButtonUp 0x100a4180 / OnMButtonDown 0x100a4000 / OnMButtonUp 0x100a4080, the point less the
//   rect's corner and no rect test. WM_RBUTTONDBLCLK, the keys and WM_CHAR have no case (DefWindowProcA). 0x102b55dc
//   is never set by the code read so far: taken as clear
bool Input::dispatchRiu(const gfx::Canvas& c) {
    polls++;
    if (winMsgs_.empty()) return false;
    WinMsg m = winMsgs_.front();
    winMsgs_.pop_front();
    if (messageTrace) messageTrace(m.type, m.x, m.y);
    // MOV ECX, [0x102b55d0] first: a null window goes to DefWindowProcA (rvecstatics.h: random_vector's write)
    if (rvec::windowPointer("the window procedure 0x100a23d0 (the window 0x102b55d0 random_vector wrote)") ==
        rvec::WindowPtr::Null)
        return true;
    if (!windowActive) return true;
    // every button message tests CWindow::s_bLock 0x102b55dc first (set only while CSound4::load runs, or by
    // random_vector's write)
    if (m.type >= 0x201 && m.type <= 0x209 && rvec::mouseLocked()) return true;
    const gfx::Rect r{0, 0, 800, 600};
    const int x = m.x - r.x0, y = m.y - r.y0;
    switch (m.type) {
    case 0x200:
        moveTold_ = true;
        if (m.x >= r.x0 && m.y >= r.y0 && m.x <= r.x1 && m.y <= r.y1) onMouseMove(c, x, y);
        break;
    case 0x201:
        if (!rvec::frameByte(riuFrameRan)) break;
        onLButtonDown(c, x, y);
        riuFrameRan = false;
        rvec::frameByteWritten(false);
        break;
    case 0x202: onLButtonUp(c, x, y); break;
    case 0x203: onLButtonDblClk(x, y); break;
    case 0x204: onRButtonDown(x, y); break;
    case 0x205: onButton(7, x, y); break;
    case 0x207: onButton(4, x, y); break;
    case 0x208: onButton(5, x, y); break;
    default: break;
    }
    return true;
}

// nemo.exe's loop 0x40814d dispatches what GetMessageA gave, then calls domodal: a double
// click reaches the listeners before the pass that flushes the DirectInput press
void Input::dispatchMessages() {
    polls++;
    auto q = std::move(dblClks_);
    dblClks_.clear();
    for (auto& [x, y] : q) onLButtonDblClk(x, y);
}

// CKeyboard::tick 0x10001438: a press is queued once per key until it is released, in the
// press list and in the character list
void Input::key(int code, bool down) {
    // (a key no code stands for, the mac's command key: nothing, and nothing recorded)
    if (code <= 0 || code >= 256) return;
    HostCall hc(*this, {HostEvent::Key, code, down ? 1 : 0});
    if (hc.blocked) return;
    // riu: the DirectInput state table only; the poll at the end of CWindow::Tick reads it (keyboardTickRic)
    if (game().wndProcRiu) {
        // riu: only the device's table; the poll at the end of the pass copies it (GetDeviceState, keyStatePolled)
        if (game().keyStatePolled) keysDevice_[code] = down;
        else keys_[code] = down;
        return;
    }
    // ric: the device's state table (GetDeviceState reads it whole) and the window's WM_KEYDOWN / WM_KEYUP
    if (game().windowDomodal) {
        if (keys_[code] == down) return;
        // the message type by the state before this change (alt itself is a system key either way)
        const int type = keyMessageType(code, down);
        keys_[code] = down;
        winMsgs_.push_back({type, code, 0});
        return;
    }
    // a game with its own keyboard (riwc): the change goes to the device buffer, its tick hook takes it. directinput
    // gives a record per change, none for a held key
    if (game().keyboardTick) {
        if (keys_[code] == down) return;
        keys_[code] = down;
        keyRecords.push_back({code, down});
        return;
    }
    if (down) {
        if (keys_[code]) return;
        keys_[code] = true;
        keyDowns_.push_back(code);
        keyChars_.push_back(code);
    } else {
        if (!keys_[code]) return;
        keys_[code] = false;
        keyUps_.push_back(code);
        // removeKey, only with auto repeat (CKeyboard+0x18): without it a press released
        // before the next flush still fires its key down
        if (autoRepeat) {
            keyDowns_.erase(std::remove(keyDowns_.begin(), keyDowns_.end(), code), keyDowns_.end());
            keyChars_.erase(std::remove(keyChars_.begin(), keyChars_.end(), code), keyChars_.end());
        }
    }
}

void Input::removeHotSpot(HotSpot* h) { hotspots_.erase(std::remove(hotspots_.begin(), hotspots_.end(), h), hotspots_.end()); }

void Input::addMouseListener(MouseListener* l, int priority) {
    // risp's registerMouseListener 0x10063880: CXArray add (vt 0x28) at the end, no scan, no priority
    if (game().mouseRisp) {
        mouseListeners_.push_back({l, priority});
        return;
    }
    // riwc 0x100eabb0: no scan, a listener registered again is a second entry
    if (!game().mouseListenerDuplicates)
        for (auto& e : mouseListeners_)
            if (e.l == l) return;
    // CSortedVector::add 0x10001eb0: before the first one with a higher priority
    auto it = mouseListeners_.begin();
    while (it != mouseListeners_.end() && it->priority <= priority) ++it;
    mouseListeners_.insert(it, {l, priority});
}

// removeMouseListener 0x100055dd
void Input::removeMouseListener(MouseListener* l) {
    // the first match only (N 0x10102460, riwc 0x100eac20): with duplicates the others stay
    if (game().mouseListenerDuplicates) {
        for (auto it = mouseListeners_.begin(); it != mouseListeners_.end(); ++it)
            if (it->l == l) {
                mouseListeners_.erase(it);
                return;
            }
        return;
    }
    mouseListeners_.erase(std::remove_if(mouseListeners_.begin(), mouseListeners_.end(),
                                         [l](const ListenerEntry& e) { return e.l == l; }),
                          mouseListeners_.end());
}

void Input::setMouseCaption(MouseListener* l) {
    if (mouseListeners_.empty()) return;
    MouseListener* top = mouseListeners_.back().l;
    if (top == l) return;
    top->onLooseFocus();
    removeMouseListener(l);
    l->onLooseFocus();
    addMouseListener(l, 1000000);
}

void Input::removeKeyListener(KeyListener* l) {
    keyListeners_.erase(std::remove(keyListeners_.begin(), keyListeners_.end(), l), keyListeners_.end());
}

void Input::addPoller(Poller* p) {
    if (std::find(pollers_.begin(), pollers_.end(), p) == pollers_.end()) pollers_.push_back(p);
}

void Input::removePoller(Poller* p) { pollers_.erase(std::remove(pollers_.begin(), pollers_.end(), p), pollers_.end()); }

void Input::forget(const gfx::Drawable* d) {
    for (HotSpot* h : hotspots_) h->forget(d);
    if (unit_.dragged == d) unit_.cancel();
}

// ---- the default unit -------------------------------------------------------

void Input::unitInitialize() {
    unit_.active = true;
    addMouseListener(&unit_, 100000);
}

void Input::unitDone() {
    // +0x34 only: the target and the graphics object (+0x4c, +0x50) stay
    unit_.dragging = false;
    unit_.active = false;
    unit_.updated = false;
    removeMouseListener(&unit_);
}

bool Unit::startDragging(gfx::Canvas& c, gfx::Drawable* g, int x, int y, DragTarget* t) {
    dragging = true;
    target = t;
    dragged = g;
    canvas = &c;
    // lifted to 10000 for the drag, put back at the end
    savedPriority = c.priority(g);
    c.setPriority(g, 10000);
    lastX = x;
    lastY = y;
    t->onStartDragging(x, y);
    return true;
}

// onDragging 0x10002dd3 through onMouseMove 0x1000345e: true while dragging, so the listeners
// below the unit do not hear the move
bool Unit::onMouseMove(int x, int y) {
    if (!dragging) return false;
    if (dragged) {
        DragTarget* t = target;
        if (t) t->moveDragged(dragged, x - lastX, y - lastY);
        lastX = x;
        lastY = y;
        if (t) t->onDragging(x, y);
    }
    // riwc 0x100e7760, ric 0x100defd0, riu 0x1009f490, risp 0x1005ea50: after onDragging, CMouseListener::onClick
    // (XOR AL,AL): false, so the listeners below the unit hear the move too (these are the mouseListenersUngated rows)
    if (engine::game().mouseListenersUngated) return false;
    return dragging;
}

// onClick 0x10006230 (left button only) ends a drag in the click mode
bool Unit::onClick(int button, int x, int y) {
    if (button == 0 && dragging && endOnClick) endDragging(x, y);
    return false;
}

// onRelease 0x10006820
bool Unit::onRelease(int button, int x, int y) {
    if (button == 0 && dragging && !endOnClick) endDragging(x, y);
    return false;
}

void Unit::endDragging(int x, int y) {
    if (!dragging) return;
    // riu 0x1009f680: the target first, the priority after (game.h unitEndDragPriorityAfter)
    if (game().unitEndDragPriorityAfter) {
        if (DragTarget* t = target) {
            t->dragEnable(true);
            t->onEndDragging(x, y);
        }
        dragging = false;
        if (canvas && dragged) canvas->setPriority(dragged, savedPriority);
        dragged = nullptr;
        target = nullptr;
        return;
    }
    if (canvas && dragged) canvas->setPriority(dragged, savedPriority);
    DragTarget* t = target;
    dragging = false;
    dragged = nullptr;
    target = nullptr;
    if (t) {
        t->dragEnable(true);
        t->onEndDragging(x, y);
    }
}

void Unit::cancel() {
    dragging = false;
    dragged = nullptr;
    target = nullptr;
}

HotSpot* Input::findAt(const gfx::Canvas& c, int x, int y) const {
    HotSpot* best = nullptr;
    int bestPrio = -1;
    for (HotSpot* h : hotspots_) {
        if (!h->testHit(x, y) || (h->unitBound && !unit_.active) || !h->enabled) continue;
        int p = h->priority(c);
        // riu's findAt 0x100281f0 walks a copy (vt 0x10) and keeps the last of the top priority (local_8 <= it, from
        // 0); PIKLIB71 has no CHotSpot min / max priority
        if (game().hotspotTopLast) {
            if (bestPrio <= p && p >= 0) {
                bestPrio = p;
                best = h;
            }
            continue;
        }
        if (p < minPriority || p > maxPriority) continue;
        if (bestPrio < p) {
            bestPrio = p;
            best = h;
        }
    }
    return best;
}

// CHotSpot::OnMouseMove 0x10004598 and CWindow::OnMouseMove 0x10006f37
int Input::onMouseMove(const gfx::Canvas& c, int x, int y) {
    if (!mouseEnabled && !game().mouseRisp) return 0;
    int r = 0;
    auto snap = hotspots_;
    for (HotSpot* h : snap) {
        if (std::find(hotspots_.begin(), hotspots_.end(), h) == hotspots_.end()) continue;
        if (!h->enabled || !h->focused) continue;
        int p = h->priority(c);
        // riu's OnMouseMove 0x100277e0 has no min / max priority test (no CHotSpot::minPriority / maxPriority)
        if ((!game().hotspotNoPriorityWindow && (p < minPriority || p > maxPriority)) || h->testHit(x, y)) continue;
        if (h->cursorEnabled) endActiveCursor();
        h->focused = false;
        r = h->onFocusOff(x, y);
        if (r > 0) break;
    }
    // without a hotspot under the point the last focus off result stands
    HotSpot* h = findAt(c, x, y);
    if (h && h->testHit(x, y) && (!h->unitBound || unit_.active) && h->cursorEnabled) beginActiveCursor();
    if (h && h->testHit(x, y) && h->enabled) {
        if (h->focused) {
            r = h->onMouseMove(x, y);
        } else {
            h->focused = true;
            h->onMouseMove(x, y);
            r = h->onFocusOn(x, y);
        }
    }
    // riwc's CWindow::OnMouseMove 0x100e9c70 (listing 0x100e9c93..0x100e9cd5): every listener from the last until
    // one takes it, whatever the hotspots gave, and the hotspot result is returned. no window drag either.
    // reached in riwc: CWindow::domodal 0x100e9ba0 -> Tick 0x100e9ae0 -> CDXMouse::flushSignals 0x1001d9f0
    if (engine::game().mouseListenersUngated) {
        auto ls = mouseListeners_;
        for (auto it = ls.rbegin(); it != ls.rend(); ++it)
            if (it->l->onMouseMove(x, y)) break;
        return r;
    }
    if (r == 0) {
        auto ls = mouseListeners_;
        for (auto it = ls.rbegin(); it != ls.rend(); ++it)
            if (it->l->onMouseMove(x, y)) return 1;
    }
    return r;
}

bool Input::clickTakenBy(const gfx::Canvas& c, int x, int y, const MouseListener* l) const {
    if (!mouseEnabled && !game().mouseRisp) return false;
    if (HotSpot* h = findAt(c, x, y); h && h->enabled && h->testHit(x, y)) return false;
    for (auto it = mouseListeners_.rbegin(); it != mouseListeners_.rend(); ++it) {
        if (it->l == l) return l->takesClickAt(x, y);
        if (it->l->takesClickAt(x, y)) return false;
    }
    return false;
}

// CHotSpot::OnLButtonDown 0x10005d3f and CWindow::OnLButtonDown 0x10001d98
int Input::onLButtonDown(const gfx::Canvas& c, int x, int y) {
    if (!mouseEnabled && !game().mouseRisp) return 0;
    int r = 0;
    if (HotSpot* h = findAt(c, x, y); h && h->enabled && h->testHit(x, y)) {
        // ric 0x1002e670: EndActiveCursor first for a hotspot with the active cursor (+0x31)
        if (game().hotspotDownEndsCursor && h->cursorEnabled) endActiveCursor();
        h->focused = true;
        r = h->onLButtonDown(x, y);
    }
    // riwc's CWindow::OnLButtonDown 0x100e9ce0: the listeners whatever the hotspots gave, the hotspot result
    // returned (reached as OnMouseMove above)
    // risp's 0x10062400: every listener from the last, vt 8 and then vt 4 (button 0), no answer read
    if (engine::game().mouseRisp) {
        auto ls = mouseListeners_;
        for (auto it = ls.rbegin(); it != ls.rend(); ++it) it->l->onClick(0, x, y);
        return r;
    }
    if (engine::game().mouseListenersUngated) {
        auto ls = mouseListeners_;
        for (auto it = ls.rbegin(); it != ls.rend(); ++it)
            if (it->l->onClick(0, x, y)) break;
        return r;
    }
    if (r == 0) {
        auto ls = mouseListeners_;
        for (auto it = ls.rbegin(); it != ls.rend(); ++it) {
            if (it->l->onClick(0, x, y)) return 0;
        }
    }
    return r;
}

// CHotSpot::OnLButtonUp 0x1000425f and CWindow::OnLButtonUp 0x10003ada: listeners always hear it
int Input::onLButtonUp(const gfx::Canvas& c, int x, int y) {
    if (!mouseEnabled && !game().mouseRisp) return 0;
    int r = 0;
    if (HotSpot* h = findAt(c, x, y); h && h->enabled && h->testHit(x, y)) {
        h->focused = false;
        r = h->onLButtonUp(x, y);
    }
    auto ls = mouseListeners_;
    // risp's 0x10062490: every listener, vt 0x10 and then vt 0xc (button 0), no answer read
    for (auto it = ls.rbegin(); it != ls.rend(); ++it)
        if (it->l->onRelease(0, x, y) && !game().mouseRisp) return r;
    return r;
}

// middle down / up (CWindow::OnMButtonDown 0x100020b8 / OnMButtonUp 0x10005a9c) and right up
// (OnRButtonUp 0x100077ac) only reach the listeners; right down goes past the hotspots first
void Input::onButton(int type, int x, int y) {
    if (type == 6) {
        onRButtonDown(x, y);
        return;
    }
    if (!mouseEnabled && !game().mouseRisp) return;
    int button = type == 7 ? 2 : 1;
    bool down = type == 4;
    auto ls = mouseListeners_;
    for (auto it = ls.rbegin(); it != ls.rend(); ++it) {
        bool stop = down ? it->l->onClick(button, x, y) : it->l->onRelease(button, x, y);
        // risp's OnMButtonDown 0x10062590 / OnMButtonUp 0x10062600 / OnRButtonUp 0x100626e0: no answer read
        if (stop && !game().mouseRisp) return;
    }
}

// CHotSpot::OnRButtonDown 0x10004147: every enabled hotspot under the point in list order,
// no priority, until one returns more than 0. then the listeners, whatever it gave
int Input::onRButtonDown(int x, int y) {
    if (!mouseEnabled && !game().mouseRisp) return 0;
    int r = 0;
    auto snap = hotspots_;
    for (HotSpot* h : snap) {
        if (std::find(hotspots_.begin(), hotspots_.end(), h) == hotspots_.end()) continue;
        if (!h->enabled || !h->testHit(x, y)) continue;
        if (h->cursorEnabled) endActiveCursor();
        h->focused = true;
        r = h->onRButtonDown(x, y);
        if (r > 0) break;
    }
    auto ls = mouseListeners_;
    for (auto it = ls.rbegin(); it != ls.rend(); ++it)
        // risp's OnRButtonDown 0x10062670: no answer read
        if (it->l->onClick(2, x, y) && !game().mouseRisp) break;
    return r;
}

// the hotspots ignore it (OnMouseEvent 0x41), the listeners hear onDblClick
int Input::onLButtonDblClk(int x, int y) {
    if (!mouseEnabled && !game().mouseRisp) return 0;
    auto ls = mouseListeners_;
    for (auto it = ls.rbegin(); it != ls.rend(); ++it)
        // risp's OnLButtonDblClk 0x10062520: vt 0x14 of every listener, no answer read
        if (it->l->onDblClick(x, y) && !game().mouseRisp) break;
    return 0;
}

// CWindow::OnKeyDown 0x10001564: every key listener, in order
void Input::onKeyDown(int code) {
    auto ls = keyListeners_;
    for (KeyListener* l : ls) l->onKeyDown(code);
}

void Input::onKeyUp(int code) {
    auto ls = keyListeners_;
    for (KeyListener* l : ls) l->onKeyUp(code);
}

void Input::onChar(unsigned char c) {
    auto ls = keyListeners_;
    for (KeyListener* l : ls) l->onChar(c);
}

// CWindow::Tick 0x101010d0 (W 0x10101960) flushes the pollers in the order addIPoller got them:
// CWindow's init 0x101026c0 (W 0x10102f40) makes the CKeyboard (0x10102911) before the CDXMouse
// (0x1010294b), so CKeyboard::flushSignals 0x100d6060 (at most every 10 ms; with auto repeat a
// held key fires again on every flush) comes before CDXMouse::flushSignals 0x100d46c0, then the
// joysticks, made later
void Input::flush(const gfx::Canvas& c) {
    // what came after this pass's tick (nothing in a run: the events are taken between passes)
    // goes in now, as a tick of its own would have queued it
    tick();
    uint32_t now = clock_.now();
    if (game().keyboardFlush) {
        game().keyboardFlush(*this);
    } else if (now - lastKeyFlush_ >= 10) {
        auto downs = keyDowns_;
        for (int k : downs) onKeyDown(k);
        if (!autoRepeat) keyDowns_.clear();
        auto ups = std::move(keyUps_);
        keyUps_.clear();
        for (int k : ups) onKeyUp(k);
        // then the characters of the presses through the local table and its filter (GetKeyState
        // for shift and alt at this point)
        auto chars = keyChars_;
        bool shift = keys_[0x2a] || keys_[0x36], alt = keys_[0x38] || keys_[0xb8];
        for (int k : chars) {
            int ch = keyChar(k, shift, alt, language);
            if (ch != -1 && keyCharAccepted(ch, language)) onChar((unsigned char)ch);
        }
        if (!autoRepeat) keyChars_.clear();
        lastKeyFlush_ = clock_.now();
    }
    auto q = std::move(mouseQueue_);
    mouseQueue_.clear();
    for (auto& s : q) {
        switch (s.type) {
        case 1: onMouseMove(c, s.x, s.y); break;
        case 2: onLButtonDown(c, s.x, s.y); break;
        case 3: onLButtonUp(c, s.x, s.y); break;
        default: onButton(s.type, s.x, s.y); break;
        }
    }
    // the joystick pollers come after the mouse and keyboard ones; their device is read
    // here too rather than at the top of the frame (same frame, before any script runs)
    // CWindow::Tick 0x10101960 (RiKWA) only ticks them while the app is active, the flush is not gated.
    // RiKN's Tick 0x101010d0 ticks them only without the poller thread (+0x30 null); nemo.exe's last
    // CWindow ctor argument (byte 0x419ae4, 0 and never written) makes the ctor 0x101026c0 start it, and
    // the thread 0x101009c0 ticks each poller's vt 0 every 16 ms while +0xc4 is 1: the same gate here
    if (!game().pollersOnlyWhenActive || windowActive)
        for (size_t i = 0; i < pollers_.size(); i++) pollers_[i]->tick();
    for (size_t i = 0; i < pollers_.size(); i++) pollers_[i]->flushSignals(true);
}

}
