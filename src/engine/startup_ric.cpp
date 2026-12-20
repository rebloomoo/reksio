// Czarodzieje.exe's WinMain 0x406bf0 (RiC-Patched, sha256 7157e4f0..., read with rea ghidra: decompile and listing), up
// to the CWindow and the CApplication, and what CApplication::preinitializeApplication 0x1000deb0 of ric's PIKLIB8.dll
// adds:
//   CCommandLine6(the command line), the cursors 0x67 (the window's +0x40), 0x69 (a local) and 0x68 (dropped),
//   CLanguageOSVer, CPath; FindWindowA("Aidem Media", "Aidem Media") found: SetFocus on it and return 1; CPath::isCD:
//   _spawnl(2, "\Autorun.exe") and return 0; the window (0x4070b0, which also makes the DirectInput mouse 0x4071d0);
//   isHdd false: CApplication::findCD("Czarodzieje.ini"), whose false shows a message box and returns 1; the CWindow
//   (800 x 600) with +0x44 (the wait cursor) 0, CreateSurface or SetDisplayMode by isWindowMode, CApplication(window,
//   "data.bf", "Czarodzieje.ini") and its vt 0x28. no Bloomoo.ini, no SUBDIR, no temp folder test, no uninstall, no
//   web install, no ROOTPATH, no DEMO test (nemo.exe / Rex5.exe have them, startup.cpp; Wehikul.exe reads
//   Bloomoo.ini, startup_riwc.cpp).
// findCD 0x1000dce0 is patched to true: GetDriveTypeA, fopen(".\" + INI, "rb"), an unchecked fclose, _chdir(".\").
// msvcrt is windows xp's (src/crt), whose fclose reads _File->_flag first: a missing ini is an access violation.
// preinitializeApplication calls findCD(+0x2c) again only when isHdd is false (riwc's does it always), and a false
// there sets +8 to 3000 and returns: unreachable, the patched findCD is always true
#include "engine/game.h"
#include "engine/game_core_ric.h"
#include "engine/paths.h"
#include "objects/behaviour.h"
#include "objects/variable.h"
#include "platform/vfs.h"

#include <cstdio>

namespace bloomoo::engine {

std::string exeStartupRic() {
    // the port has no other game window and its command line has no hdd switch: CPath::isCD 0x100c1390 (Autorun.exe),
    // then findCD 0x1000dce0 from WinMain and from preinitializeApplication, whose fclose of a missing Czarodzieje.ini
    // is an access violation. an intended exception: isCD
    // passes (the game runs) and findCD is true whatever the folder holds, no message box and no stop
    // preinitializeApplication 0x1000deb0: chDir of the start-up folder (no command line path), the cd path and
    // Wavs from there; then, with the command line's +0x1e (forceCNV in ric's parse 0x10018dc0) not set, a CMC_Application
    // read back from application.bin when the file is there: RiC's data has none, so the structure parser on the data
    // folder's application.def
    cdPath() = "";
    return platform::Vfs::normalize("dane/application.def");
}

}
