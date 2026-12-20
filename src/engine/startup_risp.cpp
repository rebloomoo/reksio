// ReksioPiraci.exe's WinMain 0x401000 (RiSP-piklib61, read with rea ghidra, px) and what PIKLib61's
// CApplication::preinitializeApplication 0x1000b8d0 adds:
//   CCommandLine6(the command line) 0x10014250 (new 0x5c), the cursors 0x67 / 0x69 (the window's +0x88 / +0x8c);
//   FindWindowA("ReksioPiraci", "ReksioPiraci") found: SetFocus on it and return 1; the CWindow (new 0x134, 800 x 600,
//   class and title "ReksioPiraci", resources 0x68 / 0x6a); with its error clear CreateSurface when isWindowMode, else
//   SetDisplayMode(getResolution), tried twice; CApplication(window, "", "Template.ini", the command line) (new 0x78)
//   and its vt 0x2c; with the application's error clear CWindow::domodal 0x10062290, else its error to the window.
// preinitializeApplication: isHdd false (the port's command line has no "hdd"): CApplication::FindCD 0x1000b620 (vt
// 0x20) with +0x30: drives 'A' .. 'Z', GetDriveTypeA == 5, fopen of the file there, _chdir to the drive. false: error
// 3000 and return (riu's 0x1000c210 returns with no error). an intended exception: FindCD is true, the
// cd is the game's data folder. then +0x50 (the big file name "") empty: no CWindow::OpenResources; the
// CResourcesManager; the CUnitContainer6 0x1005f050; CPath::GetFullPath("") as the sound folder; ChDir of
// CFolder::DATA_FOLDER; the structure parser on application.def
#include "engine/findfile.h"
#include "engine/game_core_risp.h"
#include "engine/paths.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"

#include <cstdio>

namespace bloomoo::engine {

// CUnitContainer6::CUnitContainer6 0x1005f050: CFolder::list of "r*.dll" (0x100a290c) in the start folder, and for
// each name a CDLLUnitInterface 0x10017260 (LoadLibraryA, GetProcAddress of create / release / getUnitInterface,
// create and getUnitInterface called with no null test), registered when its error is clear; then the "Default" unit.
// RiSP-piklib61 ships no r*.dll, so the loop runs zero times. the port loads no dll: a match is refused (strict stops,
// else it is told on stderr and left out)
void unitDllScanRisp() {
    FindData fd;
    const intptr_t h = crtFindFirst("r*.dll", fd);
    if (h == -1) return;
    do {
        if (objects::strictMode()) objects::strictCrash("CUnitContainer6::CUnitContainer6 0x1005f050 (an r*.dll unit plugin)");
        std::fprintf(stderr, "risp: %s would be loaded as a unit plugin (CDLLUnitInterface 0x10017260); left out\n",
                     fd.name.c_str());
    } while (crtFindNext(h, fd) == 0);
    crtFindClose(h);
}

std::string exeStartupRisp() {
    // CApplication::FindCD 0x1000b620 (vt 0x20): true, the game's data folder as the cd (an intended exception, above)
    cdPath() = "";
    unitDllScanRisp();
    return platform::Vfs::normalize("dane/application.def");
}

}
