#pragma once
// what nemo.exe (sha256 4490cca7...) and Rex5.exe (0c295063...) WinMain 0x407380 decides before the
// CWindow and the CApplication: the port takes the decisions; what they launch, copy or delete
// (copy.exe, the uninstall, Autorun.exe, the web install) it refuses, a stop in strict mode
#include <string>

namespace bloomoo::engine {

// what WinMain looks at
struct ExeFacts {
    bool tempUpdate = false;     // 0x402d70: CFile::findFirst("temp\\*.dll"), then "temp\\*.exe"
    bool uninstall = false;      // the command line's "uninstall"
    bool otherInstance = false;  // FindWindowA("AIDEMMEDIA") with the command line's +0x23 clear
    // CPath::isCD of the start-up folder (Autorun.exe) and findCD's ini are not facts here: an intended exception
    //  answers both as passed
    bool webInstall = false;     // the command line's web install parameters (+0x74 > 0)
    bool installOk = true;       // CBlooMooWEB::install's result
    bool install = false;        // the command line's "install"
    bool cmdHdd = false;         // CCommandLine6::isHdd
    std::string cmdPath;         // the command line's path
    std::string subdir;          // Bloomoo.ini [MAIN] SUBDIR
    bool demo = false;           // Dane\Application.def has a DEMO element
};

enum class ExeStep {
    Run,            // on to the CWindow and the CApplication
    CopyExe,        // _execl("copy.exe"): the process becomes the updater
    Uninstall,      // CBlooMooWEB::uninstall, exit
    OtherInstance,  // the other window to the top, exit
    InstallFailed,  // CBlooMooWEB::install false: exit
    Installed,      // "install": add_registry Version, exit
};

struct ExeStart {
    ExeStep step = ExeStep::Run;
    bool copyExeTried = false;  // _execl failed and WinMain went on
    std::string path;           // the command line's path at the end (SUBDIR, the web install's)
    bool hdd = false;           // setAsHdd (the web install)
};

ExeStart exeDecide(const ExeFacts& f);

// the facts the port has (no command line, no other window, not on a cd; the data's temp
// folder, application.def, the ini), the decision, and the refusals; returns what boot reads:
// the cd path's application.def
std::string exeStartup();

}
