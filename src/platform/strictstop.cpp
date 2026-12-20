#include "platform/strictstop.h"

#include "platform/playtime.h"
#include "platform/settings.h"

#include <cstdio>
#include <cstdlib>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#elif defined(_WIN32)
#include <windows.h>
#else
#include <climits>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

namespace bloomoo::platform {

namespace {
std::vector<std::string> gArgs;
bool gToLauncher = false;
}

std::string strictStopBoxText(const std::string& crashText, bool strict) {
    std::string t = "the game crashed.\n\n" + crashText + "\n\n";
    if (strict)
        t += "enhanced mode is off: the game runs as the original engine does and ends here as the original does. "
             "with enhanced mode on (the launcher's settings) the port goes on past this point.";
    else t += "the game ends here as the original does.";
    return t;
}

void setStrictStopArgs(const std::vector<std::string>& args) { gArgs = args; }
void setStrictStopToLauncher(bool on) { gToLauncher = on; }
bool strictStopToLauncher() { return gToLauncher; }

#if !defined(__EMSCRIPTEN__) && !defined(_WIN32)
// this program's own file, for the start again
static std::string selfPath() {
#ifdef __APPLE__
    char buf[PATH_MAX];
    uint32_t n = sizeof buf;
    if (_NSGetExecutablePath(buf, &n) == 0) return buf;
    return gArgs.empty() ? std::string() : gArgs[0];
#else
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n > 0) return std::string(buf, (size_t)n);
    return gArgs.empty() ? std::string() : gArgs[0];
#endif
}
#endif

bool startLauncherAgain() {
#ifdef __EMSCRIPTEN__
    return false;
#else
    std::fflush(stdout);
    std::fflush(stderr);
#ifdef _WIN32
    // the same program and command line in a process of its own, this one ends
    wchar_t exe[MAX_PATH];
    if (GetModuleFileNameW(nullptr, exe, MAX_PATH)) {
        STARTUPINFOW si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(exe, GetCommandLineW(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            std::_Exit(0);
        }
    }
#else
    // this process becomes the launcher's: the same arguments, nothing of this run left
    const std::string exe = selfPath();
    std::vector<char*> argv;
    for (auto& a : gArgs) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    if (!exe.empty() && !gArgs.empty()) execv(exe.c_str(), argv.data());
#endif
    return false;
#endif
}

void strictStopEnd() {
    // the play time up to the crash (the settings file is written as each setting changes)
    flushPlayClock();
    std::fflush(stdout);
    std::fflush(stderr);
#ifdef __EMSCRIPTEN__
    // the page's way back after a game's exit (index.html): the launcher's picture or the game's last one held, the
    // saves the game wrote before the crash pushed to the store, a new instance with the launcher. this instance ends
    // here (abort: nothing of it runs again in the memory the next one gets), the page's abort note left out
    EM_ASM({
        Module.strictStopped = 1;
        if (!(Module.launcherBack && Module.launcherBack()) && Module.holdPicture) Module.holdPicture();
        if (Module.gameEnded) Module.gameEnded();
    });
    std::abort();
#else
    if (gToLauncher) {
        std::fprintf(stderr, "strict stop: the game ended, the launcher starts again\n");
        std::fflush(stderr);
        startLauncherAgain();
        std::fprintf(stderr, "strict stop: the launcher could not start again\n");
    }
    // the original's process ends here; nothing of the game's state is run down (no static destructors over it)
    std::_Exit(kStrictStopExitCode);
#endif
}

}
