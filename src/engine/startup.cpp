#include "engine/startup.h"

#include "engine/findfile.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "objects/behaviour.h"
#include "objects/variable.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/xstring.h"

#include <cstdio>

namespace bloomoo::engine {

// WinMain 0x407380, in its order (nemo.exe and Rex5.exe the same here; Rex5's PRODUCT and
// ROOTPATH come with the ini, objects/variable.cpp). the registry writes on the way
// (CBlooMooWEB::update_registry at every start) are listed, not ported
ExeStart exeDecide(const ExeFacts& f) {
    ExeStart s;
    // 0x4073e7: _execl only comes back when it failed, and WinMain goes on
    if (f.tempUpdate) {
        s.step = ExeStep::CopyExe;
        return s;
    }
    if (f.uninstall) {
        s.step = ExeStep::Uninstall;
        return s;
    }
    if (f.otherInstance) {
        s.step = ExeStep::OtherInstance;
        return s;
    }
    // CPath::isCD N 0x100fa870 / W 0x100fb0c0 of the start-up folder: true spawns "\\Autorun.exe" and returns.
    // an intended exception: the check passes, the game runs
    s.path = f.cmdPath;
    if (f.webInstall) {
        if (!f.installOk) {
            s.step = ExeStep::InstallFailed;
            return s;
        }
        if (f.install) {
            s.step = ExeStep::Installed;
            return s;
        }
        // _chdir(path), setAsHdd(true)
        s.hdd = true;
    }
    // SUBDIR non-empty and the command line's path empty: it becomes the path
    if (!f.subdir.empty() && s.path.empty()) s.path = f.subdir;
    // neither DEMO nor a hard disk path: findCD(INI) N 0x100170c0 / W 0x10017150, patched to true,
    // whose fclose of fopen(".\\" + INI, "rb") is not checked: msvcr80's fclose(NULL) of a missing ini ends
    // the process (TerminateProcess(0xc000000d)). riwc's preinitializeApplication 0x1000dba0 calls
    // findCD(+0x2c) 0x1000d9d0 every time. an intended exception
    // findCD is true whatever the folder holds, so no step stops here
    return s;
}

static const char* stepWhere(ExeStep s) {
    switch (s) {
    case ExeStep::CopyExe: return "WinMain 0x4073e7 (_execl copy.exe)";
    case ExeStep::Uninstall: return "WinMain 0x407380 (CBlooMooWEB::uninstall)";
    case ExeStep::OtherInstance: return "WinMain 0x407380 (another AIDEMMEDIA window: exit)";
    case ExeStep::InstallFailed: return "WinMain 0x407380 (CBlooMooWEB::install failed: exit)";
    case ExeStep::Installed: return "WinMain 0x407380 (install: add_registry, exit)";
    default: return "";
    }
}

std::string exeStartup() {
    if (auto f = game().exeStartup) return f();
    ExeFacts f;
    // the port has no command line parameters, no other game window, no cd drive
    // 0x402d70: CFile::findFirst("temp\\*.dll"), then "temp\\*.exe", not -1. the finddata on the
    // stack is not cleared (lst 0x402d84..0x402d9c): the attrib asked for is what the stack held,
    // taken as 0 here (with 0x10 in it the folder walk finds only a folder named so)
    for (const char* mask : {"temp\\*.dll", "temp\\*.exe"}) {
        FindData fd;
        fd.attrib = 0;
        if (findFirst(mask, fd) != -1) {
            f.tempUpdate = true;
            break;
        }
    }
    f.subdir = objects::bloomooIniMain("SUBDIR");
    // Rex5: ROOTPATH + "Dane\\Application.def"; a ROOTPATH is a folder outside the game's
    std::string root = game().rootPath ? game().rootPath() : "";
    // the CWindow ctor W 0x10102f40 keeps it as gameProductPath (CFile's isNet branches)
    gameProductPath() = root;
    if (!root.empty() && objects::strictMode()) objects::strictCrash("Rex5.exe WinMain 0x407380 (ROOTPATH: a game folder elsewhere)");
    if (auto d = platform::vfs().read("dane/application.def")) f.demo = script::parseCnv(*d).find("DEMO") != nullptr;
    ExeStart s = exeDecide(f);
    if (s.step == ExeStep::CopyExe) {
        // refused: what WinMain does when _execl fails
        if (objects::strictMode()) objects::strictCrash(stepWhere(s.step));
        f.tempUpdate = false;
        s = exeDecide(f);
    }
    if (s.step != ExeStep::Run) {
        // refused, or the crash: the guard runs the game
        if (objects::strictMode()) objects::strictCrash(stepWhere(s.step));
        std::fprintf(stderr, "start-up: the original stops at %s; going on\n", stepWhere(s.step));
    }
    // preinitializeApplication 0x100172c0: chDir(path), the cd path from there, then
    // DATA_FOLDER's application.def; rootPath stays the start-up folder
    cdPath() = platform::Vfs::normalize(s.path);
    return platform::Vfs::normalize(cdPath() + "/dane/application.def");
}

}
