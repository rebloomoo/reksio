#pragma once
// riu-core's functions for riu's row (RiU-piklib71: PIKLIB71.dll, ReksioUfo.exe). the _riu.cpp files are built only with riu (or into the tests while riu is not built)
#include <cstdint>
#include <string>

namespace bloomoo::gfx {
class Drawable;
}

namespace bloomoo::engine {

class CollisionInspector;
class Input;

// startup_riu.cpp: ReksioUfo.exe's WinMain 0x401000 up to the CApplication, and FindCD 0x1000be90
std::string exeStartupRiu();
// collision_riu_risp.cpp: CCollisionInspector::onPositionChanged 0x10014320 (risp 0x100135e0)
void collisionOnMoveRiu(CollisionInspector& ci, gfx::Drawable* moved);
// keyboard_ric_riu.cpp: the keyboard poll 0x1002a200 at the end of CWindow::Tick (DirectInput GetDeviceState(256):
// OnKeyDown and OnChar on a press, OnKeyUp on a release, with the repeat flag +0x10 a held key again after 200 ms,
// then every 10 ms): ric's CKeyboard::tick 0x10030f70, the same code
void keyboardTickRic(Input& in, uint32_t now);

}
