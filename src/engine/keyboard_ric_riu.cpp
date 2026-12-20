// ric's CKeyboard (PIKLIB8.dll, decompile read with rea ghidra): tick 0x10030f70 and onChar 0x100310a0. no queue and
// no flushSignals: Czarodzieje.exe's window procedure 0x406a00 calls tick on WM_KEYDOWN and WM_KEYUP only (a key held
// down sends WM_KEYDOWN again at the system's repeat rate), and tick calls CWindow::OnKeyDown / OnKeyUp / OnChar at
// once. riwc's keyboard is keyboard_riwc.cpp (device records, lists, a flush each Tick); rikn's is Input's own.
// riu's keyboard poll 0x1002a200 (PIKLIB71, the poller's repeat flag at +0x10, ric's at +0x14) and its character
// FUN_1002a300 are the same code once the offsets are masked: CWindow::Tick 0x100a3c10 calls it at the end of each
// frame (the only caller, xref 0x100a3ca3), riu's window procedure has no keyboard case. one difference: a failed
// GetDeviceState Acquires once and then while the answer is DIERR_INPUTLOST, where ric's tries the read again; the
// port's state table never fails
#include "engine/anim.h"
#include "engine/game.h"
#include "engine/game_core_ric.h"
#include "engine/game_core_riu.h"
#include "engine/input.h"

#include <cstring>

namespace bloomoo::engine {

namespace {

// CKeyboard +0x120 the press time of each key (0: not held), +0x520 the repeat byte
struct KeyboardRic {
    uint32_t pressedAt[0x100] = {};
    uint8_t repeating[0x100] = {};
};

KeyboardRic& keyboardOf(Input& in) {
    if (!in.keyboardModel) in.keyboardModel = std::make_shared<KeyboardRic>();
    return *static_cast<KeyboardRic*>(in.keyboardModel.get());
}

}

// a save state's view of the model (keyboard_state_ric_riu.cpp): +0x120 and +0x520
void keyboardTablesRic(Input& in, uint32_t*& pressedAt, uint8_t*& repeating) {
    KeyboardRic& kb = keyboardOf(in);
    pressedAt = kb.pressedAt;
    repeating = kb.repeating;
}

// CKeyboard::onChar 0x100310a0: GetKeyState(VK_CAPITAL) first, shift from the state table's 0x2a / 0x36 (bit 0x80).
// the digit row and space are sent as they are; the 26 letters upper case, + 0x20 when caps lock's answer is 1 (on,
// the key itself not down) exactly when shift is down; any other code nothing. no local table, no alt, no keypad.
// -1 when the key gives no character
int keyCharRic(int code, bool shift, bool capsToggled) {
    static const char top[] = "QWERTYUIOP";
    static const char mid[] = "ASDFGHJKL";
    static const char low[] = "ZXCVBNM";
    if (code >= 0x02 && code <= 0x0a) return '1' + (code - 0x02);
    if (code == 0x0b) return '0';
    if (code == 0x39) return ' ';
    char c;
    if (code >= 0x10 && code <= 0x19) c = top[code - 0x10];
    else if (code >= 0x1e && code <= 0x26) c = mid[code - 0x1e];
    else if (code >= 0x2c && code <= 0x32) c = low[code - 0x2c];
    else return -1;
    if (capsToggled == shift) c = (char)(c + 0x20);
    return (unsigned char)c;
}

// CKeyboard::tick 0x10030f70: GetDeviceState(0x100, +0x20), the whole state table at once (a failed read: Acquire and
// once more, then Acquire until it stops answering DIERR_INPUTLOST, and nothing), GetTickCount, then every code 0..0xff
// in order: up with a press time: the repeat byte and the time cleared, OnKeyUp(code, 0); down without one: OnKeyDown
// (code, 0), onChar(code), the time now; held with auto repeat (+0x14): not repeating and more than 199 ms since:
// OnKeyDown, onChar, repeating, the time now; repeating and more than 9 ms since: OnKeyDown, onChar, the time now
void keyboardTickRic(Input& in, uint32_t ms) {
    // GetTickCount (ric 0x10030f70, riu 0x1002a200): the system timer's 15.625 ms steps, as animations see it
    const uint32_t now = animTickRiwc(ms);
    KeyboardRic& kb = keyboardOf(in);
    // riu 0x1002a200: GetDeviceState(0x100, +0x20) first, the table ISKEYDOWN reads
    if (game().keyStatePolled) in.pollKeyState();
    for (int k = 0; k < 0x100; k++) {
        const uint32_t t = kb.pressedAt[k];
        if (!in.keyDown(k)) {
            if (t != 0) {
                kb.repeating[k] = 0;
                kb.pressedAt[k] = 0;
                in.onKeyUp(k);
            }
            continue;
        }
        bool fire = false;
        if (t == 0) fire = true;
        else if (in.autoRepeat) {
            if (kb.repeating[k] == 0) {
                if (199u < now - t) {
                    fire = true;
                    kb.repeating[k] = 1;
                }
            } else if (9u < now - t) {
                fire = true;
            }
        }
        if (!fire) continue;
        in.onKeyDown(k);
        // onChar 0x100310a0: shift from the state table as GetDeviceState left it
        const bool shift = in.keyDown(0x2a) || in.keyDown(0x36);
        // GetKeyState(VK_CAPITAL) == 1: toggled on and the caps lock key itself not down
        const int c = keyCharRic(k, shift, in.capsLock && !in.keyDown(0x3a));
        if (c != -1) in.onChar((unsigned char)c);
        kb.pressedAt[k] = now;
    }
}

}
