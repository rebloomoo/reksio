// risp's keyboard poll (PIKLib61.dll, read with rea ghidra): FUN_10024d60, which CWindow::Tick 0x10062160 calls last in
// each frame on the window's +0x120 (its only caller), and its character FUN_10024e50. riu's 0x1002a200 / ric's
// CKeyboard::tick 0x10030f70 (keyboard_ric_riu.cpp) with three differences:
// - GetTickCount is read again for every key code, inside the loop (riu and ric read it once before the loop);
// - a held key repeats whatever the poller holds: there is no auto repeat byte to test (riu +0x10, ric +0x14);
// - FUN_10024e50 knows the letters and space only: no digit row (ric's onChar 0x100310a0 sends '1' .. '0').
// the state table is +0x28 (0x100 bytes), the press times +0x128, the repeat bytes +0x528; a failed GetDeviceState
// Acquires once and then while the answer is DIERR_INPUTLOST, as riu's (the port's state table never fails)
#include "engine/anim.h"
#include "engine/game_core_risp.h"
#include "engine/input.h"

namespace bloomoo::engine {

namespace {

// +0x128 the press time of each key (0: not held), +0x528 the repeat byte
struct KeyboardRisp {
    uint32_t pressedAt[0x100] = {};
    uint8_t repeating[0x100] = {};
};

KeyboardRisp& keyboardOf(Input& in) {
    if (!in.keyboardModel) in.keyboardModel = std::make_shared<KeyboardRisp>();
    return *static_cast<KeyboardRisp*>(in.keyboardModel.get());
}

}

// a save state's view of the model (keyboard_state_risp.cpp): +0x128 and +0x528
void keyboardTablesRisp(Input& in, uint32_t*& pressedAt, uint8_t*& repeating) {
    KeyboardRisp& kb = keyboardOf(in);
    pressedAt = kb.pressedAt;
    repeating = kb.repeating;
}

// FUN_10024e50: GetKeyState(VK_CAPITAL) first, shift from the state table's 0x2a / 0x36 (+0x52 / +0x5e, bit 0x80).
// space (0x39) is OnChar(0x20) as it is; the 26 letters upper case, + 0x20 when caps lock's answer is 1 exactly when
// shift is down; any other code (the digits among them) nothing. -1 when the key gives no character
int keyCharRisp(int code, bool shift, bool capsToggled) {
    static const char top[] = "QWERTYUIOP";
    static const char mid[] = "ASDFGHJKL";
    static const char low[] = "ZXCVBNM";
    if (code == 0x39) return ' ';
    char c;
    if (code >= 0x10 && code <= 0x19) c = top[code - 0x10];
    else if (code >= 0x1e && code <= 0x26) c = mid[code - 0x1e];
    else if (code >= 0x2c && code <= 0x32) c = low[code - 0x2c];
    else return -1;
    if (capsToggled == shift) c = (char)(c + 0x20);
    return (unsigned char)c;
}

// FUN_10024d60: GetDeviceState(0x100, +0x28), then every code 0..0xff in order, each with its own GetTickCount: up
// with a press time: the repeat byte and the time cleared, OnKeyUp(code, 0); down without one: OnKeyDown(code, 0),
// the character, the time now; held, not repeating and more than 199 ms since: OnKeyDown, the character, repeating,
// the time now; repeating and more than 9 ms since: OnKeyDown, the character, the time now
void keyboardTickRisp(Input& in, uint32_t) {
    KeyboardRisp& kb = keyboardOf(in);
    for (int k = 0; k < 0x100; k++) {
        // GetTickCount per code (0x10024d60): the system timer's 15.625 ms steps
        const uint32_t now = animTickRiwc(in.clockNow());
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
        else if (kb.repeating[k] == 0) {
            if (199u < now - t) {
                fire = true;
                kb.repeating[k] = 1;
            }
        } else if (9u < now - t) {
            fire = true;
        }
        if (!fire) continue;
        in.onKeyDown(k);
        const bool shift = in.keyDown(0x2a) || in.keyDown(0x36);
        // GetKeyState(VK_CAPITAL) == 1: toggled on and the caps lock key itself not down
        const int c = keyCharRisp(k, shift, in.capsLock && !in.keyDown(0x3a));
        if (c != -1) in.onChar((unsigned char)c);
        kb.pressedAt[k] = now;
    }
}

}
