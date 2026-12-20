#pragma once
// a strict mode crash point in a player's run (the launcher's enhanced mode off, settings.h): the original engine
// crashes there, windows shows its error box and the process ends. here the same, in the port's own way: the
// dll's box in the launcher's look over the last picture (engine/msgbox.h, the hook of the game's window), then the
// game ends where it is, nothing of it runs on (no ONDONE, no unload, no save written on the way out: the original
// writes none either; what the game wrote before stays). on the desktop the process ends and, when the game came from
// the launcher, starts again into the launcher; on the web the page's instance ends and the page brings its
// launcher back (web/index.html gameEnded, newInstance). the checks (BLOOMOO_STRICT=1, headless, scripted) have no
// hook and abort as before (objects/behaviour.h strictCrash)
#include <string>
#include <vector>

namespace bloomoo::platform {

// the exit code of a desktop run that ended at a strict stop with no launcher to go back to
constexpr int kStrictStopExitCode = 86;

// the box's caption is the game's window title; its text: what crashes, and why the game ends there (strict: the
// game ran with enhanced mode off; else a crash the port has in both modes)
std::string strictStopBoxText(const std::string& crashText, bool strict);

// the run's arguments as the process got them (runMain), for a desktop start again into the launcher
void setStrictStopArgs(const std::vector<std::string>& args);
// the game was picked in the launcher (the desktop starts again into it after a stop)
void setStrictStopToLauncher(bool on);
bool strictStopToLauncher();

// the desktop: this process becomes the launcher's again (the same program and arguments, nothing of this run
// left; on windows a process of its own and this one ends). returns only when it could not start (the web: never
// starts, its page brings the launcher back by itself)
bool startLauncherAgain();

// the end of the game after the box: the play clock written, then the process (desktop) or the page's instance (web)
// ends, the desktop starting again into the launcher when the game came from it
[[noreturn]] void strictStopEnd();

}
