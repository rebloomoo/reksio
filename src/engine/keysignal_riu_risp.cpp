// riu's CMC_Keyboard::getKeySignal 0x10057ac0 (RiU-piklib71/PIKLIB71.dll, read with rea ghidra, u7: the listing, its
// byte index table 0x10057d8c and target table 0x10057d0c, each case's PUSH of a name at 0x100f2e80 .. 0x100f3024).
// code - 1 above 0xd2 and every case not named here give "" (the default 0x10057c88). no letter, digit, keypad,
// space, tab or backspace names, unlike the other games' table (input.cpp keySignalName)
#include "engine/input.h"

namespace bloomoo::engine {

const char* keySignalNameRiu(int code) {
    switch (code) {
    case 0x01: return "ESC";
    case 0x1c: return "ENTER";
    case 0x1d: return "LCTRL";
    case 0x2a: return "LSHIFT";
    case 0x36: return "RSHIFT";
    case 0x38: return "LALT";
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

}
