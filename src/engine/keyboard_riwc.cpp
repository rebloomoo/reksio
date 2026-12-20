// riwc's CKeyboard tick, flushSignals and getChar (RiWC-Patched/BlooMooDLL.dll, decompile read with rea ghidra), on a
// model of the object (KeyboardRiwc, game_riwc.h). all three reached in riwc: Wehikul.exe's WinMain 0x402540 loop calls
// CWindow::domodal 0x100e9ba0, which runs CWindow::Tick 0x100e9ae0 each pass, and Tick calls the keyboard's tick and
// flushSignals (getChar from flushSignals). the port's riwc input does not run through this model yet. rikn's keyboard
// is Input (input.cpp): no auto repeat in its tick, a 10 ms gate and the held lists in its flush
#include "engine/game_riwc.h"
#include "engine/input.h"
#include "objects/behaviour.h"

namespace bloomoo::engine {

// CKeyboard::getChar 0x10036440: GetKeyState of caps lock (read, not used), shift and alt. the digits (row and keypad)
// and space go to the local table (+0x630, vtable 0) as they are; the 26 letters upper case, + 0x20 without shift,
// then the local table; any other scan code -1. a 0xff from the table is -1 too (the byte compared with 0xff). rikn's
// has '-', '=', '+', '(', ')', ',', '.', '/' as well and turns , . / 1 into < > ? ! with shift
// the local tables (vtables 0x101150b0 czech, 0x101150b8 hungarian, 0x101150c0 polish: 0x10037460, 0x10037500, 0x10037350
// and the filters 0x100374d0, 0x100366c0) are rikn's (N 0x100d5e10, 0x100d5ed0, 0x100d5cc0): keyLocalChar, keyCharAccepted
int keyCharRiwc(int code, bool shift, bool alt, int language) {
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
        case 0x39: c = ' '; break;
        default: return -1;
        }
    }
    if (letter && !shift) c += 0x20;
    c = keyLocalChar(c, alt, language) & 0xff;
    return c == 0xff ? -1 : c;
}

// CKeyboard::tick 0x10035fb0: GetDeviceData of up to 0x400 records, then GetTickCount. a record without bit 0x80:
// the state byte 0; a key with a press time: the repeat byte and the time cleared, the code to the up list. with bit
// 0x80: the state byte 0x80; no press time yet: the code to the press list and the character list, the time now;
// held and auto repeat (+0x14) on: not repeating yet and more than 199 ms since: both lists, repeating, the time now;
// repeating and more than 9 ms since: both lists, the time now. rikn's tick has no repeat, and on a release with auto
// repeat removes the code from the press and character lists (removeKey). a failed read: Acquire until it stops
// answering DIERR_INPUTLOST (records null here)
void KeyboardRiwc::tick(const std::vector<Record>* records, uint32_t now) {
    if (!records) return;
    for (const Record& r : *records) {
        const uint32_t k = r.ofs;
        if (k >= 0x100) {
            // the state, time and repeat tables have 0x100 entries: a code past them writes over the next ones
            if (objects::strictMode()) objects::strictCrash("CKeyboard::tick 0x10035fb0 (a scan code past 0xff)");
            continue;
        }
        if ((r.data & 0x80) == 0) {
            state[k] = 0;
            if (pressedAt[k] != 0) {
                repeating[k] = 0;
                pressedAt[k] = 0;
                ups.push_back((int)k);
            }
            continue;
        }
        state[k] = 0x80;
        const uint32_t t = pressedAt[k];
        if (t == 0) {
            downs.push_back((int)k);
            chars.push_back((int)k);
            pressedAt[k] = now;
        } else if (autoRepeat) {
            if (repeating[k] == 0) {
                if (199u < now - t) {
                    downs.push_back((int)k);
                    chars.push_back((int)k);
                    repeating[k] = 1;
                    pressedAt[k] = now;
                }
            } else if (9u < now - t) {
                downs.push_back((int)k);
                chars.push_back((int)k);
                pressedAt[k] = now;
            }
        }
    }
}

// CKeyboard::flushSignals(bool fire) 0x100362c0: the press list (OnKeyDown with fire), the up list (OnKeyUp), then
// the character list: getChar of each (read whatever fire is), with fire and not -1 and the local table's filter
// (vtable 4) taking it OnChar; each entry deleted and every list emptied. rikn's runs at most every 10 ms and with
// auto repeat keeps the press and character lists
void KeyboardRiwc::flush(bool fire, bool shift, bool alt, const std::function<void(int)>& onKeyDown,
                         const std::function<void(int)>& onKeyUp, const std::function<void(int)>& onChar) {
    for (int k : downs)
        if (fire) onKeyDown(k);
    downs.clear();
    for (int k : ups)
        if (fire) onKeyUp(k);
    ups.clear();
    for (int k : chars) {
        const int c = keyCharRiwc(k, shift, alt, language);
        if (fire && c != -1 && keyCharAccepted(c, language)) onChar((int)(int8_t)c);
    }
    chars.clear();
}

}

namespace bloomoo::engine {

static KeyboardRiwc& keyboardOf(Input& in) {
    if (!in.keyboardModel) in.keyboardModel = std::make_shared<KeyboardRiwc>();
    return *static_cast<KeyboardRiwc*>(in.keyboardModel.get());
}

// CWindow::Tick 0x100e9ae0 -> CKeyboard::tick: the device records since the last tick (Input::key), auto repeat
// (+0x14, KEYBOARD^SETAUTOREPEAT) and the local table's language as Input has them
void keyboardTickRiwc(Input& in, uint32_t now) {
    KeyboardRiwc& kb = keyboardOf(in);
    kb.autoRepeat = in.autoRepeat;
    kb.language = in.language;
    std::vector<KeyboardRiwc::Record> recs;
    recs.reserve(in.keyRecords.size());
    for (auto& [code, down] : in.keyRecords) recs.push_back({(uint32_t)code, down ? 0x80u : 0u});
    in.keyRecords.clear();
    kb.tick(&recs, now);
}

// CWindow::Tick 0x100e9ae0 -> CKeyboard::flushSignals(true)
void keyboardFlushRiwc(Input& in) {
    KeyboardRiwc& kb = keyboardOf(in);
    kb.language = in.language;
    const bool shift = in.keyDown(0x2a) || in.keyDown(0x36), alt = in.keyDown(0x38) || in.keyDown(0xb8);
    kb.flush(true, shift, alt, [&](int k) { in.onKeyDown(k); }, [&](int k) { in.onKeyUp(k); },
             [&](int c) { in.onChar((unsigned char)c); });
}

}
