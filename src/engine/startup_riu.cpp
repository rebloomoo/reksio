// ReksioUfo.exe's WinMain 0x401000 (RiU-piklib71, read with rea ghidra, ux), a thin launcher, and what
// CApplication::preinitializeApplication 0x1000c210 of PIKLIB71 adds:
//   CCommandLine6(the command line) 0x100152a0 (new 0x40), the cursors 0x67 / 0x69 (the window's +0x58 / +0x5c);
//   FindWindowA("ReksioPiraci", "ReksioPiraci") (Reksio i Piraci's name, so a running RiU is never found) found:
//   SetFocus on it and return 1; the CWindow (new 0xf0, 800 x 600, "Reksio i Ufo"), CreateSurface when isWindowMode,
//   else SetDisplayMode(getResolution), tried twice; CApplication(window, "", "Ufo.ini", the command line) (new
//   0x44, the big file name empty) and its vt 0x2c; with +8 still 0 CWindow::domodal. no CLanguageOSVer, CPath,
//   CoInitializeEx, isCD / Autorun, message box or Bloomoo.ini in the exe.
// preinitializeApplication: isHdd false (the port's command line has no "hdd"): CApplication::FindCD 0x1000be90
// (vt 0x20) with the ini, which is not patched in this tree: drives 'A' .. 'Z', GetDriveTypeA == 5 (a cd-rom), then
// fopen of "<drive>:\" + the ini, fclose and _chdir there. the port has no cd drive, so FindCD is false and
// preinitializeApplication returns before the resources, the units and application.def: the game never starts
// (the next CApplication::domodal 0x1000c900 calls CUnitContainer6::domodal of a null +0x14).
// an intended exception
// FindCD is true whatever the data holds, the cd is the game's data folder (the _chdir there is the
// start folder the port already has), no strict stop and no insert-cd path
#include "engine/game_core_riu.h"
#include "engine/paths.h"
#include "platform/vfs.h"

namespace bloomoo::engine {

std::string exeStartupRiu() {
    // CApplication::FindCD 0x1000be90 (vt 0x20): true, the game's data folder as the cd (an intended exception, above)
    // preinitializeApplication: +0x34 (the big file name "") empty, so no CWindow::OpenResources; the sound folder
    // from CPath::GetFullPath(""), ChDir of the start folder, then the structure parser on application.def of the
    // data folder (DANE)
    cdPath() = "";
    return platform::Vfs::normalize("dane/application.def");
}

}
