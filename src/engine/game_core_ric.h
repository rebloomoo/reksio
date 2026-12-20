#pragma once
// ric-core's functions for ric's row (RiC-Patched: PIKLIB8.dll, Czarodzieje.exe). the _ric.cpp files are built only with ric (or into the tests while ric is not built)
#include <cstdint>
#include <string>

namespace bloomoo::engine {

class Input;

// startup_ric.cpp: Czarodzieje.exe's WinMain 0x406bf0 up to the CApplication
std::string exeStartupRic();
// keyboard_ric.cpp: CKeyboard::tick 0x10030f70 from the window procedure 0x406a00 (WM_KEYDOWN / WM_KEYUP), which
// calls the window's handlers at once; keyCharRic: onChar 0x100310a0's character, -1 for none
void keyboardTickRic(Input& in, uint32_t now);
int keyCharRic(int code, bool shift, bool capsToggled);
// window_ric.cpp: CWindow::QuitOnError 0x100e1b30, the box text for a code ("" for none) and the call (stderr)
std::string quitOnErrorTextRic(int32_t code, const std::string& name);
void quitOnErrorRic(int32_t code, const std::string& name);

}
