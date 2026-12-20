#pragma once
// the launcher's settings, per device: on the desktop a file beside the save folders
// (<pref path>/rebloomoo/settings/settings.ini, BLOOMOO_SETTINGS=FILE for checks), on the web the
// page's localStorage under bloomooSettings, where the page reads its own (mix, haptics, threads, showDownloads); the game's instance reads enhanced as it starts
#include <cstdint>
#include <map>
#include <string>

namespace bloomoo::platform {

struct Settings {
    bool mix = false;            // web: the page's sound mixes with other apps' music (ambient session)
    // aliasing, the filter of the scaling to the window: 0 nearest, 1 bilinear, 2 mitchell, 3 b-spline,
    // 4 catmull-rom (video.h Filter), catmull-rom by default. aliasingSet: chosen in the settings, so a later
    // default leaves it. older files: aliasing=2 with no aliasingSet is the old default mitchell, untouched
    // (the file has every key after any change); another value there was chosen. smooth=0/1 before that:
    // smooth=1 was a choice (bilinear), smooth=0 the old default unless smoothSet says it was chosen (nearest)
    int aliasing = 4;
    bool aliasingSet = false;
    // the last run ended fullscreen: the next one starts so (the window's size is never kept). on the web
    // the page keeps it (fullscreenchange) and asks for it again with the first tap, click or key
    bool fullscreen = false;
    int scaling = -1;           // -1 never chosen (fit, video.cpp scalingFor), 0 integer, 1 fit, 2 stretch
    bool haptics = true;         // web: the on screen controls tick
    // web: the page's top left corner names the file on its way over the network (index.html #dl)
    bool showDownloads = true;
    int threads = -1;            // web: -1 auto (as the browser allows), 0 off, 1 force (even where the page would not); taken at the next visit
    bool pauseUnfocused = true;  // the game stops while the window is in the background
    // enhanced mode (on by default): the port's guards where the original engine hangs, crashes or
    // reads garbage. off: the game runs in strict mode (objects::strictMode, the dll's own behaviour, its bugs and
    // crashes included), set when the game starts (app_main.cpp)
    bool enhanced = true;
    // the debug overlay's mode as F1 or a three finger tap left it (overlay.h Mode): 0 off, 1 outlines, 2 all,
    // 3 all + hidden. the next run starts with it unless --overlay says otherwise
    int overlay = 0;
    // per game (its key): the seconds it ran unpaused and when it last started (unix seconds), for the
    // launcher's menu of that game (playtime.h). in the file as played.<key>= and lastPlayed.<key>=
    struct Play {
        int64_t seconds = 0, last = 0;
        bool operator==(const Play&) const = default;
    };
    std::map<std::string, Play> play;
};

Settings& settings();
void loadSettings();
// tellPage: the page's own share of them is told at once (web); the play clock's saves are no news to it
void saveSettings(bool tellPage = true);
// the text form of the file, for the tests
std::string settingsText(const Settings& s);
Settings settingsFromText(const std::string& t);

}
