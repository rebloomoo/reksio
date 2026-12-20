// Wehikul.exe's WinMain 0x402540 (RiWC-Patched, sha256 2ca4d96b..., read with rea ghidra: decompile and listing), up
// to the CWindow and the CApplication, and what CApplication::preinitializeApplication 0x1000dba0 of riwc's dll adds:
//   CCommandLine6(the command line) 0x100188b0, the three cursors, CLanguageOSVer, CPath, getCurrentDirectory,
//   CoInitializeEx; FindWindowA("Aidem Media", "Aidem Media") found: SetFocus on it and return 1 (0x402642); CPath::isCD
//   of the start-up folder: _spawnl(2, "\Autorun.exe") and return 0 (0x4026da); CConfig on Bloomoo.ini, [MAIN] TITLE,
//   ICON, INI, SUBDIR (TITLE "AidemMedia" and INI "Bloomoo.ini" when empty); SUBDIR set and the command line's path
//   empty: setPath(SUBDIR); isHdd false: CApplication::findCD(INI) 0x1000d9d0, whose false shows a message box and
//   returns 1 (0x402c4f); the CWindow (800 x 600, isWindowMode), CreateSurface or SetDisplayMode, CApplication(window,
//   "data.bf", INI). no temp folder test, no uninstall, no web install, no ROOTPATH, no DEMO test (nemo.exe / Rex5.exe
//   have them, startup.cpp).
// findCD 0x1000d9d0 is patched to true (the blocks after it are gone): GetDriveTypeA, fopen(".\" + INI, "rb") and an
// unchecked fclose. xp msvcrt's fclose 0x77c40ab1 reads _File->_flag first, so a missing ini is an access violation.
// preinitializeApplication calls findCD(+0x2c) again, whatever isHdd says (findCdAlways)
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/paths.h"
#include "engine/startup.h"
#include "objects/behaviour.h"
#include "objects/variable.h"
#include "platform/vfs.h"

#include <cstdio>

namespace bloomoo::engine {

std::string exeStartupRiwc() {
    // the port has no command line path and no other game window. CPath::isCD 0x100ca300 (Autorun.exe) passes: an
    // intended exception
    // the game runs
    std::string path;
    const std::string subdir = objects::bloomooIniMain("SUBDIR");
    if (!subdir.empty() && path.empty()) path = subdir;
    // findCD 0x1000d9d0 from WinMain (isHdd is false here), then from preinitializeApplication: a missing ini is
    // xp msvcrt's fclose(NULL) there. an intended exception:
    // findCD is true whatever the folder holds, no message box and no stop
    // preinitializeApplication 0x1000dba0: chDir(path), the cd path from there, then the data folder's
    // application.def
    cdPath() = platform::Vfs::normalize(path);
    return platform::Vfs::normalize(cdPath() + "/dane/application.def");
}

}
