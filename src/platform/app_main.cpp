#include "platform/app_main.h"
#include "platform/settings.h"
#include "platform/discid.h"
#include "platform/isofs.h"

#include "audio/mixer.h"
#include "engine/game.h"
#include "engine/music.h"
#include "engine/perf.h"
#include "engine/random.h"
#include "engine/runtime.h"
#include "engine/startup.h"
#include "engine/state/savestate.h"
#include "engine/state/thumb.h"
#include "engine/statehash.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/button.h"
#include "objects/canvasobserver.h"
#include "objects/image.h"
#include "formats/png.h"
#include "objects/system.h"
#include "objects/variable.h"
#include "platform/vfs.h"
#include "platform/board.h"
#include "platform/cursor.h"
#include "platform/debugmenu.h"
#include "platform/dropzip.h"
#include "platform/esckey.h"
#include "platform/gamebox.h"
#include "platform/gamepicker.h"
#include "platform/games.h"
#include "platform/gestures.h"
#include "platform/hostpath.h"
#include "platform/mousekeep.h"
#include "platform/msgbox.h"
#include "platform/pointers.h"
#include "platform/launcher.h"
#include "platform/jobs.h"
#include "platform/keymap.h"
#include "platform/cmdclick.h"
#include "platform/keymerge.h"
#include "platform/overlay.h"
#include "platform/pointerback.h"
#include "platform/playtime.h"
#include "platform/restart.h"
#include "platform/strictstop.h"
#include "platform/tas.h"
#include "platform/tasrace.h"
#include "gfx/debugfont.h"
#include "platform/stateslots.h"
#include "platform/tilemenu.h"
#include "platform/touchtoggle.h"
#include "engine/peek.h"
#include "engine/msgbox.h"

#ifdef __EMSCRIPTEN__
#include <cmath>
#include <malloc.h>
#include <unistd.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <malloc/malloc.h>
#endif
#include "platform/video.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <random>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <unistd.h>
#endif

namespace bloomoo::platform {

struct Options {
    std::string data;
    std::string save;
    std::string game;      // --game ID: no launcher, this one
    std::string launcherShot;  // --launcher-shot file.png: draws the launcher there and quits
    int launcherKey = 0;       // --launcher-key N: the launcher's game N is picked by itself (checks)
    int launcherHover = -1;    // --launcher-hover N: the launcher shot has art N of the series hovered
    bool launcherSettings = false;  // --launcher-settings: the settings open in it
    int launcherMenu = -1;     // --launcher-menu N: the menu of art N of the series open in it
    std::string launcherDisc;  // --launcher-disc FILE: that disc image as if dropped on it (checks)
    // --launcher-drop FILE yes|no: that zip as if dropped on the launcher, its pane answered by enter or escape (checks)
    std::string launcherDrop, launcherDropAnswer;
    int frames = -1;  // run this many frames then quit (headless checks)
    bool headless = false;
    std::string scene;     // --scene NAME: debug start scene
    // --events "F:move:X,Y;F:down;F:up;F:dblclk;F:key:CODE;F:keyup:CODE;F:var:NAME=TEXT;F:goto:SCENE": scripted input
    // for headless checks
    std::string events;
    int monkey = 0;
    int monkeyFrom = 0;  // --monkey-from N: the monkey starts at frame N (scripted events lead up to it)
    int speed = 1;  // --speed N: N passes per frame, like holding F7 (profiling)
    int shotEvery = 0;     // --shotevery N dir: a screenshot every N frames
    std::string shotDir;  // --monkey SEED: random clicks and keys, for crash hunting
    // --overlay: start with the debug overlay on, everything but the hidden graphics (--overlay=labels the same);
    // --overlay=outlines: its outlines alone; --overlay=all or =hidden: everything, the hidden ones dimmed too;
    // --overlay=off: off whatever the settings kept. none: the mode the settings kept (F1 or three fingers)
    int overlay = -1;
    int mouseAtX = -1, mouseAtY = -1;  // --mouse-at X Y: start as if the launcher was clicked there
    int shotFrame = -1;    // --shot N file.png: save the screen after frame N
    std::string shotFile;
    std::string renderer;  // --renderer auto|gpu|software, over BLOOMOO_RENDERER
    int escAt = -1;        // --esc-at N: escape pressed and let go as frame N's events (checks of the game options box)
    int loadSaveAt = -1;   // --load-save-at N ZIP: at frame N the game options box loads ZIP as its "load save" (checks)
    std::string loadSaveZip;
    // --drop-at N FILE yes|no: at frame N the zip as if dropped on the window over the game, its pane answered two
    // frames later by enter or escape (checks of dropzip.h)
    int dropAt = -1;
    std::string dropFile, dropAnswer;
    // --box-keys N KEYS: from frame N one a frame of KEYS (space apart): a key pressed and let go (escape, up, down, left, right, space,
    // return, f1), the mouse as sdl gives it (press:X,Y, move:X,Y, lift:X,Y at picture pixels, the left button; rpress:X,Y
    // and rlift:X,Y the right one; wheel:DY;
    // warp:X,Y the system's pointer put there; rel:DX,DY a move that far, as a locked pointer's; row:LABEL the box's row
    // of that label pressed, its spaces as _; shift:1 / shift:0 shift held or let go), several of them in
    // one frame as A+B (read by one poll, in that order)
    // or wait, a frame going by: the game options box driven (checks). from the second on, each frame says where the
    // box is ("box: scroll S hover H sounds N clicks C [dragging]")
    int boxKeysAt = -1;
    std::string boxKeys;
    // save states (engine/state/savestate.h)
    std::string stateSave;       // --state-save FILE: the state at the end of frame --at-frame (the first quiet one from there)
    int stateSaveAt = 0;         // --at-frame N
    std::string stateLoad;       // --state-load FILE: the game starts from this state
    int stateLoadAt = -1;        // --state-load-at N FILE: the running game ends at frame N and starts again from FILE
    std::string stateLoadAtFile;
    bool stateRelease = false;   // --state-release-input: the load lets go of held keys and buttons, as a load by hand does
    std::string stateKeepSaves;  // --state-keep-saves DIR: the save folder as it is at the --state-save, copied there (checks)
    // --pass-step N (with --headless): the page's stepped run (Module.passStep) on the desktop, to pass N: a pass a
    // loop turn on the shown game's clock, the voices moved by the passes, --events and --at-frame counted in passes.
    // a state saved on the web and one saved here are compared in it (tests/web/semstate_e2e.js)
    int passStep = -1;
    // the tas tools (platform/tas.h): --tas-record FILE records a movie (from power-on, --scene NAME, or
    // --tas-start-state ZIP [--tas-start-saves DIR]; --tas-prefix FILE goes on from another movie), --tas-play FILE
    // plays one (read-only; --tas-continue records on at its end into the same file), --tas-verify FILE compares the
    // passes' check lines (default: the movie's .verify beside it), --tas-verify-out FILE writes them,
    // --tas-export-events FILE writes the movie as --events and ends, --tas-seed N, --tas-time T
    std::string tasKeys;  // --tas-keys "PASS:save;PASS:load;PASS:slot:N;PASS:back1;PASS:back5;PASS:readonly" (checks)
    std::string tasRecord, tasPlay, tasStartState, tasStartSaves, tasPrefix, tasVerify, tasVerifyOut, tasExport;
    // --tas-bake FILE (with --tas-play, headless): the movie played to its end and written to FILE with this build's
    // keyframes, its input as it was (playback never writes the movie it plays)
    std::string tasBake;
    // --race-ghost BLOB PASS (the race's ghost, tasrace.h: started by a playback's tab, never by hand): the movie from
    // the state in BLOB at PASS, a pass at a time as its parent allows (stdin "go N"), each pass's screen to stdout
    std::string raceGhostBlob;
    long long raceGhostPass = -1;
    bool tasContinue = false, tasNoVerify = false;
    // --tas-enhanced (with --tas-play): a strict movie played with enhanced mode forced, as shift held on "play tas
    // recording..." plays it (Session::enhancedForced): read-only, nothing written, a desync a note
    bool tasEnhanced = false;
    long long tasSeed = -1, tasTime = -1;
    std::string tasStartBlob;  // (no option: a recording from the running game's state, TasAsk)
};

static Options parseArgs(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) o.data = argv[++i];
        else if (a == "--save" && i + 1 < argc) o.save = argv[++i];
        else if (a == "--game" && i + 1 < argc) o.game = argv[++i];
        else if (a == "--launcher-shot" && i + 1 < argc) o.launcherShot = argv[++i];
        else if (a == "--launcher-key" && i + 1 < argc) o.launcherKey = SDLK_0 + std::atoi(argv[++i]);
        else if (a == "--launcher-hover" && i + 1 < argc) o.launcherHover = std::atoi(argv[++i]);
        else if (a == "--launcher-settings") o.launcherSettings = true;
        else if (a == "--launcher-menu" && i + 1 < argc) o.launcherMenu = std::atoi(argv[++i]);
        else if (a == "--launcher-disc" && i + 1 < argc) o.launcherDisc = argv[++i];
        else if (a == "--launcher-drop" && i + 2 < argc) {
            o.launcherDrop = argv[++i];
            o.launcherDropAnswer = argv[++i];
        }
        else if (a == "--drop-at" && i + 3 < argc) {
            o.dropAt = std::atoi(argv[++i]);
            o.dropFile = argv[++i];
            o.dropAnswer = argv[++i];
        }
        else if (a == "--box-keys" && i + 2 < argc) {
            o.boxKeysAt = std::atoi(argv[++i]);
            o.boxKeys = argv[++i];
        }
        else if (a == "--frames" && i + 1 < argc) o.frames = std::atoi(argv[++i]);
        else if (a == "--mouse-at" && i + 2 < argc) {
            o.mouseAtX = std::atoi(argv[++i]);
            o.mouseAtY = std::atoi(argv[++i]);
        }
        else if (a == "--headless") o.headless = true;
        else if (a == "--renderer" && i + 1 < argc) o.renderer = argv[++i];
        else if (a.rfind("--renderer=", 0) == 0) o.renderer = a.substr(11);
        else if (a == "--scene" && i + 1 < argc) o.scene = argv[++i];
        else if (a == "--events" && i + 1 < argc) o.events = argv[++i];
        else if (a == "--shotevery" && i + 2 < argc) {
            o.shotEvery = std::atoi(argv[++i]);
            o.shotDir = argv[++i];
        } else if (a == "--speed" && i + 1 < argc) o.speed = std::max(1, std::atoi(argv[++i]));
        else if (a == "--monkey" && i + 1 < argc) o.monkey = std::atoi(argv[++i]);
        else if (a == "--monkey-from" && i + 1 < argc) o.monkeyFrom = std::atoi(argv[++i]);
        else if (a == "--overlay" || a == "--overlay=labels") o.overlay = DebugOverlay::All;
        else if (a == "--overlay=all" || a == "--overlay=hidden") o.overlay = DebugOverlay::AllHidden;
        else if (a == "--overlay=outlines") o.overlay = DebugOverlay::Outlines;
        else if (a == "--overlay=off") o.overlay = DebugOverlay::Off;
        else if (a == "--esc-at" && i + 1 < argc) o.escAt = std::atoi(argv[++i]);
        else if (a == "--load-save-at" && i + 2 < argc) {
            o.loadSaveAt = std::atoi(argv[++i]);
            o.loadSaveZip = argv[++i];
        }
        else if (a == "--shot" && i + 2 < argc) {
            o.shotFrame = std::atoi(argv[++i]);
            o.shotFile = argv[++i];
        }
        else if (a == "--state-save" && i + 1 < argc) o.stateSave = argv[++i];
        else if (a == "--at-frame" && i + 1 < argc) o.stateSaveAt = std::atoi(argv[++i]);
        else if (a == "--state-load" && i + 1 < argc) o.stateLoad = argv[++i];
        else if (a == "--state-release-input") o.stateRelease = true;
        else if (a == "--state-load-at" && i + 2 < argc) {
            o.stateLoadAt = std::atoi(argv[++i]);
            o.stateLoadAtFile = argv[++i];
        }
        else if (a == "--state-keep-saves" && i + 1 < argc) o.stateKeepSaves = argv[++i];
        else if (a == "--pass-step" && i + 1 < argc) o.passStep = std::max(0, std::atoi(argv[++i]));
        else if (a == "--tas-record" && i + 1 < argc) o.tasRecord = argv[++i];
        else if (a == "--tas-play" && i + 1 < argc) o.tasPlay = argv[++i];
        else if (a == "--tas-bake" && i + 1 < argc) o.tasBake = argv[++i];
        else if (a == "--race-ghost" && i + 2 < argc) {
            o.raceGhostBlob = argv[++i];
            o.raceGhostPass = std::atoll(argv[++i]);
        }
        else if (a == "--tas-start-state" && i + 1 < argc) o.tasStartState = argv[++i];
        else if (a == "--tas-start-saves" && i + 1 < argc) o.tasStartSaves = argv[++i];
        else if (a == "--tas-prefix" && i + 1 < argc) o.tasPrefix = argv[++i];
        else if (a == "--tas-verify" && i + 1 < argc) o.tasVerify = argv[++i];
        else if (a == "--tas-verify-out" && i + 1 < argc) o.tasVerifyOut = argv[++i];
        else if (a == "--tas-export-events" && i + 1 < argc) o.tasExport = argv[++i];
        else if (a == "--tas-continue") o.tasContinue = true;
        else if (a == "--tas-enhanced") o.tasEnhanced = true;
        else if (a == "--tas-keys" && i + 1 < argc) o.tasKeys = argv[++i];
        else if (a == "--tas-no-verify") o.tasNoVerify = true;
        else if (a == "--tas-seed" && i + 1 < argc) o.tasSeed = std::atoll(argv[++i]);
        else if (a == "--tas-time" && i + 1 < argc) o.tasTime = std::atoll(argv[++i]);
    }
    return o;
}

// a disc image the game runs from (discid.h): picked in the launcher, or --data FILE.iso; "" the data folder's own
static std::string gDisc;

static std::string defaultSaveDir() {
#ifdef __EMSCRIPTEN__
    return webSaveDirOf(currentGame());
#else
    std::string s = desktopSaveDir(currentGame());
    // before save-<id> the folder was named after the game alone (never into a disc's own folder)
    if (gDisc.empty() && hostFsPath(s).is_absolute()) {
        std::string line = migrateSaveFolder(hostPathText(hostFsPath(s).parent_path().parent_path() / currentGame().key), s);
        if (!line.empty()) std::fprintf(stderr, "%s\n", line.c_str());
    }
    return s;
#endif
}

// data folder next to the executable, so the binary also runs without --data
static std::string defaultDataDir() {
#ifndef __EMSCRIPTEN__
    if (const char* base = SDL_GetBasePath()) {
        std::string d = fromSdlPath(base) + "data";
        if (std::filesystem::is_directory(hostFsPath(d))) return d;
    }
#endif
    return "data";
}

static void feedScripted(const std::string& events, int frame, engine::Runtime& rt, engine::Input& in) {
    size_t i = 0;
    while (i < events.size()) {
        size_t j = events.find(';', i);
        if (j == std::string::npos) j = events.size();
        std::string e = events.substr(i, j - i);
        i = j + 1;
        int f = std::atoi(e.c_str());
        if (f != frame) continue;
        size_t c1 = e.find(':');
        if (c1 == std::string::npos) continue;
        std::string rest = e.substr(c1 + 1);
        size_t c2 = rest.find(':');
        std::string what = rest.substr(0, c2);
        std::string arg = c2 == std::string::npos ? "" : rest.substr(c2 + 1);
        if (what == "move") {
            int x = std::atoi(arg.c_str());
            size_t comma = arg.find(',');
            int y = comma == std::string::npos ? 0 : std::atoi(arg.c_str() + comma + 1);
            in.mouseMoved(x, y);
        } else if (what == "down") in.mouseButton(0, true);
        else if (what == "up") in.mouseButton(0, false);
        else if (what == "dblclk") in.postLButtonDblClk(in.mouseX(), in.mouseY());
        else if (what == "key") in.key(std::atoi(arg.c_str()), true);
        else if (what == "keyup") in.key(std::atoi(arg.c_str()), false);
        // a variable the current scene sees given this text, no signal (the page's bloomoo_setvar), and a goto of the
        // current episode (bloomoo_goto): "F:var:SGAMEDIFFICULTY=CHEAT;F:goto:DOROZKA"
        else if (what == "var") {
            size_t eq = arg.find('=');
            if (auto* sc = rt.currentScene(); sc && eq != std::string::npos)
                if (auto* v = dynamic_cast<objects::Variable*>(sc->getVariable(arg.substr(0, eq)))) v->setRaw(script::Value::ofStr(arg.substr(eq + 1)));
        } else if (what == "goto") {
            if (auto* ep = rt.currentEpisode()) ep->gotoScene(arg);
        }
        else if (what == "moveto") {
            // the middle of the topmost graphic that answers to this name (an object, or a
            // class instance holding it), for scripted checks
            const gfx::Canvas::Item* best = nullptr;
            for (auto& it : rt.canvas().items()) {
                if (!it.d->isVisible() || !rt.currentScene() || it.d->boundingBox().empty()) continue;
                if (objects::graphicsObjectName(rt.currentScene(), it.d, true) != arg) continue;
                if (!best || best->priority <= it.priority) best = &it;
            }
            if (best) {
                gfx::Rect r = best->d->boundingBox();
                in.mouseMoved((r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2);
                std::fprintf(stderr, "moveto %s at %d,%d\n", arg.c_str(), (r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2);
            }
        }
    }
}

// a click somewhere every few frames, now and then a drag or a key
static void feedMonkey(uint32_t& seed, int frame, engine::Input& in) {
    auto rnd = [&](int n) {
        seed = seed * 1103515245u + 12345u;
        return (int)((seed >> 16) % (uint32_t)n);
    };
    static int x = 400, y = 300;
    int phase = frame % 8;
    if (phase == 0) {
        x = rnd(800);
        y = rnd(600);
        in.mouseMoved(x, y);
    } else if (phase == 2) in.mouseButton(0, true);
    else if (phase == 4 && rnd(4) == 0) in.mouseMoved(std::clamp(x + rnd(200) - 100, 0, 799), std::clamp(y + rnd(200) - 100, 0, 599));
    else if (phase == 5) in.mouseButton(0, false);
    else if (phase == 6 && rnd(40) == 0) {
        static const int keys[] = {28, 57, 200, 203, 205, 208, 28};  // enter, space, arrows (no esc: it quits to the menu)
        int k = keys[rnd(7)];
        in.key(k, true);
        in.key(k, false);
    }
}

#ifdef __EMSCRIPTEN__
// one game frame per browser refresh: the loop gives control back until the next animation
// frame (sdl's own swap-time yield is switched off, it only waited on a 0 ms timeout)
// the page holds the sound while it is hidden (web/index.html): the browser keeps pulling
// samples even when the game gets no frames, so the mixer itself must stop
static bloomoo::audio::Mixer* gWebMixer = nullptr;
// the page's hold and the debug menu's (debugmenu.h), either holds the sound
static bool gPageAudioHold = false, gMenuAudioHold = false, gTasAudioHold = false;
extern "C" EMSCRIPTEN_KEEPALIVE void bloomoo_audio_hold(int on) {
    gPageAudioHold = on != 0;
    if (gWebMixer) gWebMixer->setHeld(gPageAudioHold || gMenuAudioHold || gTasAudioHold);
}
// the page's memory line: bytes malloc hands out now, the top of the heap, the scene
// the page's tas tools (web/index.html tasOpen, saves.js): a movie written into the file system to play, a row asked for
extern "C" EMSCRIPTEN_KEEPALIVE void bloomoo_tas_drop(const char* path) { platform::tas::webDrop() = path ? path : ""; }
// the next drop's movie with enhanced forced (shift held on the click or the drop that picked it), before each drop
extern "C" EMSCRIPTEN_KEEPALIVE void bloomoo_tas_enhanced(int on) { platform::tas::webDropEnhanced() = on != 0; }
extern "C" EMSCRIPTEN_KEEPALIVE void bloomoo_tas_ask(const char* what) { platform::tas::webAsk() = what ? what : ""; }
// the checks (tests/web/tas_e2e.js): the passes' check lines so far, and the movie's length; "" with no tas running
extern "C" EMSCRIPTEN_KEEPALIVE const char* bloomoo_tas_checks() {
    static std::string t;
    t.clear();
    if (auto* S = platform::tas::session()) {
        t = std::to_string(S->movie.length) + "\n";
        for (auto& c : S->checks) t += c + "\n";
    }
    return t.c_str();
}
extern "C" EMSCRIPTEN_KEEPALIVE double bloomoo_mem_used() { return (double)mallinfo().uordblks; }
extern "C" EMSCRIPTEN_KEEPALIVE double bloomoo_mem_top() { return (double)(uintptr_t)sbrk(0); }
extern "C" EMSCRIPTEN_KEEPALIVE double bloomoo_audio_mixed() { return gWebMixer ? (double)gWebMixer->mixedFrames() : 0; }
// hiddenMs > 0 (background pause off): a hidden page draws no frames, so it waits that long on the page's
// worker timer instead (Module.hiddenTick, web/index.html; the page's own timers are throttled to one a second
// or less there), also when the page goes hidden while the frame is awaited
EM_ASYNC_JS(void, waitForBrowserFrame, (int hiddenMs), {
    await new Promise(function (r) {
        var done = false;
        var go = function () {
            if (done) return;
            done = true;
            document.removeEventListener('visibilitychange', seen);
            r();
        };
        var tick = function () { if (Module.hiddenTick) Module.hiddenTick(hiddenMs, go); else setTimeout(go, hiddenMs); };
        var seen = function () { if (document.hidden) tick(); };
        if (hiddenMs > 0 && document.hidden) { tick(); return; }
        requestAnimationFrame(go);
        if (hiddenMs > 0) document.addEventListener('visibilitychange', seen);
    });
});
// the game goes on in a hidden page: background pause off (settings.h pauseUnfocused)
static int hiddenFrameMs() { return platform::settings().pauseUnfocused ? 0 : kInactiveSleepMs; }
// the 100 ms the page's save box holds the game a frame (nemo.exe's Sleep(100) out of focus), ended early by the box's
// load of a state (Module.wakeEngine, web/saves.js semLoadShown, in the tap on "load"): 1 when so
EM_ASYNC_JS(int, boxSleep, (int ms), {
    return await new Promise(function (r) {
        var t = setTimeout(function () { Module.wakeEngine = null; r(0); }, ms);
        Module.wakeEngine = function () { clearTimeout(t); Module.wakeEngine = null; r(1); };
    });
});
// on after the next frame is drawn (a hidden page draws none: at once)
EM_ASYNC_JS(void, afterPaint, (), {
    await new Promise(function (r) { if (document.hidden) setTimeout(r, 0); else requestAnimationFrame(function () { setTimeout(r, 0); }); });
});

// the running game, for the page's reads below (the checks, the debug texts)
static engine::Runtime* gRuntime = nullptr;
extern "C" EMSCRIPTEN_KEEPALIVE int bloomoo_held() { return gRuntime && gRuntime->held() ? 1 : 0; }

extern "C" EMSCRIPTEN_KEEPALIVE const char* bloomoo_scene() {
    static std::string name;
    name = gRuntime && gRuntime->currentScene() ? gRuntime->currentScene()->name() : "-";
    return name.c_str();
}
// the board (plansza) the scene shows, for the page's debug texts (platform/board.h): "-" without one
extern "C" EMSCRIPTEN_KEEPALIVE const char* bloomoo_board() {
    static std::string name;
    name = platform::currentBoard();
    if (name.empty()) name = "-";
    return name.c_str();
}
// the touch screen's keys (web/joystick.js), reaching the game as a keyboard's do: the stick's and the buttons'
// apart, each a source of its own (keymerge.h)
struct PageKey { int code; bool down; KeySource src; };
static std::vector<PageKey> gPageKeys;
// the sound out on the web: an audio worklet mixes on its own, off the page's thread, with the mixer's own code
// (web/audioout.js), so a busy page (a load) goes on sounding as the original's directsound does. it gets the
// voices as they are, to take over at a frame number a little ahead on the context's 44.1 khz clock, each time
// anything that is heard changes, and the decoded sound as it comes. the voices here move on with that clock too
// (what the game reads of them), mixed and dropped
void webAudio(audio::Mixer& mixer) {
    // a state takes over this far after the audio clock's now: a few render quanta, so a sound starts
    // within ms of the pass that played it (one that gets there late is mixed on, never heard twice)
    static const int kAhead = 256;
    static double realAt = -1;
    static uint64_t gen = ~0ull;
    static std::vector<int16_t> buf;
    // what the worklet has of each sound: frames sent, by the sound's id there
    struct Sent { int id; size_t frames; };
    static std::map<const audio::Pcm*, Sent> sent;
    static int nextPcm = 1;
    double now = EM_ASM_DOUBLE({ return Module.audioOutNow ? Module.audioOutNow() : -1; });
    if (now < 0) {
        realAt = -1;
        return;
    }
    auto discard = [&](int frames) {
        buf.resize((size_t)frames * 2);
        mixer.mix(buf.data(), frames);
    };
    if (realAt < 0 || EM_ASM_INT({ return Module.audioOutFresh ? 1 : 0; })) {
        // a new worklet (or one cleared on the way back from the background) has nothing
        EM_ASM({ Module.audioOutFresh = 0; });
        sent.clear();
        realAt = now + kAhead;
        gen = ~0ull;
    } else if (realAt < now) {
        // at most a second of it, as the passes owe no more (engine::PassPacer): a page the system froze while
        // its audio clock ran comes back without a burst of mixing
        double behind = std::min(now - realAt, 44100.0);
        while (behind > 0) {
            int k = (int)std::min(behind, 44100.0);
            discard(k);
            behind -= k;
        }
        realAt = now;
    }
    if (realAt < now + kAhead) {
        discard((int)(now + kAhead - realAt));
        realAt = now + kAhead;
    }
    auto snap = mixer.snapshot();
    // what the worklet plays of a voice: its sound, or for a music ring the file behind it
    auto heard = [](const audio::Mixer::Voice& v) { return v.pcm->stream ? v.pcm->stream.get() : v.pcm.get(); };
    // the sound as far as it is decoded
    for (auto& [vid, v] : snap->voices) {
        const audio::Pcm* p = heard(v);
        auto it = sent.find(p);
        if (it == sent.end()) it = sent.emplace(p, Sent{nextPcm++, 0}).first;
        size_t ready = p->readyFrames();
        if (ready > it->second.frames) {
            size_t from = it->second.frames;
            EM_ASM({ Module.audioOutPcm($0, $1, $2, $3, HEAP16.subarray($4 >> 1, ($4 >> 1) + $5)); }, it->second.id,
                   p->channels, (double)p->frames(), (double)from, p->samples.data() + from * p->channels,
                   (int)((ready - from) * p->channels));
            it->second.frames = ready;
        }
    }
    if (mixer.generation() == gen) return;
    gen = mixer.generation();
    // id, pos, step, gl, gr, loop, paused, grainPos, the voice's id, and whether the worklet keeps its own
    // place once it plays it (a music file: the ring's place after a load lags what was heard)
    std::vector<double> d;
    d.reserve(snap->voices.size() * 10);
    for (auto& [vid, v] : snap->voices) {
        double pos = v.pos, grain = v.grainPos;
        bool loop = v.loop;
        if (const audio::Pcm* r = v.pcm.get(); r->stream && !r->streamAt.empty()) {
            // a ring frame to the file's frame it holds; silence there is the file's end
            size_t n = r->streamAt.size();
            auto at = [&](double x) {
                if (x < 0) return x;
                int32_t f = r->streamAt[(size_t)x % n];
                return f < 0 ? (double)r->stream->frames() : f + (x - std::floor(x));
            };
            pos = at(pos);
            grain = at(grain);
            loop = r->streamLoop;
        }
        d.insert(d.end(), {(double)sent[heard(v)].id, pos, v.step, (double)v.gl, (double)v.gr, loop ? 1.0 : 0.0,
                           v.paused ? 1.0 : 0.0, grain, (double)vid, v.pcm->stream ? 1.0 : 0.0});
    }
    EM_ASM({ Module.audioOutState($0, $1, $2, $3, $4, HEAPF64.subarray($5 >> 3, ($5 >> 3) + $6)); }, realAt, snap->grainPhase,
           snap->speed, (double)snap->gain, snap->silent ? 1 : 0, d.data(), (int)d.size());
    // sounds no voice plays any more are dropped there next time they are sent anew
    for (auto it = sent.begin(); it != sent.end();) {
        bool used = false;
        for (auto& [vid, v] : snap->voices) used = used || heard(v) == it->first;
        if (!used) {
            EM_ASM({ Module.audioOutDrop($0); }, it->second.id);
            it = sent.erase(it);
        } else ++it;
    }
}
// source: a KeySource, the page's stick or its buttons; the keyboard for a key the checks send
extern "C" EMSCRIPTEN_KEEPALIVE void bloomoo_key(int code, int down, int source) {
    if (source < 0 || source >= (int)KeySource::Count) source = 0;
    gPageKeys.push_back({code, down != 0, (KeySource)source});
}
// the page's tests (tests/web/stalls_e2e.js --scenes): a GOTO of the current episode to this scene, as a script's
// would be, between two frames (the preload harness enters each scene from the scene that links to it)
static std::string gPageGoto;
extern "C" EMSCRIPTEN_KEEPALIVE void bloomoo_goto(const char* scene) { gPageGoto = scene ? scene : ""; }
// the page's tests (tests/web/joystick_e2e.js): a variable the current scene sees given this text, no signal, before
// the frame's goto (a save's value, as menusloty.cnv's SGAMEDIFFICULTY^SET(GSAVE^GGET(...)) would give it)
static std::vector<std::pair<std::string, std::string>> gPageVars;
extern "C" EMSCRIPTEN_KEEPALIVE void bloomoo_setvar(const char* name, const char* text) { gPageVars.push_back({name ? name : "", text ? text : ""}); }
// fingers on the page's controls the page hands over for the two finger joystick (web/joystick.js): 0 down,
// 1 move, 2 up, as parts of the canvas. their ids are apart from the canvas's own
struct PageFinger { int kind, id; float x, y; };
static std::vector<PageFinger> gPageFingers;
extern "C" EMSCRIPTEN_KEEPALIVE void bloomoo_finger(int kind, int id, float x, float y) { gPageFingers.push_back({kind, id, x, y}); }
// the ring round the on screen stick gives way to a clickable thing there, and to a scene's own touch key
extern "C" EMSCRIPTEN_KEEPALIVE int bloomoo_ring_wants(float x, float y) {
    if (!gRuntime || !gRuntime->currentScene()) return 0;
    if (gRuntime->input().findAt(gRuntime->canvas(), (int)x, (int)y)) return 1;
    auto key = engine::game().touchHoldKey;
    return key && key(gRuntime->currentScene()->name()) ? 1 : 0;
}
// for the checks (tests/web/touchfast_e2e.js): a variable of the current scene as a number, -99999 when there is none
extern "C" EMSCRIPTEN_KEEPALIVE int bloomoo_var_int(const char* name) {
    auto* sc = gRuntime ? gRuntime->currentScene() : nullptr;
    auto* v = sc && name ? dynamic_cast<objects::Variable*>(sc->getVariable(name)) : nullptr;
    return v ? v->value().toInt() : -99999;
}
// for the checks (tests/web/magictap_e2e.js): an ARRAY of the current scene's element at i set to a number, as a
// script's CHANGEAT would leave it (no signal); false without such an array or element
extern "C" EMSCRIPTEN_KEEPALIVE int bloomoo_array_set(const char* name, int i, double v) {
    auto* sc = gRuntime ? gRuntime->currentScene() : nullptr;
    auto* a = sc && name ? dynamic_cast<objects::Array*>(sc->getObject(name)) : nullptr;
    if (!a || !a->valid(i)) return 0;
    a->items[(size_t)i] = script::Value::ofDbl(v);
    return 1;
}
extern "C" EMSCRIPTEN_KEEPALIVE int bloomoo_mouse_at() { return gRuntime ? gRuntime->input().mouseX() * 65536 + gRuntime->input().mouseY() : -1; }
// for the checks (tests/web/launcher_e2e.js pointerKept): the game's own hand, the box of the small thing drawn on
// top, its top left as x * 65536 + y; -1 when the top thing is not small
extern "C" EMSCRIPTEN_KEEPALIVE int bloomoo_hand_at() {
    gfx::Rect r;
    if (!gRuntime || !gRuntime->canvas().handBox(r)) return -1;
    return r.x0 * 65536 + r.y0;
}
// for the checks (tests/web/launcher_e2e.js outroPointerKept): the middle of a shown graphic of the current scene by its
// script name, "CLASSOBJ|NAME" for one of a class instance, as x * 65536 + y; -1 when there is none or it is hidden
extern "C" EMSCRIPTEN_KEEPALIVE int bloomoo_object_at(const char* path) {
    if (!gRuntime || !gRuntime->currentScene()) return -1;
    objects::Container* c = gRuntime->currentScene();
    std::string name = path;
    if (auto bar = name.find('|'); bar != std::string::npos) {
        c = dynamic_cast<objects::Container*>(c->getObject(name.substr(0, bar)));
        name = name.substr(bar + 1);
        if (!c) return -1;
    }
    gfx::Drawable* d = objects::graphicsObject(c, name);
    if (!d || !d->isVisible()) return -1;
    gfx::Rect r = d->boundingBox();
    if (r.empty()) return -1;
    return (r.x0 + r.x1) / 2 * 65536 + (r.y0 + r.y1) / 2;
}
// for the checks (tests/web/launcher_e2e.js tapAway, exitTaps): an ANIMO's or IMAGE's state by its script name as the current scene finds it
// (its parents too), "CLASSOBJ|NAME" for one of a class instance: "event frame image visible", the event by name, the
// frame in it and the image (GETEVENTNAME, GETCFRAMEINEVENT, GETFRAME); "" when there is none. reads only
extern "C" EMSCRIPTEN_KEEPALIVE const char* bloomoo_animo_state(const char* path) {
    static std::string out;
    out.clear();
    if (!gRuntime || !gRuntime->currentScene()) return "";
    objects::Container* c = gRuntime->currentScene();
    std::string name = path;
    if (auto bar = name.find('|'); bar != std::string::npos) {
        c = dynamic_cast<objects::Container*>(c->getObject(name.substr(0, bar)));
        name = name.substr(bar + 1);
        if (!c) return "";
    }
    // an IMAGE (a button's hover graphic): "- 0 0 visible"
    if (auto* im = dynamic_cast<objects::Image*>(c->getObject(name))) {
        out = std::string("- 0 0 ") + (im->isVisible() ? "1" : "0");
        return out.c_str();
    }
    auto* a = dynamic_cast<objects::Animo*>(c->getObject(name));
    if (!a || !a->loaded()) return "";
    out = a->eventName(-1) + " " + std::to_string(a->frame) + " " + std::to_string(a->image) + " " + (a->isVisible() ? "1" : "0");
    return out.c_str();
}
// for the checks (tests/web/launcher_e2e.js tapAway): the hotspots, a line each: the button's name ("-" for another
// kind), enabled, focused, its box (the graphic's when bound, else the rect). reads only
extern "C" EMSCRIPTEN_KEEPALIVE const char* bloomoo_hotspots() {
    static std::string out;
    out.clear();
    if (!gRuntime) return "";
    for (engine::HotSpot* h : gRuntime->input().hotSpots()) {
        auto* b = dynamic_cast<objects::Button*>(h);
        gfx::Rect r = h->gfx ? h->gfx->boundingBox() : h->rect;
        out += (b ? b->name() : std::string("-")) + " " + (h->enabled ? "1" : "0") + " " + (h->focused ? "1" : "0") + " " +
               std::to_string(r.x0) + "," + std::to_string(r.y0) + "," + std::to_string(r.x1) + "," + std::to_string(r.y1) + "\n";
    }
    return out.c_str();
}
extern "C" EMSCRIPTEN_KEEPALIVE double bloomoo_heap_top() { return (double)(uintptr_t)sbrk(0); }
// for the checks (tests/web/launcher_e2e.js, semstate_e2e.js): the state as text (engine/statehash.h stateText), the
// mixer's voices among it
extern "C" EMSCRIPTEN_KEEPALIVE const char* bloomoo_state_text() {
    static std::string t;
    t = gRuntime ? engine::stateText(*gRuntime) : "";
    return t.c_str();
}
// for the state checks (tests/web/launcher_e2e.js stateMusic): the unit's music name, the stream's file, whether
// it plays, where its reader is, its ring's frames and the ring's voice
extern "C" EMSCRIPTEN_KEEPALIVE const char* bloomoo_music() {
    static std::string t;
    t.clear();
    if (!gRuntime) return "";
    engine::MusicStream* m = gRuntime->musicStream();
    t = gRuntime->lastMusic + "|" + gRuntime->musicName() + "|" + (m && m->isPlaying() ? "1" : "0") + "|" +
        std::to_string(m ? m->sourcePos() : 0) + "|" + std::to_string(m ? m->bufferFrames() : 0) + "|" +
        std::to_string(m ? m->voice() : 0);
    return t.c_str();
}
#endif

// which game to run: the one named, the only one there is, or what the launcher window gives.
// null: nothing to run (`why` says, empty when the launcher was simply closed)
// BLOOMOO_TRACECURSOR (the web page: ?tracecursor): the drawn cursor's shape changes and the gestures, for checks
static bool traceCursorOn() {
    if (std::getenv("BLOOMOO_TRACECURSOR")) return true;
#ifdef __EMSCRIPTEN__
    // the node build (tools/webdiff.sh) has no location
    return EM_ASM_INT({ return typeof location !== 'undefined' && location.search.indexOf('tracecursor') >= 0 ? 1 : 0; }) != 0;
#else
    return false;
#endif
}

#if defined(__EMSCRIPTEN__) && !defined(BLOOMOO_WEB_RAWFS)
// a run of the page's disc (web/disc.js): its saves' store as the desktop's folder (discid.h saveTag), worked out
// before the page hears of the game, whose save box (web/saves.js) reads Module.discRun then; no disc: none
static void webDiscSaves(const Game& g) {
    setDiscSaveTag(std::string(), std::string());
    if (gDisc.empty()) {
        EM_ASM({ delete Module.discRun; });
        return;
    }
    std::string why, tag;
    iso::Image img;
    auto src = iso::openFile(gDisc, why);
    const bool opened = src && img.open(std::move(src), why);
    discid::Result r;
    if (opened) {
        r = discid::identify(discid::ofImage(img));
        tag = discid::saveTag(r, g.key);
    }
    else std::fprintf(stderr, "disc %s: %s\n", gDisc.c_str(), why.c_str());
    setDiscSaveTag(g.key, tag);
    std::fprintf(stderr, "disc %s on %s: saves %s\n", gDisc.c_str(), g.key.c_str(),
                 tag.empty() ? "shared with the packed game" : ("in their own store (" + tag + ")").c_str());
    EM_ASM({ Module.discRun = ({ path: UTF8ToString($0), port: UTF8ToString($1), save: UTF8ToString($2), store: UTF8ToString($3) }); },
           gDisc.c_str(), g.key.c_str(), webSaveDirOf(g).c_str(), webStateStore(g).c_str());
    // its game's files kept for the next visit, when the browser has room (web/disc.js keep, discid.h keptFiles)
    if (opened) iso::keepOnPage(gDisc, discid::keptFiles(img, r), false, discid::keptKey(r), discid::keptLabel(r));
}
#endif

// the launcher's tas rows and drops (gamepicker.h PickerOptions::onTas): the game starts into that tas
static void tasFromLauncher(const std::string& mode, const std::string& path, const std::string& game, bool enhanced);
static const Game* chooseGame(const Options& opt, Video& video, audio::Mixer& mixer, const LaunchOptions& launch, Pointers& pointers, DebugOverlay& overlay, int& pickX, int& pickY, formats::Bitmap& pickHand, int& pickHandX, int& pickHandY, bool& pickHandDrawn, gfx::Surface& pickBlack, std::string& why, std::string& stateZip) {
    if (!opt.game.empty()) {
        const Game* g = findGame(opt.game);
        if (!g || !g->built) why = "this build has no game called " + opt.game;
#ifndef __EMSCRIPTEN__
        // --data FILE.iso --game KEY: the disc on that port, its saves where a disc's go
        std::error_code ec;
        if (g && g->built && std::filesystem::is_regular_file(hostFsPath(opt.data), ec)) gDisc = opt.data;
#elif !defined(BLOOMOO_WEB_RAWFS)
        // the page's disc game started again (a load of saves): the page hands the disc back as --data
        if (g && g->built && iso::isWebDisc(opt.data)) gDisc = opt.data;
        if (g && g->built) webDiscSaves(*g);
#endif
        return g && g->built ? g : nullptr;
    }
#ifdef __EMSCRIPTEN__
    // the page says which when the url does (web/launcher.js)
    auto list = builtGames();
    if (list.size() == 1 || opt.headless) return list.front();
    // picked on the page's copy of the launcher while the last game went: no launcher, that game
    if (const Game* g = pickedOnPage(list)) {
        EM_ASM({ if (Module.gameChosen) Module.gameChosen(UTF8ToString($0)); }, g->key.c_str());
        return g;
    }
#else
    // --data FILE.iso: the disc identified (discid.h) and run on the port --game names, else the best one for it (the
    // launcher's pane asks; here the command line has the say)
    {
        std::error_code ec;
        if (std::filesystem::is_regular_file(hostFsPath(opt.data), ec)) {
            iso::Image img;
            auto src = iso::openFile(opt.data, why);
            if (!src || !img.open(std::move(src), why)) return nullptr;
            const discid::Result r = discid::identify(discid::ofImage(img));
            const std::string build = r.build ? discid::buildText(*r.build) : r.engine;
            std::fprintf(stderr, "disc %s: game %s (%.2f), engine %s%s, %zu ann files, best port %s\n", opt.data.c_str(),
                         r.game.empty() ? "?" : r.game.c_str(), r.score, build.empty() ? "unknown" : build.c_str(),
                         r.portBuild ? " (the port's)" : "", r.anns, r.best.empty() ? "-" : r.best.c_str());
            if (r.verdict == discid::Verdict::Unsupported) {
                why = "not supported: " + opt.data + " (no ann files; engine " + (build.empty() ? "unknown" : build) + ")";
                return nullptr;
            }
            // the command line's pick: --game, else the best port
            const std::string key = opt.game.empty() ? r.best : opt.game;
            const Game* g = findGame(key);
            if (!g || !g->built) {
                why = "this build has no game " + (key.empty() ? std::string("for this disc (give --game)") : key);
                return nullptr;
            }
            gDisc = opt.data;
            return g;
        }
    }
    auto list = gamesInData(opt.data);
    // a raw game folder as the data, or no data yet (the mount below reports that)
    if (list.empty()) {
        const Game* g = gameOfFolder(opt.data);
        return g ? g : &currentGame();
    }
    if (list.size() == 1 || (opt.headless && opt.launcherShot.empty())) return list.front();
#endif
    // the window the game goes on in: it opens now, and nothing about it changes when a game starts
    // BLOOMOO_HIDDENWINDOW: the window is made but never shown (checks of the real window on a desktop someone uses)
    if (!SDL_Init(SDL_INIT_VIDEO) || !video.open(launch.w, launch.h, "Reksio", std::getenv("BLOOMOO_HIDDENWINDOW") != nullptr)) {
        why = std::string("cannot open the window: ") + SDL_GetError();
        return nullptr;
    }
#ifndef __EMSCRIPTEN__
    // the launcher's title with the version, also on the window a game had before it came back (the game's own,
    // windowTitle, comes again when one starts). the page keeps its own title (web/index.html)
    SDL_SetWindowTitle(video.window(), launcherTitle().c_str());
#endif
#ifndef __EMSCRIPTEN__
    // "-fullscreen", or the last run ended fullscreen (settings.h)
    if (launch.fullscreen || platform::settings().fullscreen) video.setFullscreen(true);
    if (!launch.fullscreen && launch.noFrame) SDL_SetWindowBordered(video.window(), false);
#endif
    {
        PickerOptions po;
        po.dataRoot = opt.data;
#ifndef BLOOMOO_WEB_RAWFS
        po.disc = &gDisc;
#endif
        po.shotFile = opt.launcherShot;
        po.hoverInShot = opt.launcherHover;
        po.settingsOpen = opt.launcherSettings;
        po.menuOpen = opt.launcherMenu;
        po.discAtStart = opt.launcherDisc;
        po.dropAtStart = opt.launcherDrop;
        po.dropAnswer = opt.launcherDropAnswer;
        po.stateZip = &stateZip;
        po.pressKey = opt.launcherKey;
        // BLOOMOO_LAUNCHER_KEYS="right right return" (checks): pressed one a frame, a pick as a player's (the box's "exit
        // to launcher" then shows). taken out of the environment at once: the launcher that starts again after it has
        // none. BLOOMOO_LAUNCHER_FRAMES=N: the launcher closes after N frames with nothing picked
        if (const char* k = std::getenv("BLOOMOO_LAUNCHER_KEYS")) {
            std::string all = k, one;
            for (size_t i = 0; i <= all.size(); i++) {
                if (i < all.size() && all[i] != ' ') {
                    one += all[i];
                    continue;
                }
                if (one.empty()) continue;
                const SDL_Keycode c = one == "left" ? SDLK_LEFT : one == "right" ? SDLK_RIGHT : one == "up" ? SDLK_UP : one == "down" ? SDLK_DOWN
                                    : one == "return" ? SDLK_RETURN : one == "escape" ? SDLK_ESCAPE : one == "space" ? SDLK_SPACE : SDLK_UNKNOWN;
                if (c == SDLK_UNKNOWN) std::fprintf(stderr, "BLOOMOO_LAUNCHER_KEYS: no key %s\n", one.c_str());
                else po.keys.push_back(c);
                one.clear();
            }
#ifdef _WIN32
            _putenv_s("BLOOMOO_LAUNCHER_KEYS", "");
#else
            unsetenv("BLOOMOO_LAUNCHER_KEYS");
#endif
        }
        if (const char* n = std::getenv("BLOOMOO_LAUNCHER_FRAMES")) po.closeAfterFrames = std::atoi(n);
        po.pointers = &pointers;
        po.overlay = &overlay;
        po.pickX = &pickX;
        po.pickY = &pickY;
        po.pickHand = &pickHand;
        po.pickHandX = &pickHandX;
        po.pickHandY = &pickHandY;
        po.pickHandDrawn = &pickHandDrawn;
        po.onTas = tasFromLauncher;
#ifdef __EMSCRIPTEN__
        // the page keeps the last game's mouse across instances
        po.startX = EM_ASM_INT({ return Module.lastMouse ? Module.lastMouse[0] : -1; });
        po.startY = EM_ASM_INT({ return Module.lastMouse ? Module.lastMouse[1] : -1; });
        EM_ASM({ delete Module.lastMouse; });
#endif
#ifdef __EMSCRIPTEN__
        po.nextFrame = [] { waitForBrowserFrame(0); };
#endif
        const Game* g = pickGame(video, mixer, list, po);
        video.traceWindow("launcher done:");
        // a strict stop in the game goes back to the launcher (strictstop.h); a check's pick (--launcher-key, a drop
        // answered by itself) would only pick the same game again
        if (g && !opt.launcherKey && opt.launcherDropAnswer.empty() && opt.launcherDisc.empty()) setStrictStopToLauncher(true);
#ifdef __EMSCRIPTEN__
        // the launcher's picture goes in the same task the page learns of the pick, the hand stays: the black
        // until the game's first real picture is drawn here, in the canvas, the page only puts its text over it
        if (g && pickX >= 0) {
            pickBlack.resize(800, 600);
            if (pickHandDrawn) gfx::blit(pickBlack, pickHand, pickX + pickHandX, pickY + pickHandY, 255);
            video.present(pickBlack);
        }
#ifndef BLOOMOO_WEB_RAWFS
        if (g) webDiscSaves(*g);
#endif
        if (g) EM_ASM({ if (Module.gameChosen) Module.gameChosen(UTF8ToString($0)); }, g->key.c_str());
#endif
        return g;
    }
}

static bool gGameEnded = false;
// the desktop box's load of saves (gamebox.h): written again once the game is gone, what it wrote on its way out
// under them
static std::string gSavesAfterDir;
static std::vector<savezip::File> gSavesAfter;
// a tas run asked for from the box, the tas menu, the launcher or a drop: the game starts again into it.
// mode "start" (record from power-on), "here" (record from the state in blob), "play" (the movie at path)
struct TasAsk {
    std::string mode, path, blob, game;
    bool enhanced = false;  // a playback with enhanced mode forced (shift held on its row)
};
static std::optional<TasAsk> gTasAsk;
static void tasFromLauncher(const std::string& mode, const std::string& path, const std::string& game, bool enhanced) {
    gTasAsk = TasAsk{mode, path, "", game, enhanced};
}
// a tas session to end once the running game has (a stop, another tas asked for): runMain, before the next start
static bool gTasEndPending = false;
// a playback handed to the player:
// the game starts again from the state of
// that pass as a game without a tas, its save folder the tas's own (never the player's real one), which stays until
// the process ends
static std::string gLiveSaveDir, gLiveTempDir;
// the race's ghost (tasrace.h), this program's own path to start it with
static std::unique_ptr<platform::tas::Ghost> gGhost;
// a race's retry: the ghost started again once the player's game has started again from the race's state (a game
// ending ends sdl, which a process started before it would not outlive)
static bool gRaceGhostDue = false;
static std::string gExePath;
// the command line's --tas-* were taken by the first run: a game started again later (after a tas was stopped) is a
// game without one
static bool gTasArgvTaken = false;
// the movie's folder, beside the states (tilemenu.h desktopStateDir): tas-<game>/<game>-tas-YYYY-MM-DD_HH-MM-SS.tas
static std::string tasMoviePath(const Game& g, const std::string& saveDir) {
    const std::filesystem::path dir = hostFsPath(stateslots::tasDir(g, saveDir));
    std::error_code ec;
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char b[64];
    std::strftime(b, sizeof b, "-tas-%Y-%m-%d_%H-%M-%S", &tm);
    std::filesystem::path p = dir / (g.key + b + ".tas");
    for (int n = 2; std::filesystem::exists(p, ec); n++) p = dir / (g.key + b + "_" + std::to_string(n) + ".tas");
    return hostPathText(p);
}
// the session ends: the movie written (recording), the checks, its temp folder gone
static void tasEnd() {
    auto*& sp = platform::tas::session();
    if (gGhost) gGhost->stop();
    if (!sp) return;
    std::string why;
    if (sp->mode == platform::tas::Session::Record && !sp->path.empty()) {
        if (sp->writeMovie(platform::tas::wallSeconds(), why)) std::fprintf(stderr, "tas: wrote %s (%lld passes, %llu rerecords)\n", sp->path.c_str(), (long long)sp->movie.length, (unsigned long long)sp->movie.rerecords);
        else std::fprintf(stderr, "tas: %s\n", why.c_str());
    }
    sp->writeChecks();
    std::error_code ec;
    if (!sp->tempDir.empty()) std::filesystem::remove_all(hostFsPath(sp->tempDir), ec);
    delete sp;
    sp = nullptr;
}
// a tas relaunch (platform/tas.h Session::relaunching): the game ended as a player quits it and starts again from
// power-on, its save folder kept; the loop's frame and the clocks go on from where the quit left them (the pass clock
// and the system's GetTickCount run on over a real relaunch)
struct TasRelaunch {
    bool on = false;
    int frame = 0;
    uint32_t fixedClock = 0, gameClock = 0;
};
static TasRelaunch gTasRelaunch;
// a tas load's save folder (platform/tas.h Point), put back once the game ended, before it starts again
static bool gTasSavesPending = false;
static std::vector<savezip::File> gTasSavesAfter;
// and the game starts again in the same window (runMain), as the page's starts again in the same page
static std::string gRestartGame;
// the desktop box's "exit to launcher" (gamebox.h): once the game has ended, the launcher starts again (runMain)
[[maybe_unused]] static bool gToLauncherAfter = false;
static std::unique_ptr<Video> gVideo;
// the settings a load of all data wrote, the same way (gamebox.h settingsAfter)
static std::optional<Settings> gSettingsAfter;
// and the loaded zip's play record of the game (savezip.h GamePlay): over what the ending game's play clock wrote
static std::string gPlayAfterGame;
static savezip::GamePlay gPlayAfter;
// and its state slots, into that game's state folder
static std::string gStatesAfterDir;
static savezip::GameStates gStatesAfter;
[[maybe_unused]] static void setSavesAfterGame(const std::string& dir, const std::vector<savezip::File>& files,
                                               const std::optional<Settings>& settingsAfter = std::nullopt) {
    gSavesAfterDir = dir;
    gSavesAfter = files;
    gSettingsAfter = settingsAfter;
}

// a state the box or the page loads (not the command line's): the game that starts from it shows its first picture
// darkened with the state's cursor over it (composeLoading)
static bool gLoadDimNext = false;
// any state the box or the page loaded: the checks' picture of the started game's first frame (BLOOMOO_LOADSHOT)
static bool gLoadShotNext = false;
// a game started from a state the box or the page loaded: the pointer was there before it (the cursor shown over the
// load's dim hands over to the game's own on its first picture, which draws it at once)
static bool gStartedFromLoad = false;
// a save state on its way in: read and checked (state::open), waiting for the game to start from it. set by
// --state-load before the first start, by --state-load-at for the start after the running game ended
static std::unique_ptr<engine::state::Opened> gStateToLoad;
static bool gStateLoadTried = false;
// a state loaded into the running game: the pictures that game had decoded, taken as it ended, for the game that starts
// from the state when it is of the same scene (Resources::keepImgs). anything else drops them at the next start
static struct {
    std::string episode, scene;
    engine::Resources::KeptImgs imgs;
    // the canvas's background surface, moved out as the scene ends (Canvas::keepBkg)
    gfx::KeptBackground bkg;
} gKeptPictures;
// where a state's load spends its time, step by step (engine/state/savestate.h timeMark): BLOOMOO_LOADTIME=1 writes
// "loadtime: STEP MS" (ms of the process's steady clock) on stderr; the page's checks set Module.loadTimes = [] and
// get [STEP, performance.now()] pushed
static bool gLoadTiming = false;  // a load on its way, from the request to the first picture after it
static void loadMark(const char* what) {
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (Module.loadTimes) Module.loadTimes.push([UTF8ToString($0), performance.now()]); }, what);
#else
    static const bool on = std::getenv("BLOOMOO_LOADTIME") != nullptr;
    static const auto t0 = std::chrono::steady_clock::now();
    if (on) std::fprintf(stderr, "loadtime: %s %.2f\n", what, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
#endif
}
// what a refused state ends the run with (tools/stateroundtrip.py lists what is missing by them)
static int stateExit(const engine::state::Ctx& c, const char* what) {
    std::fprintf(stderr, "state: %s refused: %s\n", what, c.why.text.c_str());
    for (auto& m : c.missing) std::fprintf(stderr, "state: not yet serialized: %s\n", m.c_str());
    return c.why.kind == engine::state::Refusal::NotSerialized ? kStateExitNotSerialized : kStateExitRefused;
}
static int stateExit(const engine::state::Refusal& why, const char* what) {
    std::fprintf(stderr, "state: %s refused: %s\n", what, why.text.c_str());
    return kStateExitRefused;
}
static int gExitCode = 0;

#ifndef __EMSCRIPTEN__
// the lock's sdl (mousekeep.h PointerLock). moves: the system's pointer is the window's to move (not a hidden window's
// checks, whose pointer is the desktop's): sdl's point kept with it, the pointer parked by a global warp
static PointerLock::Ops sdlLockOps(SDL_Window* w, bool moves) {
    PointerLock::Ops o;
    o.relative = [w](bool on) { return w && SDL_SetWindowRelativeMouseMode(w, on); };
    if (moves) {
        o.warp = [w](float x, float y) {
            if (w) SDL_WarpMouseInWindow(w, x, y);
        };
        o.park = [w](float x, float y) {
            int wx = 0, wy = 0;
            if (w && SDL_GetWindowPosition(w, &wx, &wy)) SDL_WarpMouseGlobal((float)wx + x, (float)wy + y);
        };
    }
    o.visible = [] { return SDL_CursorVisible(); };
    o.hide = [] { SDL_HideCursor(); };
    o.show = [] { SDL_ShowCursor(); };
    o.now = [] { return SDL_GetTicksNS(); };
    return o;
}
#endif
// the tas tools' session, made by the first run that asks for one (--tas-record / --tas-play) and kept by the runs
// after it (a game started again from a slot's state): the movie, the run's own save folder, the start. 0 or the
// run's exit code
static int tasSetup(Options& opt, std::string& stateZip) {
    namespace tas = platform::tas;
    if (gTasArgvTaken && !tas::session()) {
        // the command line's tas was had: only an ask starts another
        opt.tasRecord.clear(), opt.tasPlay.clear(), opt.tasStartState.clear(), opt.tasPrefix.clear(), opt.tasKeys.clear();
        opt.tasVerify.clear(), opt.tasVerifyOut.clear(), opt.tasExport.clear(), opt.tasContinue = false, opt.tasEnhanced = false;
    }
    if (gTasAsk && !tas::session()) {
        const TasAsk a = *gTasAsk;
        gTasAsk.reset();
        opt.tasRecord.clear(), opt.tasPlay.clear(), opt.tasStartState.clear(), opt.tasPrefix.clear(), opt.tasKeys.clear();
        opt.tasVerify.clear(), opt.tasVerifyOut.clear(), opt.tasExport.clear(), opt.tasContinue = false;
        opt.tasEnhanced = a.mode == "play" && a.enhanced;
        if (!a.game.empty()) opt.game = a.game;
        if (a.mode == "play") opt.tasPlay = a.path;
        else {
            opt.scene.clear();
            opt.tasStartBlob = a.blob;
            const Game* g = findGame(opt.game);
            opt.tasRecord = g ? tasMoviePath(*g, opt.save) : opt.game + ".tas";
        }
    }
    // (a tas going on, started from the page's drop or the box rather than the command line: its game starting again
    // for a load, a seek or a relaunch is the session's still, its save folder the session's, never the player's)
    if (opt.tasRecord.empty() && opt.tasPlay.empty() && !tas::session()) return 0;
    gTasArgvTaken = true;
    tas::Session*& sp = tas::session();
    const bool first = sp == nullptr;
    if (first) {
        auto* S = new tas::Session();
        sp = S;
        S->headless = opt.headless;
        std::string why;
        if (!opt.tasPlay.empty()) {
            if (!tas::readMovie(opt.tasPlay, S->movie, S->prefixLength, why)) {
                std::fprintf(stderr, "tas: %s\n", why.c_str());
                return 2;
            }
            S->mode = tas::Session::Play;
            // enhanced forced over a strict movie (shift on its row): this run's mode only, the movie and the settings
            // as they were; read-only, nothing recorded or written (no --tas-continue, no --tas-bake)
            if (opt.tasEnhanced && S->movie.strict) {
                S->enhancedForced = true;
                if (opt.tasContinue || !opt.tasBake.empty()) {
                    std::fprintf(stderr, "tas: an enhanced playback records and writes nothing: --tas-continue and --tas-bake left out\n");
                    opt.tasContinue = false;
                    opt.tasBake.clear();
                }
            } else if (opt.tasEnhanced) std::fprintf(stderr, "tas: the movie is in enhanced mode already: it plays as recorded\n");
            S->readOnly = !opt.tasContinue;
            S->quitAtEnd = opt.headless && !opt.tasContinue;
            S->path = opt.tasContinue ? (opt.tasRecord.empty() ? opt.tasPlay : opt.tasRecord) : "";
            if (!opt.tasNoVerify) S->verifyPath = !opt.tasVerify.empty() ? opt.tasVerify : opt.tasPlay + ".verify";
        } else {
            tas::Movie& m = S->movie;
            if (!opt.tasPrefix.empty()) {
                if (!tas::readMovie(opt.tasPrefix, m, S->prefixLength, why)) {
                    std::fprintf(stderr, "tas: %s\n", why.c_str());
                    return 2;
                }
                // this movie goes on after the prefix's passes: those play first, then the recording begins
                std::string text;
                savezip::readFile(opt.tasPrefix, text, savezip::kMaxTotal);
                S->prefixLength = m.length;
                m.prefix = hostPathText(hostFsPath(opt.tasPrefix).filename());
                m.prefixHash = tas::fnv64(text);
                m.rerecords = 0;
                m.recordSeconds = 0;
                m.notes.clear();
                m.comments.clear();
                S->mode = tas::Session::Play;
            } else {
                if (opt.game.empty() && opt.tasStartState.empty()) {
                    std::fprintf(stderr, "tas: --tas-record needs --game ID (or --tas-start-state)\n");
                    return 2;
                }
                m.game = opt.game;
                m.randMode = opt.tasSeed >= 0 ? 2 : 1;
                m.seed = opt.tasSeed >= 0 ? (uint32_t)opt.tasSeed : 0;
                m.time = opt.tasTime >= 0 ? opt.tasTime : (int64_t)std::time(nullptr);
                if (const char* t = std::getenv("BLOOMOO_TICKSTEP_MS")) m.tickstep = t;
                if (!opt.scene.empty()) m.start = tas::Movie::Scene, m.scene = opt.scene;
                if (!opt.tasStartBlob.empty()) {
                    // recorded from here (the box, the tas menu): the running game's state, no picture, its saves
                    m.start = tas::Movie::State;
                    m.state = opt.tasStartBlob;
                }
                if (!opt.tasStartState.empty()) {
                    std::string zip;
                    engine::state::File f;
                    engine::state::Refusal r;
                    if (!savezip::readFile(opt.tasStartState, zip, savezip::kMaxTotal) || !engine::state::readZip(zip, opt.game, f, r)) {
                        std::fprintf(stderr, "tas: cannot use %s as the start: %s\n", opt.tasStartState.c_str(), r.text.c_str());
                        return 2;
                    }
                    // the game alone: no thumb, no cursor, no screenshot
                    f.thumb.clear();
                    f.cursor.clear();
                    f.screenshot.clear();
                    f.meta.hasCursor = false;
                    m.game = f.meta.game;
                    m.start = tas::Movie::State;
                    // the save folder: --tas-start-saves, else the one the state holds (a state of before has none:
                    // an empty one, said)
                    std::vector<savezip::File> saves;
                    if (!opt.tasStartSaves.empty()) saves = savezip::folderFiles(opt.tasStartSaves);
                    else if (f.hasSaves)
                        for (auto& [p, d] : f.saves) saves.push_back({p, d, 0});
                    else std::fprintf(stderr, "tas: warning: %s holds no save folder (a state of before): the movie starts with an empty one\n", opt.tasStartState.c_str());
                    // (in the movie's state the folder is the blob's, beside it)
                    f.hasSaves = false;
                    f.saves.clear();
                    m.state = tas::stateBlob(engine::state::packZip(f), saves);
                }
                S->mode = tas::Session::Record;
            }
            m.created = tas::nowText();
            m.build = tas::buildText();
            m.data = tas::dataIdentity(opt.data, m.game);
            S->path = opt.tasRecord;
            S->recordStart = tas::wallSeconds();
        }
        S->verifyOut = opt.tasVerifyOut;
        if (!S->parseKeys(opt.tasKeys, why)) {
            std::fprintf(stderr, "tas: %s\n", why.c_str());
            return 2;
        }
        if (!S->verifyPath.empty()) {
            std::string t;
            if (savezip::readFile(S->verifyPath, t, savezip::kMaxTotal)) {
                size_t a = 0;
                while (a < t.size()) {
                    size_t b = t.find('\n', a);
                    if (b == std::string::npos) b = t.size();
                    S->expect.push_back(t.substr(a, b - a));
                    a = b + 1;
                }
                std::fprintf(stderr, "tas: checking against %s (%zu passes)\n", S->verifyPath.c_str(), S->expect.size());
            }
        }
        const tas::Movie& m = S->movie;
        // what differs from the recording's machine: said, the movie plays all the same
        if (S->mode == tas::Session::Play || S->prefixLength) {
            const std::string data = tas::dataIdentity(opt.data, m.game);
            if (!m.data.empty() && data != m.data) std::fprintf(stderr, "tas: warning: the game data is not the movie's (%s, the movie's %s)\n", data.c_str(), m.data.c_str());
            if (m.build != tas::buildText()) std::fprintf(stderr, "tas: warning: recorded by %s, this is %s\n", m.build.c_str(), tas::buildText().c_str());
            const char* t = std::getenv("BLOOMOO_TICKSTEP_MS");
            // (it plays all the same: the box asked before when there was one)
            if ((t ? std::string(t) : std::string()) != m.tickstep)
                std::fprintf(stderr, "tas: warning: the movie was recorded with BLOOMOO_TICKSTEP_MS=%s, this run has %s\n", m.tickstep.empty() ? "(unset)" : m.tickstep.c_str(), t ? t : "(unset)");
        }
        // the keyframes: this build's and this data's seed the seeks; another's are ignored, this run
        // makes its own as it plays (saved with the movie: ctrl+s / shift+f5)
        S->dataId = tas::dataIdentity(opt.data, m.game);
        if (const char* e = std::getenv("BLOOMOO_TAS_KEYFRAME_EVERY"); e && std::atoll(e) > 0) S->keyframeEvery = std::atoll(e);
        if (const char* e = std::getenv("BLOOMOO_TAS_KEYFRAMES")) S->keyframesOn = std::string(e) != "0";
        // (an enhanced playback's game is not the one the keyframes were made of: none made, none of the file's used)
        if (S->enhancedForced) S->keyframesOn = false;
        // (another data identity of the same build is used, each keyframe checked by its hash on its first use as
        // always: the page's packed data has an index of its own, the desktop's another, for the same game files)
        {
            size_t other = 0, otherData = 0;
            std::string otherBuild;
            for (const tas::Keyframe& k : m.keyframes) {
                if (S->enhancedForced) continue;
                if (k.build != tas::buildText()) {
                    other++;
                    otherBuild = k.build;
                    continue;
                }
                if (k.data != S->dataId) otherData++;
                tas::SessionKeyframe& sk = S->keyframes[k.pass];
                sk.blob = k.blob;
                sk.hash = k.hash;
                sk.fromFile = true;
            }
            if (!S->keyframes.empty()) std::fprintf(stderr, "tas: %zu keyframes of this build, the last at pass %lld\n", S->keyframes.size(), (long long)S->keyframes.rbegin()->first);
            if (otherData) std::fprintf(stderr, "tas: %zu of them made with other game data (%s): each checked on its first use\n", otherData, S->dataId.c_str());
            if (other)
                S->say(std::to_string(other) + " keyframes of " + otherBuild + " ignored" +
                           (S->keyframesOn ? ": this build makes its own as it plays, saved with the movie (ctrl+s)" : ""),
                       SDL_GetTicks());
            S->movie.keyframes.clear();
        }
        if (!opt.tasExport.empty()) {
            std::string ev;
            if (!tas::exportEvents(m, 0, ev, why)) {
                std::fprintf(stderr, "tas: %s\n", why.c_str());
                return 2;
            }
            if (!savezip::writeFile(opt.tasExport, ev)) return 2;
            std::fprintf(stderr, "tas: %lld passes as --events in %s\n", (long long)m.length, opt.tasExport.c_str());
            return -1;
        }
        // the run's own save folder, never the real one: empty at power-on and at a scene start, the start state's
        // saves otherwise
        // (a name no other run has, its folder made at once: a mkdir that fails on an existing one, tried again with
        // another; before, the clock xor the session's address named it, which parallel runs of the same binary could
        // share, one's start or end then emptying the other's save folder under it: a relaunch's boot read nothing)
        std::error_code ec;
        const auto tmp = std::filesystem::temp_directory_path(ec);
        std::random_device rd;
        std::filesystem::path dir;
        for (int tries = 0;; tries++) {
            char b[64];
            std::snprintf(b, sizeof b, "bloomoo-tas-%08x%08x", rd(), rd());
            dir = tmp / b;
            if (std::filesystem::create_directory(dir, ec)) break;
            if (tries > 100) {
                std::fprintf(stderr, "tas: no folder of its own in %s\n", hostPathText(tmp).c_str());
                return 2;
            }
        }
        S->saveDir = hostPathText(dir / "save");
        S->tempDir = hostPathText(dir);
        std::filesystem::create_directories(dir / "save", ec);
        if (m.start == tas::Movie::State) {
            std::vector<savezip::File> saves;
            if (!tas::openBlob(m.state, stateZip, saves, why)) {
                std::fprintf(stderr, "tas: %s\n", why.c_str());
                return 2;
            }
            if (!savezip::replaceFolder(S->saveDir, saves, why)) std::fprintf(stderr, "tas: the start's saves: %s\n", why.c_str());
        }
        std::fprintf(stderr, "tas: %s %s, %lld passes, start %s, save folder %s\n", S->mode == tas::Session::Record ? "recording" : "playing",
                     S->mode == tas::Session::Record ? S->path.c_str() : opt.tasPlay.c_str(), (long long)m.length,
                     m.start == tas::Movie::PowerOn ? "power-on" : m.start == tas::Movie::Scene ? m.scene.c_str() : "state", S->saveDir.c_str());
        if (S->enhancedForced) {
            S->say(tas::kEnhancedNote, SDL_GetTicks());
        }
    }
    tas::Session& S = *sp;
    opt.game = S.movie.game;
    opt.save = S.saveDir;
    if (S.movie.start == tas::Movie::Scene) opt.scene = S.movie.scene;
    if (first) {
        S.startPoint.used = true;
        S.startPoint.next = 0;
        S.startPoint.powerOn = S.movie.start != tas::Movie::State;
        S.startPoint.blob = S.movie.state;
        S.playPath = opt.tasPlay;
        // the race's ghost: the movie from the race's state at its pass (a load as a seek's, its game started again
        // from it), then a pass at a time as the parent allows; it stops at the movie's end
        if (!opt.raceGhostBlob.empty()) {
            std::string b, why;
            if (!savezip::readFile(opt.raceGhostBlob, b, savezip::kMaxTotal)) {
                std::fprintf(stderr, "race: no ghost state in %s\n", opt.raceGhostBlob.c_str());
                return 2;
            }
            S.racePoint = tas::Point();
            S.racePoint.used = true;
            S.racePoint.next = opt.raceGhostPass;
            S.racePoint.blob = std::move(b);
            S.wantLoad = &S.racePoint;
            S.seekTo = opt.raceGhostPass;
            S.raceGhost = true;
            S.quitAtEnd = true;
            // (no keyframes: it writes no movie)
            S.keyframesOn = false;
        }
    }
    // the same command line on every machine (GETCOMMANDLINE, ISCMDLINEPARAMETER)
    objects::setCommandLine(std::string(), {});
    return 0;
}

// a seek landed: the checks' shot of the next picture shown (BLOOMOO_TAS_SHOT), then the same with the hud
static bool gTasShotPending = false;
static std::string tasHudShot;

static int runGame(int argc, char** argv) {
    Options opt = parseArgs(argc, argv);
    // (the game before this one's pictures, for a state's load below; gone with this run whatever comes of it)
    auto keptPictures = std::move(gKeptPictures);
    gKeptPictures = {};
#ifdef __EMSCRIPTEN__
    gLoadTiming = gStateToLoad || EM_ASM_INT({ return Module.semStateIn ? 1 : 0; });
#else
    gLoadTiming = gStateToLoad || !opt.stateLoad.empty();
#endif
    if (gLoadTiming) {
        loadMark("restart");
        engine::state::timeMark = loadMark;
    }
#ifndef __EMSCRIPTEN__
    // a check's run never writes the pref path (tilemenu.h setDesktopSaveRoot): every save folder, the states and the
    // settings file under BLOOMOO_SAVE_ROOT, or beside the folder --save names (its parent)
    if (const char* r = std::getenv("BLOOMOO_SAVE_ROOT"); r && *r) setDesktopSaveRoot(r);
    else if (!opt.save.empty()) {
        std::error_code ec;
        std::filesystem::path p = std::filesystem::absolute(hostFsPath(opt.save), ec);
        if (p.filename().empty()) p = p.parent_path();
        setDesktopSaveRoot(hostPathText(p.parent_path()));
    }
#endif
    if (opt.renderer.empty())
        if (const char* e = std::getenv("BLOOMOO_RENDERER")) opt.renderer = e;
    if (!opt.renderer.empty()) setRendererChoice(opt.renderer);
    objects::setCommandLine(argc, argv);
    if (opt.data.empty()) opt.data = defaultDataDir();
    Pointers::setHints();
    // the original's own switches (CCommandLine6 tokens "-window", "-noframe")
    std::vector<std::string> tokens(argv + (argc > 0 ? 1 : 0), argv + argc);
    LaunchOptions launch = launchOptions(tokens);
    // a game that starts again in this process (on the page: a state's load in the instance, app_main's main loop)
    [[maybe_unused]] const bool restarted = !gRestartGame.empty();
    // a game that starts again after a load of saves: that game, no launcher, the checks' one time input not again
    if (!gRestartGame.empty()) {
        opt.game = gRestartGame;
        opt.escAt = opt.loadSaveAt = opt.dropAt = -1;
        // (a tas's game started again, a load's, a seek's or a race's, goes on with the checks' keys where they were:
        // the same player; another game starting again has none)
        if (!platform::tas::session()) opt.boxKeysAt = -1;
        gRestartGame.clear();
        // where the run after the load begins, for the checks (tests/shell/restart_same_test.sh)
        std::fprintf(stderr, "restart: %s starts again\n", opt.game.c_str());
        resetForRestart();
    } else if (opt.loadSaveAt >= 0) {
        // the run that loads the saves: the monkey is the next run's (the checks compare that one with a fresh start)
        opt.monkey = 0;
    }
    // --state-load: the file read, and the game it is of when none was named
    std::string stateZip;
    if (!opt.stateLoad.empty() && !gStateLoadTried) {
        gStateLoadTried = true;
        engine::state::File f;
        engine::state::Refusal why;
        if (!savezip::readFile(opt.stateLoad, stateZip, savezip::kMaxTotal)) why.set(engine::state::Refusal::Corrupt, "cannot read " + opt.stateLoad);
        else engine::state::readZip(stateZip, opt.game, f, why);
        if (why) return gExitCode = stateExit(why, "load");
        if (opt.game.empty()) opt.game = f.meta.game;
    }
    if (int r = tasSetup(opt, stateZip)) return r < 0 ? 0 : (gExitCode = r);
    const bool tasRun = platform::tas::session() != nullptr;
    // a game the player took over from a playback: its save folder the tas's
    if (!tasRun && !gLiveSaveDir.empty()) {
        opt.save = gLiveSaveDir;
        std::fprintf(stderr, "live: the game the player's, its save folder %s, %s mode\n", opt.save.c_str(), objects::strictMode() ? "strict" : "enhanced");
    }
    // a tas playback (or a seek's run): the system's pointer is the player's alone, never moved, locked or warped by the
    // game: the game's state still takes the movie's mouse, its cursor drawn there
    auto tasPlayback = [&] {
        const auto* S = platform::tas::session();
        return S && (S->mode == platform::tas::Session::Play || S->seeking());
    };
    // the system's pointer shown as an arrow over the game, the game's cursor drawn at the game's mouse: a playback (the
    // seek bar, the menus pointed at), and a recording paused, stepped or in slow motion (where the
    // pointer is and where the game's mouse got to, which follows a pass later). the picture shown only, never the
    // game's screen, its hash or the checks
    auto tasPointerNow = [&] {
        const auto* S = platform::tas::session();
        return S && (S->fromMovie() || (S->mode == platform::tas::Session::Record && (S->paused || S->slow > 1)));
    };
#ifdef __EMSCRIPTEN__
    // the page's "load state" (web/saves.js): the game that ran ended as for an exit, this one starts from the state
    // the page holds for it, as --state-load does. the file was checked in the game that ended (semRequest 'check')
    if (int n = EM_ASM_INT({ return Module.semStateIn ? Module.semStateIn.zip.length : 0; })) {
        stateZip.resize((size_t)n);
        EM_ASM({ HEAPU8.set(Module.semStateIn.zip, $0); Module.semStateIn = null; }, stateZip.data());
        gLoadDimNext = !EM_ASM_INT({ var k = Module.stateCursorKept; delete Module.stateCursorKept; return k ? 1 : 0; });
        gStartedFromLoad = true;
    }
#endif
    // the window outlives a game that starts again (gRestartGame)
    if (!gVideo) gVideo = std::make_unique<Video>();
    Video& video = *gVideo;
    // the launcher's settings, the scaling from the first picture on
    platform::loadSettings();
    video.setFilter((Filter)platform::settings().aliasing);
    video.setScaling(platform::scalingFor(platform::settings().scaling));
    // both go on from the launcher into the game. sounds stop their voices when the scene tree
    // goes away, so the mixer comes before the runtime
    audio::Mixer mixer;
#ifdef __EMSCRIPTEN__
    SDL_SetHint(SDL_HINT_EMSCRIPTEN_ASYNCIFY, "0");
    gWebMixer = &mixer;
#endif
    // the launcher's and the game's: three fingers there leave the overlay on here
    Pointers pointers;
    DebugOverlay overlay;
    {
        // a run played by hand starts in the mode the settings kept and keeps the next one there; the checks
        // (headless, scripted, shots, a --scene start) start off and leave the settings alone. --overlay says it
        // either way
        const bool byHand = !opt.headless && opt.frames < 0 && opt.events.empty() && !opt.monkey && opt.shotFrame < 0 &&
                            opt.shotEvery == 0 && opt.launcherShot.empty() && opt.scene.empty();
        overlay.remember = byHand;
        if (opt.overlay >= 0) overlay.mode = (DebugOverlay::Mode)opt.overlay;
        else if (byHand) overlay.mode = (DebugOverlay::Mode)std::clamp(platform::settings().overlay, 0, 3);
        // web: the page's half of a mode that starts on
        if (overlay.on()) overlay.retell();
    }
    std::string notChosen;
    int pickX = opt.mouseAtX, pickY = opt.mouseAtY;
    formats::Bitmap pickHand;
    int pickHandX = 0, pickHandY = 0;
    bool pickHandDrawn = false;
    gfx::Surface pickBlack;
    const Game* game = chooseGame(opt, video, mixer, launch, pointers, overlay, pickX, pickY, pickHand, pickHandX, pickHandY, pickHandDrawn, pickBlack, notChosen, stateZip);
    // a state dropped on the launcher (dropzip.h): it starts that game from it, as --state-load does. one this game
    // cannot load then (a part the changed data cannot take) starts the game as it does without
    // one, said on stderr (and the page)
    [[maybe_unused]] const bool stateFromLauncher = opt.stateLoad.empty() && !stateZip.empty();
    if (!game) {
        if (!notChosen.empty()) std::fprintf(stderr, "%s\n", notChosen.c_str());
        return notChosen.empty() ? 0 : 1;
    }
    if (!opt.launcherShot.empty()) return 0;
    // a tas asked for in the launcher: the game starts again into it (tasSetup takes it)
    if (gTasAsk) {
        gRestartGame = game->key;
        return 0;
    }
    // the launcher's enhanced mode (settings.h), as it is now that the game starts (the launcher may have switched
    // it): off runs the game in strict mode, the original engine's own behaviour. BLOOMOO_STRICT=1 is strict whatever
    // the setting (the checks)
    objects::strictMode() = objects::strictFromEnv() || !platform::settings().enhanced;
    if (objects::strictMode() && !objects::strictFromEnv()) std::fprintf(stderr, "strict mode: enhanced mode off\n");
    setCurrentGame(*game);
    // the dll differences follow the game; a raw game folder (trace diffs) tells by its own exe
    if (!engine::setGame(opt.game)) {
        std::string raw = engine::gameOfData(opt.data);
        engine::setGame(raw.empty() ? game->key : raw);
    }
    // a game whose exe has its own CCommandLine6 (riwc) reads the switches again
    if (engine::game().commandLine) launch = launchOptions(tokens);
#ifndef __EMSCRIPTEN__
    // a disc's saves and states: folders of its own beside the packed game's, unless it is the packed game itself
    // (discid.h saveTag)
    setDiscSaveTag(std::string(), std::string());
    if (!gDisc.empty()) {
        std::string why;
        iso::Image img;
        auto src = iso::openFile(gDisc, why);
        if (src && img.open(std::move(src), why)) {
            const std::string tag = discid::saveTag(discid::identify(discid::ofImage(img)), game->key);
            setDiscSaveTag(game->key, tag);
            std::fprintf(stderr, "disc %s on %s: saves %s\n", gDisc.c_str(), game->key.c_str(),
                         tag.empty() ? "shared with the packed game" : ("in their own folders (" + tag + ")").c_str());
        }
    }
#endif
    // a save state carries the data it was made on and loads only where that is running: the
    // packed game's (a disc that is that game too), or this disc's own
    engine::state::setRunRelease(engine::state::releaseOf(gDisc.empty() ? std::string() : discSaveTag()));
#if defined(__EMSCRIPTEN__) && !defined(BLOOMOO_WEB_RAWFS)
    // the page's state box refuses another release's file at once (web/saves.js releaseRefusal)
    EM_ASM({ Module.stateRelease = UTF8ToString($0); }, engine::state::runRelease().c_str());
#endif
#ifdef __EMSCRIPTEN__
    // the page's game started again in its instance (a state's load): the same data stays mounted, with all it fetched
    const bool keepMount = restarted && vfs().mountedAs(gDisc.empty() ? opt.data : gDisc, *game);
#else
    const bool keepMount = false;
#endif
    if (!keepMount && !vfs().mount(gDisc.empty() ? opt.data : gDisc)) {
        std::fprintf(stderr,
                     "game data folder not found: %s\n"
                     "it is made by assetpack from the original game, e.g.\n"
                     "  ./build.sh            (stages the games next to this repository into build/mac/data)\n"
                     "  assetpack --src <game folder> --dst %s --game %s\n"
                     "or pass another folder with --data <dir>\n",
                     opt.data.c_str(), opt.data.c_str(), game->key.c_str());
        return 1;
    }
    if (gLoadTiming) loadMark("mount");
// (tools/webdiff.sh's build for node reads a raw game folder and has no indexeddb: no network, no store)
#if defined(__EMSCRIPTEN__) && !defined(BLOOMOO_WEB_RAWFS)
    // the application, its episodes and their first scenes come over the network together
    // (one request, or the _boot pack), while the saves are restored; the ini and the cursors
    // read below are part of it
    bool bootReady = false;
    {
        std::vector<std::string> boot, bootLater;
        std::string firstScene;
        for (auto& [kind, name] : vfs().bootEntries()) {
            if (kind == "start" && firstScene.empty()) firstScene = name;
            // a first scene's files only names built at run time reach come last, not waited for
            std::vector<std::string> m, later;
            vfs().sceneSplit(name, vfs().sceneFetch(name, ""), m, later);
            boot.insert(boot.end(), m.begin(), m.end());
            bootLater.insert(bootLater.end(), later.begin(), later.end());
        }
        // what the page's "downloading..." counts: the boot's own start. the first scene's first goto (ric's START
        // into INTRO_1, rikn's and rikwa's into CUTSCENKI, riwc's CS_INTRO0 into START) comes ahead once the boot's
        // start came, and what its own request then waits for the page adds as it asks (bundle.js,
        // bloomooFilesAsked): counted here from the start, rikn's CUTSCENKI came up at 38.7% with its cutscenes'
        // music (named by its cnv's tables, which its start no longer waits for) still on its way
        std::vector<std::string> firstPicture = boot;
        EM_ASM({ if (Module.bootPlan) Module.bootPlan(UTF8ToString($0)); }, vfs().storedSizes(firstPicture).c_str());
        size_t bootStart = boot.size();
        boot.insert(boot.end(), bootLater.begin(), bootLater.end());
        // once the boot's start came, the first scene's later files and the scenes it can go to go ahead at once
        // (Vfs::sceneEntered), not once its start has run: ric's START asked for INTRO_1 only then, 10 s on the
        // 8 mbit line, its picture held all that time
        vfs().prefetch(boot, [&, firstScene] {
            bootReady = true;
            if (!firstScene.empty()) vfs().sceneEntered(firstScene);
        }, false, false, bootStart);
    }
    // the launcher's menu of a game had its own mount of a save folder (web/tilemenu.js): gone first
    while (EM_ASM_INT({ return Module.tileMenu && Module.tileMenu.mounted() ? 1 : 0; })) emscripten_sleep(10);
    // saves live in indexeddb: mount it, pull what an earlier visit stored, and only then
    // let the engine look at the folder. (a race's ghost, web/raceghost.js: none, its save folder the tas's own in
    // its memory, the player's store never opened)
    if (opt.raceGhostBlob.empty()) EM_ASM({
        var dir = UTF8ToString($0);
        // a game started again in this instance (a state's load): its folder is mounted and holds what the game
        // that ended wrote (pushed to the store on its way, restartInPlace); the store is not read over it
        if (Module.savesMounted === dir) { Module.saveSynced = 1; return; }
        try { FS.mkdir(dir); } catch (e) {}
        FS.mount(IDBFS, {}, dir);
        Module.savesMounted = dir;
        Module.saveSynced = 0;
        FS.syncfs(true, function (err) {
            if (err) console.warn('save restore failed', err);
            // before save-<id> rikn's saves were in the store /save (web/savemigrate.js)
            var legacy = Module.gameId === 'rikn' && typeof BloomooSaveMigrate !== 'undefined';
            if (!legacy) { Module.saveSynced = 1; return; }
            BloomooSaveMigrate.run(FS, IDBFS, '/save', dir, function (r) {
                if (r) console.log('saves: ' + r);
                Module.saveSynced = 1;
            });
        });
    }, defaultSaveDir().c_str());
    while (!EM_ASM_INT({ return Module.saveSynced; })) emscripten_sleep(10);
    if (gLoadTiming) loadMark("saves synced");
    while (!bootReady) emscripten_sleep(5);
    // the decoded scripts came with the boot files
    vfs().loadPacked();
    if (gLoadTiming) loadMark("boot files");
#endif
    vfs().setSaveDir(opt.save.empty() ? defaultSaveDir() : opt.save);
#ifndef __EMSCRIPTEN__
    // the folder --save names is the running game's own (an all data load writes its part there, datamenu.cpp apply)
    if (!opt.save.empty()) setDesktopSaveDirOf(currentGame().key, opt.save);
#endif

    if (!SDL_Init(opt.headless ? 0 : SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "sdl init failed: %s\n", SDL_GetError());
        return 1;
    }
    // the title from Bloomoo.ini. the launcher's window, when there was one, goes on as the game's
    bool windowOpen = video.window() != nullptr;
#ifndef __EMSCRIPTEN__
    // (the page keeps its own title, the game's name)
    if (windowOpen) SDL_SetWindowTitle(video.window(), windowTitle().c_str());
#endif
    if (windowOpen) video.traceWindow("game start:");
    if (!opt.headless && !windowOpen && !video.open(launch.w, launch.h, windowTitle().c_str(), std::getenv("BLOOMOO_HIDDENWINDOW") != nullptr)) {
        // nemo.exe goes on without a CApplication when CWindow+0x8 holds an error: the slot
        // is still 0 (0x4076ce) and 0x408107 reads +0x4c through it
        if (objects::strictMode()) objects::strictCrash("FUN_00407380 0x408107");
        std::fprintf(stderr, "cannot open the window: %s\n", SDL_GetError());
        return 1;
    }
#ifndef __EMSCRIPTEN__
    // nemo.exe 0x408033 goes fullscreen (SetDisplayMode 800x600) unless "window" was given;
    // here windowed is the default on purpose (F11 / pinch out), "-fullscreen" opts in.
    // "noframe" in a window is the exe's plain popup (FUN_00408270)
    if (!opt.headless && !windowOpen && (launch.fullscreen || platform::settings().fullscreen)) video.setFullscreen(true);
    if (!opt.headless && !windowOpen && !launch.fullscreen && launch.noFrame) SDL_SetWindowBordered(video.window(), false);
    // the system's dialogs (the box's and the tas tools' pickers) are sheets of the game's window (filedialog.h)
    if (!opt.headless && video.window()) setDialogWindow(video.window());
#endif
    // the exe's own cursors (cursors.dat, from nemo.exe by assetpack); data packed before
    // they were taken out falls back to the system cursors
    if (gLoadTiming) loadMark("window");
    CursorSet cursors;
    bool exeCursors = !opt.headless && cursors.load();
#ifdef __EMSCRIPTEN__
    // the browser gets a turn between opening the window and booting the game (both take a
    // while; the boot files are all in memory by now, so nothing else splits them)
    emscripten_sleep(0);
#endif

    // headless runs advance a fixed 60 Hz clock so they are repeatable; a shown game moves its
    // clock in fixed passes (below), whatever the screen's refresh rate
    engine::ManualClock fixedClock, gameClock;
    // a tas relaunch: the boot already sees the clock gone on (gTasRelaunch)
    if (gTasRelaunch.on && tasRun) fixedClock.t = gTasRelaunch.fixedClock, gameClock.t = gTasRelaunch.gameClock;
    // --pass-step: the shown game's clock and holds, with no window
    const bool stepRegime = opt.headless && opt.passStep >= 0;
    // a tas run (platform/tas.h) is a headless run's clock in a window too: a pass a 60 hz step, whatever the host does
    const bool fixedRun = (opt.headless && !stepRegime) || tasRun;
    engine::Runtime rt(fixedRun ? &fixedClock : &gameClock);
    // the debug overlay drawn with each picture the runtime composes, from the state that picture shows
    overlay.follow(rt);
    // a tas run: its keys as the overlay's last lines, in every mode
    if (tasRun) overlay.tasHelp = platform::tas::keyHelp(platform::tas::session()->fromMovie());
    // a game that starts again keeps the window: its last picture is the runtime's, gone with it. at the end the
    // window is closed first and nothing is left to forget
    struct ForgetPicture {
        ~ForgetPicture() {
            if (gVideo) gVideo->forgetLast();
        }
    } forgetPicture;
    rt.manualTime = !fixedRun;
    // nemo.exe makes the second window only for "delay n" > 0 (0x407f06) and hands its HWND to
    // CreateSurface, called only for "window" (0x40803c): CSecondaryDisplay(hwnd2, window, n)
    // riwc's CWindow::CreateSurface(void) 0x100e9810 takes no second window: no CSecondaryDisplay
    rt.canvas().flipChain = launch.pageFlip;
    if (launch.window && launch.delay > 0 && !engine::game().noSecondaryDisplay) rt.secondary = std::make_unique<engine::SecondaryDisplay>(launch.w, launch.h, launch.delay);
    // picked in the launcher: the game's hand starts where the box art was
    if (pickX >= 0 && !tasRun) rt.input().seedMouse(pickX, pickY);
    // from the pick on the hand stays where it is: drawn here until the game's own has come there
    bool pickShown = pickX >= 0 && !pickHand.px.empty();
    bool pickArrived = false;
    int pickSettle = 0;
    uint64_t pickStale = 0;
    gfx::Surface pickPicture;
    // a picture of the game itself has been shown (see screenLeaving below)
    bool startShown = false;
    int pickBlackX = pickX, pickBlackY = pickY;
    uint64_t pickBlackAt = SDL_GetTicks();
    rt.canvas().hideHandAtOrigin(pickShown);
    rt.startScene = opt.scene;
    if (!opt.headless && (mixer.active() || mixer.open())) rt.setMixer(&mixer);
    // the state round trip's runs (BLOOMOO_TRACEHASH) have a mixer with no device: its voices move with the frames
    // of the fixed clock, so where every sound is, to the sample, is the same in every run and is compared
    const bool headlessMix = fixedRun && std::getenv("BLOOMOO_TRACEHASH") != nullptr;
    if (headlessMix || stepRegime) {
        if (stepRegime) mixer.setDeviceless();
        mixer.setManual(true);
        rt.setMixer(&mixer);
    }
    // a headless tas run's mixer: no device, its voices moved by the passes alone (tasAudioPass). every such run has
    // it: a keyframe is a state, and one made with no mixer
    // (a bake's, a headless recording's) held no voice, so a game loaded from it went on without the music and the
    // sounds that had started before it. with it a keyframe's voices are the pass's own, the same bytes on every run.
    // BLOOMOO_TAS_AUDIO (checks): the voices on stderr at a seek's landing and at the run's end ("audio" tas key)
    const bool tasMixManual = tasRun && opt.headless;
    const bool tasAudioLog = tasMixManual && std::getenv("BLOOMOO_TAS_AUDIO") != nullptr;
    if (tasMixManual) {
        mixer.setDeviceless();
        mixer.setManual(true);
        rt.setMixer(&mixer);
    }
    uint32_t mixedTo = 0;  // the fixed clock the voices were moved up to
#ifdef __EMSCRIPTEN__
    // hidden already at start (opened in the background)
    EM_ASM({ if (Module.syncAudioHold) Module.syncAudioHold(); });
#endif
    // a timed run without a window loads scenes as the window does
    // (a tas run never holds: a pass waits for its files, platform/tas.h quiet)
    rt.allowHold = (!fixedRun || std::getenv("BLOOMOO_FRAMELOG")) && !tasRun;
    if (exeCursors) {
        // a handle LoadCursorA could not give stays null, and the window skips ::SetCursor
        rt.input().hasMainCursor = cursors.has(CursorSet::groupFor(engine::CursorMain));
        rt.input().hasActiveCursor = cursors.has(CursorSet::groupFor(engine::CursorActive));
        rt.input().hasWaitCursor = cursors.has(CursorSet::groupFor(engine::CursorWait));
    }
#ifdef __EMSCRIPTEN__
    gRuntime = &rt;
#endif
    // the decode workers exist before the game does, so its first scene's decodes have them from the first pass
    // (jobs.cpp Queue; the fixed set the page's memory snapshot needed is no reason any more)
    platform::startJobs();
    // the crt seed as the dll leaves it: srand(GetTickCount()) in the CWindow ctor (0x1010283d).
    // nothing makes a CXRandom (its ctor N 0x100fb4b0, srand(time(0)), has the thunk 0x10001e1f as
    // its only xref and that the export table 0x101cebc4; neither exe names the class)
    // a tas run: every source of time and chance from the movie's header (a recording's header takes the run's mode)
    if (tasRun) {
        auto& S = *platform::tas::session();
        if (S.mode == platform::tas::Session::Record && S.movie.length == 0 && S.prefixLength == 0) S.movie.strict = objects::strictMode();
        platform::tas::pin(S.movie, rt);
        // shift on "play tas recording...": enhanced for this run whatever the movie says (its header untouched, the
        // settings too), the race's player's game with it (Live)
        if (S.enhancedForced) objects::strictMode() = false;
        std::fprintf(stderr, "tas: mode %s\n", S.enhancedForced ? "enhanced (forced by shift, the movie's is strict)" : S.movie.strict ? "strict (the movie's)" : "enhanced (the movie's)");
        rt.input().placeMouse(S.movie.mouseX, S.movie.mouseY);
    }
    engine::srandTicks((uint32_t)SDL_GetTicks());
    bool stepping = false;
    // web: the part of a 60 hz frame one refresh is (half on a 120 hz screen), for the slices of work in it
    double frameShare = 1;
    // web: a long load inside a pass shows the last picture again and lets the browser draw. set
    // before the boot too: the first scene's scripts and loads are the longest stretch of all
    const gfx::Surface* lastShown = nullptr;
    // a game that draws no cursor of its own (riu, risp): the window's cursor is drawn into the picture
    // (GameProfile::drawnCursor, the shared CursorSet::draw with the row's cursorIds), the system's pointer hidden
    // over the window. it shows while the pointer is in the window: a mouse that left it (sdl's mouse focus) hides
    // it, a finger on a touch screen moves it there as it moves the game's mouse, and it stays where the finger
    // left it, as the hand the other games draw themselves does
    const bool drawnCursor = !opt.headless && exeCursors && engine::game().drawnCursor;
    // (a scripted run's mouse, --events, stands for a pointer in the window: checks of a hidden window)
    bool touchPointer = !opt.events.empty();
    // a pointer seen at all: a mouse event, a finger, or the launcher's pick (where the hand was). a phone before its
    // first touch, or a page the mouse has not been over, has none to draw (the browser can say the canvas has the
    // mouse's focus without any)
    bool pointerSeen = touchPointer || pickX >= 0 || gStartedFromLoad;
    [[maybe_unused]] const bool startedFromPageState = gStartedFromLoad;
    gStartedFromLoad = false;
    gfx::Surface cursorPicture;
    // the game's picture under the cursor last drawn (the composed one), for a redraw while a pass waits on a load
    const gfx::Surface* cursorUnder = nullptr;
    // the dlls' MessageBoxA (engine/msgbox.h): the box over the last picture in the launcher's look,
    // its own loop until a click, a tap or a key closes it; the engine's call waits in it, so no pass goes on and none
    // starts meanwhile. a run without a player (headless, scripted events, the monkey) has none: the call goes on
    LauncherLook msgBoxLook;
    bool msgBoxLookRead = false;
    struct MsgBoxHookOff {
        ~MsgBoxHookOff() {
            engine::msgBoxHook() = nullptr;
            objects::setStrictStopHook(nullptr);
        }
    } msgBoxHookOff;
    const bool playerRun = !opt.headless && opt.frames < 0 && opt.events.empty() && !opt.monkey && opt.shotFrame < 0 && !tasRun;
    // the box itself, for the dll's calls (set as the hook after the boot, below) and a strict stop (from the boot on)
    auto playerBox = [&](const std::string& text, const std::string& caption, uint32_t) {
        if (!msgBoxLookRead) msgBoxLookRead = true, loadLauncherLook(opt.data, msgBoxLook);
        if (!msgBoxLook.font || !video.window()) return engine::kIdOk;
        gfx::Surface black;
        const gfx::Surface* under = cursorUnder && !cursorUnder->px.empty() ? cursorUnder : lastShown && !lastShown->px.empty() ? lastShown : nullptr;
        if (!under) {
            black.resize(launch.w, launch.h);
            under = &black;
        }
        // the pointer free over the box (a locked one is asked again by the loop after it)
        const bool relative = SDL_GetWindowRelativeMouseMode(video.window());
        if (relative) SDL_SetWindowRelativeMouseMode(video.window(), false);
        MsgBoxPane pane(msgBoxLook, caption, text, under->w, under->h);
        MsgBoxLoop loop = MsgBoxLoop::forVideo(video);
        const int r = loop.run(pane, *under, rt.input().mouseX(), rt.input().mouseY());
        if (relative) SDL_SetWindowRelativeMouseMode(video.window(), true);
        video.invalidate();
        return r;
    };
    // a crash point of the original in a player's run (strictstop.h): the dll's error box over the game, then the game
    // ends as the original's process does. BLOOMOO_STRICT=1 keeps the checks' abort
    if (playerRun && !objects::strictFromEnv())
        objects::setStrictStopHook([&](const std::string& text) {
            std::fprintf(stderr, "strict stop: %s\n", objects::strictMode() ? "the game ends as the original's crash ends it" : "a crash of the original in both modes");
            playerBox(strictStopBoxText(text, objects::strictMode()), windowTitle(), engine::kMbIconHand);
            strictStopEnd();
        });
    // the cursor drawn over a picture where the pointer is: the shape the dll's last ::SetCursor gave, as windows
    // draws it at the pointer whatever the game is doing. null when none is drawn (hidden, no pointer, no image)
    auto drawCursorOver = [&](const gfx::Surface& base, int x, int y) -> const gfx::Surface* {
        const auto& ci = rt.input();
        // (a tas playback's cursor is the movie's mouse, wherever the system's pointer is: drawn from the first picture
        // of every start, a seek's, a rewind's or a slot's included; before, it waited for a move of the host's mouse,
        // the restart having no pointer seen)
        bool inWindow = (tasRun && tasPointerNow()) || (pointerSeen && (touchPointer || SDL_GetMouseFocus() == video.window()));
        if (!ci.cursorVisible || !inWindow) return nullptr;
        cursorPicture = base;
        return cursors.draw(cursorPicture, ci.cursorShape, x, y) ? &cursorPicture : nullptr;
    };
    // for the page's checks (tests/web/launcher_e2e.js): the shape drawn (0 none), where, and whether a load's redraw
    // drew it; told on a change. what the page was told is this run's (a game started again in the page's instance
    // tells it anew, as a new instance does)
    [[maybe_unused]] int toldCursor[4] = {-1, -1, -1, -1};
    auto tellCursor = [&](int shape, int x, int y, bool inLoad) {
#ifdef __EMSCRIPTEN__
        int* told = toldCursor;
        int now[4] = {shape, x, y, inLoad ? 1 : 0};
        if (std::equal(now, now + 4, told)) return;
        std::copy(now, now + 4, told);
        EM_ASM({ (Module.drawnCursor = [$0, $1, $2, $3]); }, now[0], now[1], now[2], now[3]);
#else
        (void)shape, (void)x, (void)y, (void)inLoad;
#endif
    };
    // the first picture of a game that started from a state the box or the page loaded: darkened, the state's cursor
    bool loadDimFirst = gLoadDimNext;
    gLoadDimNext = false;
    bool loadShotFirst = gLoadShotNext && std::getenv("BLOOMOO_LOADSHOT");
    gLoadShotNext = false;
    // a save state on its way in: the picture shown meanwhile (drawLoadingState), and where the cursor is drawn on it:
    // the state's own point (state.json mouseX / mouseY; the pointer where it is when the state has none)
    bool stateLoading = false;
    gfx::Surface loadingPicture;
    [[maybe_unused]] bool loadingMouseKnown = false;
    [[maybe_unused]] int loadingMouseX = 0, loadingMouseY = 0;
    [[maybe_unused]] auto loadingMouseOf = [&](const engine::state::Meta& m) {
        loadingMouseKnown = m.hasMouse;
        loadingMouseX = m.mouseX, loadingMouseY = m.mouseY;
    };
    // the cursor kept with the state (cursor.webp, state.json cursorX...), drawn over the dim from its
    // first picture on; none in a state of before: the first picture of the started game shows the state's (loadDimFirst)
    bool loadCursorKnown = false;
    std::vector<uint8_t> loadCursorRgba;
    int loadCursorW = 0, loadCursorH = 0, loadCursorX = 0, loadCursorY = 0, loadCursorHotX = 0, loadCursorHotY = 0;
    bool loadCursorTold = false;
    [[maybe_unused]] bool loadCursorDrawnNow = false;
    // the picture kept with the state (screenshot.webp): the dim is drawn from it, not from the running game's
    bool loadScreenKnown = false;
    gfx::Surface loadScreen;
    auto loadCursorOf = [&](const engine::state::File& f) {
        loadCursorTold = false;
        {
            std::vector<uint8_t> rgb;
            int w = 0, h = 0;
            loadScreenKnown = !f.screenshot.empty() && engine::state::screenshotPixels(f.screenshot, rgb, w, h);
            if (loadScreenKnown) {
                loadScreen.resize(w, h);
                for (size_t i = 0; i < (size_t)w * h; i++)
                    loadScreen.px[i] = (uint16_t)((rgb[i * 3] >> 3) << 11 | (rgb[i * 3 + 1] >> 2) << 5 | rgb[i * 3 + 2] >> 3);
            } else std::fprintf(stderr, "state: no picture kept with the state: the dim is the running game's\n");
        }
        loadCursorKnown = f.meta.hasCursor && engine::state::cursorPixels(f.cursor, loadCursorRgba, loadCursorW, loadCursorH);
        loadCursorX = f.meta.cursorX, loadCursorY = f.meta.cursorY, loadCursorHotX = f.meta.cursorHotX, loadCursorHotY = f.meta.cursorHotY;
        if (!loadCursorKnown) std::fprintf(stderr, "state: no cursor kept with the state: the first picture of the game started from it shows it\n");
    };
    // a save keeps the cursor as it is shown (state/savestate.h CursorPicture): the game's own hand drawn on black and
    // on white (its alpha), or the cursor the engine draws into the picture (riu, risp); the point in it the mouse is at
    struct CursorCaptureScope {
        ~CursorCaptureScope() {
            engine::state::setCursorCapture(nullptr);
            engine::state::setScreenshotCapture(nullptr);
        }
    } cursorCaptureScope;
    engine::state::setCursorCapture([&](engine::state::CursorPicture& cp) {
        const auto& ci = rt.input();
        const int w = rt.screen.w, h = rt.screen.h, mx = ci.mouseX(), my = ci.mouseY();
        if (w <= 0 || h <= 0) return false;
        gfx::Surface onBlack, onWhite;
        onBlack.resize(w, h);
        onWhite.resize(w, h);
        onBlack.px.assign(onBlack.px.size(), 0);
        onWhite.px.assign(onWhite.px.size(), 0xffff);
        gfx::Rect r;
        if (engine::game().drawnCursor && exeCursors) {
            if (!ci.cursorVisible || !cursors.draw(onBlack, ci.cursorShape, mx, my)) return false;
            cursors.draw(onWhite, ci.cursorShape, mx, my);
            // its box: what it changed of either
            r = {w, h, 0, 0};
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                    if (onBlack.px[(size_t)y * w + x] != 0 || onWhite.px[(size_t)y * w + x] != 0xffff)
                        r = {std::min(r.x0, x), std::min(r.y0, y), std::max(r.x1, x + 1), std::max(r.y1, y + 1)};
            if (r.empty()) return false;
        } else {
            gfx::Drawable* hand = const_cast<gfx::Drawable*>(rt.canvas().cursorAt(mx, my));
            if (!hand) return false;
            hand->setDestiny(w, h);
            hand->draw(onBlack);
            hand->draw(onWhite);
            r = hand->boundingBox().intersect({0, 0, w, h});
            if (r.empty()) return false;
        }
        cp.rgba = layerRgba(onBlack, onWhite, r);
        cp.w = r.x1 - r.x0, cp.h = r.y1 - r.y0, cp.x = r.x0, cp.y = r.y0, cp.hotX = mx - r.x0, cp.hotY = my - r.y0;
        return true;
    });
    // and the game's picture as it is shown, without its cursor and anything over it: its hand (Canvas::cursorAt) left
    // out of a picture composed again for it (nothing of the canvas changed); riu's and risp's cursor is never in it
    engine::state::setScreenshotCapture([&](std::vector<uint8_t>& rgb, int& w, int& h) {
        w = rt.screen.w, h = rt.screen.h;
        if (w <= 0 || h <= 0 || rt.screen.px.size() < (size_t)w * h) return false;
        gfx::Surface clean;
        const gfx::Surface* pic = &rt.screen;
        const auto& ci = rt.input();
        if (!engine::game().drawnCursor)
            if (const gfx::Drawable* hand = rt.canvas().cursorAt(ci.mouseX(), ci.mouseY())) {
                clean.resize(w, h);
                rt.canvas().composeWithout(clean, hand);
                pic = &clean;
            }
        const std::vector<uint8_t> rgba = formats::toRgba(pic->px, {});
        rgb.resize((size_t)w * h * 3);
        for (size_t i = 0; i < (size_t)w * h; i++) rgb[i * 3] = rgba[i * 4], rgb[i * 3 + 1] = rgba[i * 4 + 1], rgb[i * 3 + 2] = rgba[i * 4 + 2];
        return true;
    });
    // the picture while a state loads: the game's own (without the window's cursor) 20% darker with the note, then the
    // cursor drawn into the picture (GameProfile::drawnCursor) over it all, not darkened: on the desktop at the state's
    // point, on a page with a mouse where the real pointer is (it moves no pointer), on a touch screen's at the
    // state's point. a cursor of the system (the other games)
    // is above the window anyway, on the desktop warped to that point as the load starts
    // the picture while a state loads: the game's own 20% darker with the note. the cursor over it is
    // the state's, which is known once the game that starts from it has its first picture: until then none (the
    // running game's hand is left out of a picture composed again for it, Canvas::composeWithout, nothing of the
    // canvas changed); on that first picture the state's cursor at its point, as drawn, not darkened (withCursor),
    // then the dim goes. tag names the checks' files (BLOOMOO_LOADSHOT=FILE: FILE<tag>.png and the parts of it)
    auto composeLoading = [&](const gfx::Surface& base, bool withCursor, const std::string& tag) -> const gfx::Surface& {
        const auto& ci = rt.input();
        static const char* loadShot = std::getenv("BLOOMOO_LOADSHOT");
        // the cursor kept with the state over the dim from its first picture: where the started game will show it,
        // the state's point (the desktop, a touch screen), the real pointer on a page with a mouse (its hot point there)
        auto keptCursor = [&] {
            if (!loadCursorKnown) return;
            int x = loadCursorX, y = loadCursorY;
#ifdef __EMSCRIPTEN__
            if (!EM_ASM_INT({ return Module.touchScreen && Module.touchScreen() ? 1 : 0; }))
                x = ci.mouseX() - loadCursorHotX, y = ci.mouseY() - loadCursorHotY;
#endif
            blitRgba(loadingPicture, loadCursorRgba, loadCursorW, loadCursorH, x, y);
#ifdef __EMSCRIPTEN__
            // for the page's checks (tests/web/statemouse_e2e.js): where it went
            EM_ASM({ self.bloomooKeptCursor = Array.of($0, $1, $2, $3); }, x, y, loadCursorW, loadCursorH);
            loadCursorDrawnNow = true;
#endif
            if (!loadCursorTold) {
                loadCursorTold = true;
                std::fprintf(stderr, "state: the kept cursor %dx%d over the dim at %d,%d\n", loadCursorW, loadCursorH, x, y);
                // BLOOMOO_LOADSHOT: FILE.kept.png, the cursor as kept (checks)
                if (loadShot)
                    if (FILE* o = openHostFile(std::string(loadShot) + ".kept.png", "wb")) {
                        std::string png = formats::encodePng(loadCursorW, loadCursorH, loadCursorRgba);
                        std::fwrite(png.data(), 1, png.size(), o);
                        std::fclose(o);
                    }
            }
        };
        auto shot = [&](const gfx::Surface& s, const char* tail) {
            if (!loadShot) return;
            if (FILE* o = openHostFile(std::string(loadShot) + tag + tail, "wb")) {
                std::string png = formats::encodePng(s.w, s.h, formats::toRgba(s.px, {}));
                std::fwrite(png.data(), 1, png.size(), o);
                std::fclose(o);
            }
        };
        // the picture kept with the state: the dim drawn from it, the kept cursor and the note over it
        if (!withCursor && loadScreenKnown) {
            loadingPicture = loadScreen;
            shot(loadingPicture, ".screen.png");
            dimForLoading(loadingPicture);
            keptCursor();
            drawLoadingNote(loadingPicture);
            shot(loadingPicture, ".png");
            return loadingPicture;
        }
        // the game's own cursor, a hand its scripts draw: the top small thing drawn at its mouse (Canvas::cursorAt)
        gfx::Drawable* hand = drawnCursor ? nullptr : const_cast<gfx::Drawable*>(rt.canvas().cursorAt(ci.mouseX(), ci.mouseY()));
        if (hand && base.w == rt.screen.w && base.h == rt.screen.h) {
            static gfx::Surface onBlack, onWhite;
            loadingPicture.resize(base.w, base.h);
            rt.canvas().composeWithout(loadingPicture, hand);
            shot(base, ".before.png");
            shot(loadingPicture, ".clean.png");
            // the dim, the cursor over it, the note over both
            dimForLoading(loadingPicture);
            if (withCursor) {
                // as drawn on black and on white: its colours and what of it is see through, laid over all
                onBlack.resize(base.w, base.h);
                onWhite.resize(base.w, base.h);
                onBlack.px.assign(onBlack.px.size(), 0);
                onWhite.px.assign(onWhite.px.size(), 0xffff);
                hand->setDestiny(base.w, base.h);
                hand->draw(onBlack);
                hand->draw(onWhite);
                shot(onBlack, ".black.png");
                shot(onWhite, ".white.png");
                const gfx::Rect b = hand->boundingBox();
                pasteLayer(loadingPicture, onBlack, onWhite, b, 0, 0);
                if (loadShot) std::fprintf(stderr, "state: loading cursor %d,%d,%d,%d%s\n", b.x0, b.y0, b.x1, b.y1, tag.c_str());
            }
            if (!withCursor) keptCursor();
            drawLoadingNote(loadingPicture);
            shot(loadingPicture, ".png");
            return loadingPicture;
        }
        loadingPicture = base;
        dimForLoading(loadingPicture);
        // one the engine draws into the picture (GameProfile::drawnCursor) over the dim
        if (withCursor && drawnCursor && ci.cursorVisible) cursors.draw(loadingPicture, ci.cursorShape, ci.mouseX(), ci.mouseY());
        if (!withCursor) keptCursor();
        drawLoadingNote(loadingPicture);
        shot(loadingPicture, ".png");
        return loadingPicture;
    };
    // a race's two games side by side shown now (tasrace.h raceSplit, at the frame's end): the mouse's left half only
    bool raceSplitShown = false;
    platform::setYieldHandler([&] {
        uint64_t t0 = SDL_GetTicks();
        // a load inside a pass: the last picture again, with the cursor as it is now. ::SetCursor's shape changes
        // in the pass (the scene's BeginWaitCursor before its files: the hourglass), and the system's pointer moves
        // on while the game waits (sdl's own pointer state; a finger's point is the game's)
        const gfx::Surface* withCursor = nullptr;
        // a state loading (the game ending for it): its picture stays
        if (stateLoading && !loadingPicture.px.empty() && !opt.headless) withCursor = &loadingPicture;
        // (a race's split picture stays as it is: the player's half alone would be half of it)
        else if (drawnCursor && cursorUnder && !opt.headless && !raceSplitShown) {
            int x = rt.input().mouseX(), y = rt.input().mouseY();
            // (a tas playback's: the movie's, the game's mouse; the system's pointer is no part of it)
            if (!touchPointer && opt.events.empty() && !tasPlayback()) {
                float fx = 0, fy = 0;
                SDL_GetMouseState(&fx, &fy);
                video.toGame(fx, fy, x, y);
            }
            withCursor = drawCursorOver(*cursorUnder, x, y);
            tellCursor(withCursor ? rt.input().cursorShape : 0, x, y, true);
            if (!withCursor) withCursor = cursorUnder;
        }
        if (withCursor) video.present(*withCursor);
        else if (lastShown && !opt.headless) video.present(*lastShown);
#ifdef __EMSCRIPTEN__
        waitForBrowserFrame(hiddenFrameMs());
        // the sound goes on through the load: decoded on, and what is new handed to the worklet
        platform::pumpSoundJobs(2.0 * frameShare);
        if (mixer.active() && !stepping) webAudio(mixer);
#endif
        // (tools/webdiff.sh's build runs headless on the fixed clock: real time has no part in it)
#ifndef BLOOMOO_WEB_RAWFS
        if (!stepping && !tasRun) rt.takeBackWait((uint32_t)(SDL_GetTicks() - t0));
#endif
    });
    // what a save state holds of this loop (state/registry.h HostLoop)
    engine::state::HostLoop stateHost;
    stateHost.headless = fixedRun;
    std::unique_ptr<engine::state::Opened> stateIn = std::move(gStateToLoad);
    if (gLoadTiming) loadMark("runtime");
    if (!stateZip.empty()) {
        stateIn = std::make_unique<engine::state::Opened>();
        engine::state::Refusal why;
        if (!engine::state::open(stateZip, engine::game().key, *stateIn, why)) {
#ifdef __EMSCRIPTEN__
            // the game starts as it does without one, the page says why
            stateExit(why, "load");
            EM_ASM({ if (Module.semStateRefused) Module.semStateRefused(UTF8ToString($0)); }, why.text.c_str());
            stateIn.reset();
#else
            if (!stateFromLauncher) return gExitCode = stateExit(why, "load");
            stateExit(why, "load");
            stateIn.reset();
#endif
        }
    }
    // the exe's start-up decisions (engine/startup.cpp), then preinitializeApplication's def
    // web: a state the game could not start from. the page is told why, this game ends and a new one starts
    bool stateFailed = false;
#ifndef __EMSCRIPTEN__
    // the window outlives a game that starts again: a lock the run before left on goes (this run asks for its own),
    // the pointer first where it will be (the state's point, else sdl's own: the wand the run before followed) while
    // it is still hidden, so it never shows where sdl parked it (PointerLock::release)
    if (video.window() && SDL_GetWindowRelativeMouseMode(video.window())) {
        float lx = 0, ly = 0;
        SDL_GetMouseState(&lx, &ly);
        if (stateIn && stateIn->file.meta.hasMouse) video.toWindow(stateIn->file.meta.mouseX, stateIn->file.meta.mouseY, lx, ly);
        PointerLock(sdlLockOps(video.window(), !opt.headless && !std::getenv("BLOOMOO_HIDDENWINDOW"))).release(lx, ly);
    }
    // a state with the game's mouse (state.json mouseX / mouseY): the system's pointer goes there before the start,
    // so the redraws while it loads draw the cursor there too (the yield handler draws at the system's pointer), not
    // where it was over the box; state::placeMouse warps there again after the start (the same point, no move)
    if (stateIn && !opt.headless && !std::getenv("BLOOMOO_HIDDENWINDOW") && video.window() && !tasPlayback())
        MouseKeep::beforeStart(stateIn->file.meta, [&](int x, int y) {
            float wx = 0, wy = 0;
            if (video.toWindow(x, y, wx, wy)) SDL_WarpMouseInWindow(video.window(), wx, wy);
        });
#endif
    if (stateIn) {
        // a state: the same start with the scripts suspended, into the saved scene, then the state over it
        engine::state::LoadCtx c(rt, stateHost);
        // a command line load goes on with the saved run's input (the round trip): what was held stays held
        c.releaseHeld = opt.stateRelease;
        // the game that ended for this load was in the state's scene: its decoded pictures stand for the files' reads
        if (!keptPictures.scene.empty() && keptPictures.episode == stateIn->episode && keptPictures.scene == stateIn->scene) {
            rt.resources().keepImgs(std::move(keptPictures.imgs));
            rt.resources().keepBackground(std::move(keptPictures.bkg));
        }
        keptPictures = {};
#if defined(__EMSCRIPTEN__) && !defined(BLOOMOO_WEB_RAWFS)
        // the page's load is one by hand, a run of the checks with recorded input goes on with it
        c.releaseHeld = opt.events.empty();
        // the saved scene's files come over the network first, as its start by a goto waits for them
        // (Runtime::prepared): what its scripts can load later too, the state may hold any of it
        {
            bool sceneReady = false;
            vfs().prefetch(vfs().sceneFetch(stateIn->scene, ""), [&] { sceneReady = true; });
            while (!sceneReady) emscripten_sleep(5);
        }
        loadMark("scene files");
        if (!engine::state::start(c, engine::exeStartup(), *stateIn)) {
            stateExit(c, "load");
            std::string text = c.why.text;
            for (size_t i = 1; i < c.missing.size(); i++) text += "\n" + c.missing[i];
            EM_ASM({ if (Module.semStateFailed) Module.semStateFailed(UTF8ToString($0)); }, text.c_str());
            // what is left of the half loaded game goes without a script run (no ONDONE of it writes a save)
            objects::suspendScripts(true);
            stateFailed = true;
        }
#else
        if (!engine::state::start(c, engine::exeStartup(), *stateIn)) return gExitCode = stateExit(c, "load");
#endif
        loadMark("state applied");
        // what the start decodes in the background ends before the first pass, as it had before the save
        if (opt.headless) engine::state::settle(5000);
    } else if (!rt.boot(engine::exeStartup())) {
        std::fprintf(stderr, "cannot boot the game from %s\n", opt.data.c_str());
        return 1;
    }

    // a file that had to come over the network mid-pass: the wait is not game time
    // (the clock moves by passes alone here, see Runtime::takeBackWait)
    vfs().onBlocked = [&](uint32_t ms) {
        if (!stepping && !tasRun) rt.takeBackWait(ms);
    };
    // MOUSE SETPOSITION / MOVE: the host pointer goes there; the motion event the warp makes is
    // not input (no directinput data comes of SetCursorPos)
    bool warpPending = false;
    int warpX = 0, warpY = 0;
    // when it was made: what the queue still has from before it is where the pointer was, not where it is (a move
    // read after the warp but made before it pulled the mouse back across it)
    uint64_t warpNs = 0;
    // web: the pointer locked for a scene that recentres it (GameProfile::recentredCursor), its moves relative,
    // the fraction of a game pixel they left
    bool pointerLocked = false;
    // what sdl has been asked for (relative mode on or off), and the game's mouse kept with the pointer
    // (platform/mousekeep.h): this run's own. a game started again after a load from the box begins with neither (a
    // keep carried over from a run that ended in magic sent the pointer to that run's wand over the state's point)
    bool lockAsked = false;
    // BLOOMOO_TRACEPOINTER (checks, tests/shell/magicesc_test.sh): a line per lock taken or let go, per move the game
    // is told from the window's mouse and per warp of the system's pointer a script asks for
    static const bool tracePointer = std::getenv("BLOOMOO_TRACEPOINTER") != nullptr;
    MouseKeep keep;
    MouseKeep::Relative lockRel;
#ifndef __EMSCRIPTEN__
    // the lock taken and let go so the system's pointer never shows where sdl parks it (mousekeep.h PointerLock)
    PointerLock lock(sdlLockOps(video.window(), !opt.headless && !std::getenv("BLOOMOO_HIDDENWINDOW")));
    // the lock asked for (want) or let go. let go in the scene (the box, the focus): the pointer where the wand is (cx,
    // cy), the game's warp told of it; out of it (the scene ended) at the wand last followed, and MouseKeep's
    // leaveRecentred tells the game
    auto letGo = [&](bool want, bool recentred, int cx, int cy) {
        float wx = 0, wy = 0;
        bool ok = false;
        if (want) ok = recentred && video.toWindow(cx, cy, wx, wy) && lock.take(wx, wy);
        else if (!lock.locked() && !SDL_GetWindowRelativeMouseMode(video.window())) ok = true;
        else {
            if (!(recentred && video.toWindow(cx, cy, wx, wy)) && !lock.point(wx, wy)) SDL_GetMouseState(&wx, &wy);
            ok = lock.release(wx, wy);
        }
        if (!ok) return;
        if (tracePointer) std::fprintf(stderr, "pointer: lock %s wand %d,%d\n", want ? "taken" : "let go", cx, cy);
        lockAsked = want;
        // the scene's own warps stay off the pointer after a let go inside it too (PointerLock::warpsHeld)
        rt.input().hostWarpOff = lock.warpsHeld();
        if (!want && recentred && rt.input().warpCursor) rt.input().warpCursor(cx, cy);
    };
    auto lockHoldsHidden = [&] { return lock.holdsHidden(); };
#else
    auto lockHoldsHidden = [] { return false; };
#endif
#ifndef __EMSCRIPTEN__
    // a hidden window (BLOOMOO_HIDDENWINDOW, checks) has no pointer of its own to move: the desktop's stays
    if (!opt.headless && !std::getenv("BLOOMOO_HIDDENWINDOW"))
        rt.input().warpCursor = [&](int x, int y) {
            float wx = 0, wy = 0;
            if (tasPlayback()) {
                if (tracePointer) std::fprintf(stderr, "pointer: host warp %d,%d left out (a tas playback)\n", x, y);
                return;
            }
            if (!video.window() || !video.toWindow(x, y, wx, wy)) return;
            warpPending = true;
            warpX = x;
            warpY = y;
            warpNs = SDL_GetTicksNS();
            if (tracePointer) std::fprintf(stderr, "pointer: host warp %d,%d\n", x, y);
            SDL_WarpMouseInWindow(video.window(), wx, wy);
        };
    // the checks' hidden window: the warp told, nothing moved
    else if (tracePointer && !opt.headless)
        rt.input().warpCursor = [&](int x, int y) { std::fprintf(stderr, "pointer: host warp %d,%d\n", x, y); };
#endif
    // a loaded state's mouse (state.json mouseX / mouseY): the game's from the first pass, the real
    // pointer warped there so its next move goes on from it (what the queue has from before the warp is skipped,
    // warpNs). the page cannot move its pointer: there the game's mouse stays where the page's pointer is, a mouse's
    // or a finger's (index.html bloomooPointer, from before the game started again), the state's point is not used
#ifndef __EMSCRIPTEN__
    if (stateIn && !stateFailed) engine::state::placeMouse(rt.input(), stateIn->file.meta);
#else
    // a touch screen (index.html Module.touchScreen: no mouse) has no pointer to keep: the game's mouse goes to the
    // state's point, as the desktop's
    const bool touchPage = EM_ASM_INT({ return Module.touchScreen && Module.touchScreen() ? 1 : 0; }) != 0;
    // (a tas run's too: its state is the movie's, a seek's or a slot's load, whose mouse is the movie's; the page's
    // pointer is the player's, over the seek bar after a click there, and never the game's: it went into the game's
    // mouse and the playback parted from the movie)
    if (stateIn && !stateFailed && (touchPage || tasRun)) {
        if (stateIn->file.meta.hasMouse) rt.input().placeMouse(stateIn->file.meta.mouseX, stateIn->file.meta.mouseY);
    } else if (stateIn && !stateFailed) {
        const double px = EM_ASM_DOUBLE({
            var p = self.bloomooPointer;
            var c = Module.canvas;
            if (!p || !c) return -1e9;
            return p.x - c.getBoundingClientRect().left;
        });
        const double py = EM_ASM_DOUBLE({
            var p = self.bloomooPointer;
            var c = Module.canvas;
            if (!p || !c) return -1e9;
            return p.y - c.getBoundingClientRect().top;
        });
        int gx = 0, gy = 0;
        if (px > -1e8 && py > -1e8) {
            video.toGame((float)px, (float)py, gx, gy);
            rt.input().placeMouse(gx, gy);
        }
    }
    // a touch screen's game started from a state the page loaded:
    // the state's point holds until a finger lands
    // anew. what the browser still hands the canvas of a touch from before (the finger on the box's "load", a lift
    // over the canvas once the box has gone: sdl makes a landing of a touch pointer it does not know,
    // SDL_SendTouchMotion) is no touch of this game, and the page's pointer (index.html bloomooPointer, that tap) is
    // no mouse to keep (MouseKeep): the run begins a finger's. a canvas finger counts once the page saw a touch begin
    // after this point (web/joystick.js pointerdown, Pointers::touchFreshPending)
    bool staleTouch = false;
    if (startedFromPageState && touchPage && !stateFailed) {
        staleTouch = true;
        touchPointer = true;
        Pointers::forgetTouchFresh();
    }
#endif
#ifndef __EMSCRIPTEN__
    // a game started again in the window (a state's load, the saves replaced):
    // the window's cursor applied again and,
    // with no state's point to keep, one move at the real pointer for the first frame (pointerback.h). not for the
    // checks' scripted or hidden runs, whose mouse is theirs
    if (restarted && !opt.headless && opt.events.empty() && !std::getenv("BLOOMOO_HIDDENWINDOW") && video.window()) {
        setPointerWindow(video.window());
        pointerBack({false, !(stateIn && !stateFailed && stateIn->file.meta.hasMouse)});
    }
#endif
    bool running = !stateFailed;
    SDL_Scancode fullscreenKey = SDL_SCANCODE_UNKNOWN;  // its release is not the game's either
    EscKey escKey;
    // cmd with a left click: the middle button on a mac (cmdclick.h)
    CmdClick cmdClick(CmdClick::macHost());
#ifndef __EMSCRIPTEN__
    // the game options box (gamebox.h), the page's save box of the desktop; the window's own focus beside it
    std::unique_ptr<GameBox> gameBox;
    const std::string gameSaveDir = opt.save.empty() ? desktopSaveDir(currentGame()) : opt.save;
    if (!opt.headless || opt.loadSaveAt >= 0 || opt.dropAt >= 0 || opt.boxKeysAt >= 0) {
        gameBox = std::make_unique<GameBox>(currentGame(), opt.data, launch.w, launch.h);
        gameBox->setSaveDir(gameSaveDir);
        // its save states beside the save folder: states-<game>/, a disc's states-<game>-disc-<tag>/ (stateslots.h)
        gameBox->setStateDir(stateslots::dirBeside(currentGame(), opt.save));
        // the tas tools' rows
        gameBox->setTasRows(true);
        // the launcher's hover sound in the box and its panes, on a mixer of the box's own: the game's stays muted
        // while the box holds it (setMuted below), as before
        if (!opt.headless) gameBox->ownSound();
        // "exit to launcher" at its bottom when the launcher was shown (strictstop.h: the one the process starts again)
        gameBox->setLauncherBack(strictStopToLauncher());
    }
    bool windowFocused = true;
    // escape came with the pointer locked: the box opens after the frame's passes
    bool boxAfterPasses = false;
#endif
    // the debug overlay's right click menu (debugmenu.h): opened by the right button (two fingers held) while the
    // overlay is on, the game holds while it is open: no pass, no input to the game, the sound held
    DebugMenu debugMenu(rt);
    debugMenu.menu.screenW = launch.w;
    debugMenu.menu.screenH = launch.h;
    bool menuRightTaken = false;  // the right press the menu took: its lift is the menu's too
    bool menuWasOpen = false;
    int menuLit = -1;
    gfx::Surface menuPicture;     // the picture with the menu over it
    int menuX = 0, menuY = 0;     // the menu's pointer while the system's is locked (moved by the relative moves)
    // its open at x, y (again there when it is up): the overlay's all + hidden mode lets hidden ones be hit
    auto openMenu = [&](int x, int y) {
        debugMenu.withHidden = overlay.showsHidden();
        debugMenu.menu.handle({MenuInput::Open, x, y});
        std::string rows;
        for (auto& e : debugMenu.menu.entries()) rows += (rows.empty() ? "" : ", ") + e.label;
        std::fprintf(stderr, "debug menu: at %d,%d on %s: %s\n", x, y, debugMenu.target() ? debugMenu.target()->name().c_str() : "the background",
                     rows.c_str());
    };
    // a mouse or key event for the menu: true when it took it (the game hears nothing of it)
    auto menuEvent = [&](const SDL_Event& ev, int button) -> bool {
        auto& m = debugMenu.menu;
        const bool down = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN, up = ev.type == SDL_EVENT_MOUSE_BUTTON_UP;
        auto point = [&](float wx, float wy, int& gx, int& gy) {
            gx = rt.input().mouseX(), gy = rt.input().mouseY();
            if (pointerLocked) gx = menuX, gy = menuY;
            else video.toGame(wx, wy, gx, gy);
        };
        if (down || up) {
            int gx = 0, gy = 0;
            // with the overlay on a right click opens the animo menu, but over one of rikn MAPA's pieces, where it stays
            // the game's (debugmenu.h rightClickIsGame) and shift with it opens the menu. with the overlay off the right
            // button is the game's, as in the original
            bool gameRight = false;
            if (down && button == SDL_BUTTON_RIGHT && overlay.on() && !(SDL_GetModState() & SDL_KMOD_SHIFT)) {
                int px = 0, py = 0;
                point(ev.button.x, ev.button.y, px, py);
                gameRight = rightClickIsGame(rt, engine::game().key, rt.currentScene() ? rt.currentScene()->name() : std::string(), px, py);
            }
            if (down && button == SDL_BUTTON_RIGHT && overlay.on() && !gameRight) {
                if (pointerLocked && !m.isOpen()) menuX = rt.input().mouseX(), menuY = rt.input().mouseY();
                point(ev.button.x, ev.button.y, gx, gy);
                menuRightTaken = true;
                // (open already: again at the new point)
                openMenu(gx, gy);
                return true;
            }
            if (up && button == SDL_BUTTON_RIGHT && menuRightTaken) {
                menuRightTaken = false;
                return true;
            }
            if (!m.isOpen()) return false;
            point(ev.button.x, ev.button.y, gx, gy);
            if (button == SDL_BUTTON_LEFT) m.handle({down ? MenuInput::Press : MenuInput::Lift, gx, gy});
            return true;
        }
        if (!m.isOpen()) return false;
        if (ev.type == SDL_EVENT_MOUSE_MOTION) {
            int gx = 0, gy = 0;
            if (pointerLocked) {
                float dx = 0, dy = 0;
                if (video.moveToGame(ev.motion.xrel, ev.motion.yrel, dx, dy)) {
                    menuX = std::clamp(menuX + (int)std::lround(dx), 0, launch.w - 1);
                    menuY = std::clamp(menuY + (int)std::lround(dy), 0, launch.h - 1);
                }
            }
            point(ev.motion.x, ev.motion.y, gx, gy);
            m.handle({MenuInput::Move, gx, gy});
            return true;
        }
        if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) {
            // F1 (the overlay's next mode closes the menu with it off) and the fullscreen keys stay the window's
            if (ev.key.key == SDLK_F1 || isFullscreenKey(ev.key.key, ev.key.mod) || ev.key.scancode == fullscreenKey) return false;
            if (ev.type == SDL_EVENT_KEY_UP) {
                escKey.up(ev.key.scancode, SDL_GetTicks());
                return true;
            }
            switch (ev.key.key) {
            case SDLK_UP: m.handle({MenuInput::Up}); break;
            case SDLK_DOWN: m.handle({MenuInput::Down}); break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
            case SDLK_SPACE:
                if (!ev.key.repeat) m.handle({MenuInput::Pick});
                break;
            case SDLK_ESCAPE:
                if (!ev.key.repeat) m.handle({MenuInput::Close});
                break;
            default: break;
            }
            return true;
        }
        return false;
    };
    // the dlls' MessageBoxA from here on, as before (a run without a player has none: the call goes on)
    if (playerRun) engine::msgBoxHook() = playerBox;
    // escape's box: the page's (web/saves.js, none before a game runs), or the desktop's
    auto openGameBox = [&] {
#ifdef __EMSCRIPTEN__
        EM_ASM({ if (Module.showSaveBox) Module.showSaveBox(); });
#else
        if (gameBox && gameBox->ready()) {
            // its hover from the real pointer at once (MouseKeep::boxPoint: after a load the game's
            // mouse is the state's point, a button there was lit with the pointer elsewhere until a move)
            MouseKeep::Frame f;
            f.recentred = engine::game().recentredCursor && rt.currentScene() &&
                          engine::game().recentredCursor(*rt.currentScene(), f.cursorX, f.cursorY);
            if (!touchPointer && video.window() && SDL_GetMouseFocus() == video.window()) {
                float px = 0, py = 0;
                SDL_GetMouseState(&px, &py);
                video.toGame(px, py, f.pointerX, f.pointerY);
                f.pointerKnown = true;
            }
            int bx = 0, by = 0;
            MouseKeep::boxPoint(f, rt.input(), bx, by);
            gameBox->open(SDL_GetTicks(), bx, by);
        } else std::fprintf(stderr, "escape: the game options box has no launcher files to draw with\n");
#endif
    };
    int frame = 0;
    // (a tas relaunch: the frame after the quit's, the movie's pass numbers going on)
    if (gTasRelaunch.on && tasRun) {
        frame = gTasRelaunch.frame;
        mixedTo = fixedClock.t;
        gTasRelaunch.on = false;
    }
#ifdef __EMSCRIPTEN__
    const void* aheadScene = nullptr;  // web: the scene sceneEntered last heard of here
    int aheadRead = 0;                 // web: frames since, the values its targets depend on are read every 30
#endif
    uint32_t monkeySeed = (uint32_t)opt.monkey;
    static const bool trace = std::getenv("BLOOMOO_TRACE") != nullptr;
    uint64_t stillHash = 0;
    int stillFrames = 0;
    static const bool perf = std::getenv("BLOOMOO_PERF") != nullptr;
    double perfSum = 0, perfMax = 0, lastEngineMs = 0;
    int perfN = 0;
    // BLOOMOO_FRAMELOG=FILE: a line per frame, see frameLogLine
    FILE* frameLog = std::getenv("BLOOMOO_FRAMELOG") ? std::fopen(std::getenv("BLOOMOO_FRAMELOG"), "wb") : nullptr;
    uint64_t frameLogAt = 0;
    double frameLogEngine = 0;
    double frameEngineMs = 0;
    double frameLogBuckets[engine::PerfKinds] = {};
    bool fast = false;  // F7 held: twenty game passes per presented frame
    bool fastKey = false, fastTouch = false;  // F7 / three fingers
    bool focusActive = true, appActive = true;  // WM_ACTIVATEAPP
#ifdef __EMSCRIPTEN__
    // the page's box woke the loop for a load of a state (boxSleep): its next frame without the browser's
    bool boxWoken = false;
#endif
    // who holds which key (keymerge.h). a key of one source reaches the game unless another source holds it:
    // tell false only notes it (the keyboard's while the game takes no key)
    KeyMerge keys;
    auto sendKey = [&](KeySource s, int code, bool down, bool tell = true) {
        if (!keys.set(s, code, down) || !tell) return false;
        rt.input().key(code, down);
#ifdef __EMSCRIPTEN__
        // for the checks (tests/web/joystick_e2e.js): each key the game is told, and whose it was
        EM_ASM({ if (Module.keyTold) Module.keyTold($0, $1, $2); }, code, down ? 1 : 0, (int)s);
#endif
        return true;
    };
    uint64_t lastLoop = SDL_GetTicks();
    // the time played, for the launcher's menu of this game: real runs only, no checks
    // (BLOOMOO_PLAYCLOCK: on in a check's run too, tests/shell/dropzip_test.sh)
    PlayClock played(currentGame().key, std::getenv("BLOOMOO_PLAYCLOCK") ||
                     (!tasRun && !opt.headless && opt.frames < 0 && opt.events.empty() && !opt.monkey && opt.scene.empty()), (int64_t)std::time(nullptr));
    int cursorShown = 0;  // the shape last handed to sdl
    float cursorScale = 0;
#ifdef __EMSCRIPTEN__
    int loadingSaid = -1;  // Module.engineLoading as the page has it (-1: not said yet)
#endif
    // what the loop keeps from frame to frame: one run's own, so a game that starts again (restart.h) begins with
    // them new (they were statics of the loop, alive as long as the process). the page's too: a game started again in
    // its instance (a state's load) tells it its keys, its first pictures and its finger's key anew, as a new
    // instance's game does (gate116: joystick_e2e backTo, the keys of the scene not told after the load)
    [[maybe_unused]] engine::KeyUse shownKeys;
    [[maybe_unused]] int shownAction = 0;
    [[maybe_unused]] bool realPicture = false;
    [[maybe_unused]] int heldByFinger = 0;
    [[maybe_unused]] bool clickByFinger = false;
    TouchToggle touchToggle;
    std::vector<GestureEvent> touchLater;
    bool touchHeld = false;
    uint64_t touchHeldPass = 0;
    int touchHeldFrames = 0;
    // a finger's button let go: the pass it reached the game in, for the hover after it (below)
    bool touchUpRest = false;
    uint64_t touchUpPass = 0;
    engine::PassPacer pacer;
    double owed = 0;  // game time the real time owes, not yet run
    engine::VblankPacer vblank(kPassMs);
    uint64_t keyBefore = 0, evaluated = 0;
    uint64_t lastPresent = 0;
    int late = 0;
    double worst = 0;
    int tracedShape = -1;
    uint64_t lastEnd = 0;
    // the end of a frame: the next one's number and the headless clock's 60 hz step
    auto endFrame = [&] {
        frame++;
        fixedClock.t += (frame % 3 == 0) ? 16 : 17;
    };
    bool stateSaved = false;
    // the pass --events were last fed at, in a stepped run
    uint64_t fedPass = ~0ull;
    static const bool traceHash = std::getenv("BLOOMOO_TRACEHASH") != nullptr;
    // a shown game started from a state: no pass runs until its first picture is up, so that picture is the state's
    // own, the one kept with it and shown darkened while it loaded (no jump at the hand over). before, the first
    // loop turns ran what real time owed first, more the slower the machine: with the state's pictures still decoding
    // the game was held, then one turn ran up to 50 ms of passes and the first picture was that much on (rikwa
    // CUTSCENKI: ANN0 a frame further). the time waited is not caught up, the load's picture stays up meanwhile; at
    // most 3 s, as a scene's files are waited for
    bool stateFirst = false;
    uint64_t stateFirstSince = 0;
    if (stateIn) {
        // the loop goes on where the saved one was: at the end of the frame it saved in
        const engine::state::HostLoop& h = stateHost;
        frame = h.frame;
        // (the game's clock answers the saved time again: HostLoop::loopClock, not the clock the state's flag names)
        {
            engine::ManualClock& loop = fixedRun ? fixedClock : gameClock;
            loop.t = h.loopClock(rt.clock().now() - loop.t);
        }
        pacer.setOwed(h.pacerOwed);
        owed = h.owed;
        vblank.gap = h.vblankGap;
        vblank.flipDone = h.vblankFlipDone;
        keyBefore = rt.canvasKey();
        evaluated = rt.passCount;
        mixedTo = fixedClock.t;
        std::fprintf(stderr, "state: pacing loop %u game %u owed %.17g pacer %.17g gap %u flip %u\n", fixedRun ? fixedClock.t : gameClock.t, rt.clock().now(), owed, pacer.owed(),
                     vblank.gap, vblank.flipDone);
        // the window as the state has it (a state saved under the page's box): the loop tells the game when that
        // is no longer so, as it does when the box closes
        appActive = rt.input().appActive;
        std::fprintf(stderr, "state: loaded at frame %d pass %llu clock %u scene %s\n", frame, (unsigned long long)rt.passCount, rt.clock().now(),
                     rt.currentScene() ? rt.currentScene()->name().c_str() : "-");
#ifdef __EMSCRIPTEN__
        // for the page and its checks: the game runs from a state. with what it holds before its first pass, for the
        // checks (launcher_e2e stateMusic): the state's text (the mixer's voices) and the music (bloomoo_music), read
        // later the game has run on (a short voice of the state already over)
        EM_ASM({ (Module.semStateLoaded = { pass: $0, clock: $1, scene: UTF8ToString($2), text: UTF8ToString(_bloomoo_state_text()),
                   music: UTF8ToString(_bloomoo_music()) }); }, (double)rt.passCount, rt.clock().now(),
               rt.currentScene() ? rt.currentScene()->name().c_str() : "-");
#endif
        stateIn.reset();
        endFrame();
        lastLoop = SDL_GetTicks();
        if (opt.frames >= 0 && frame >= opt.frames) running = false;
        stateFirst = !opt.headless && !tasRun;
        stateFirstSince = lastLoop;
    }
    [[maybe_unused]] const int firstFrame = frame;
    // what a save state holds of this loop, as it is at the end of this frame's passes
    auto saveState = [&](engine::state::SaveCtx& c, engine::state::Saved& saved) {
        // (this run's kind: a load left the loaded state's here)
        stateHost.headless = fixedRun;
        stateHost.frame = frame;
        stateHost.fixedClock = fixedClock.t;
        stateHost.gameClock = gameClock.t;
        stateHost.pacerOwed = pacer.owed();
        stateHost.owed = owed;
        stateHost.vblankGap = vblank.gap;
        stateHost.vblankFlipDone = vblank.flipDone;
        // whether this pass flipped is asked at the next loop turn (afterPass): asked here, the same answer,
        // so the state holds the vblank pacing with it in
        bool asked = false;
        if (const uint32_t hz = launch.window ? 0 : engine::game().logicHz; hz && !opt.headless && evaluated != rt.passCount) {
            evaluated = rt.passCount;
            asked = true;
            const uint64_t key = rt.canvasKey();
            vblank.passed(rt.clock().now(), key != keyBefore, hz);
            keyBefore = key;
            stateHost.vblankGap = vblank.gap;
            stateHost.vblankFlipDone = vblank.flipDone;
        }
        if (!engine::state::save(c, saved)) return false;
        // the loop's pacing as it runs on from here, for the checks (tests/shell/state_pacing_test.py): a load prints
        // the same line of what it took over
        std::fprintf(stderr, "state: pacing loop %u game %u owed %.17g pacer %.17g gap %u flip %u\n", fixedRun ? fixedClock.t : gameClock.t, rt.clock().now(), owed, pacer.owed(),
                     vblank.gap, vblank.flipDone);
        // (whether the save had to ask for its own pass: the frame's last pass was not asked yet)
        if (asked) std::fprintf(stderr, "state: the save asked the vblank for its pass\n");
        return true;
    };
    // the tas tools (platform/tas.h): the pass whose frame has not ended yet (its endFrame comes before the next pass or
    // at the end of the loop turn), the passes real time owes at 1x / slow motion, the moves the game merges
    bool tasEndOwed = false;
    std::map<int, std::pair<int, int>> tasCtrlHeld;  // the ctrl presses taken for f keys, for their releases
    double tasOwed = 0;
    uint64_t tasLast = SDL_GetTicks();
    const bool tasMovesMerge = engine::game().wndProcRiu || (!engine::game().mouseDirect && !engine::game().mouseMoveEachRecord);
    gfx::Surface tasPicture;
    if (tasRun) rt.input().tap = [](const engine::HostEvent& e) { platform::tas::session()->pending.push_back(e); };
    // a tas run's sound held (the main loop): paused or waiting at the movie's end, stepping, seeking, loading or in
    // slow motion. held, the passes move the voices themselves (tasAudioPass)
    bool tasAudioHold = false, tasAudioHeldSet = false;
    auto tasHoldsAudio = [&] {
        const auto* S = platform::tas::session();
        return tasRun && S && (S->paused || S->endWaiting || S->seeking() || S->slow > 1 || S->wantLoad || S->loadingNow);
    };
    // the hold as the session asks now (a key's pause, a seek begun): at once, not a device chunk later
    auto tasAudioSync = [&] {
        const bool h = tasHoldsAudio();
        if (h == tasAudioHeldSet) return;
        tasAudioHold = tasAudioHeldSet = h;
#ifdef __EMSCRIPTEN__
        gTasAudioHold = h;
        mixer.setHeld(debugMenu.menu.isOpen() || gPageAudioHold || h);
#else
        mixer.setHeld(debugMenu.menu.isOpen() || h);
#endif
    };
    // the voices on stderr, "tas audio PASS: ..." (the "audio" tas key; a seek's landing with BLOOMOO_TAS_AUDIO)
    auto tasAudioDump = [&](int64_t pass) {
        const std::string d = mixer.describe();
        for (size_t a = 0, b; a < d.size(); a = b + 1) {
            b = d.find('\n', a);
            if (b == std::string::npos) b = d.size();
            if (b > a) std::fprintf(stderr, "tas audio %lld: %s\n", (long long)pass, d.substr(a, b - a).c_str());
        }
        // what each voice plays (the music's ring by its file) and the music as the game holds it
        const engine::MusicStream* ms = rt.musicStream();
        for (auto& v : mixer.saveState().voices) {
            const bool ring = ms && v.pcm == ms->ringPcm();
            std::fprintf(stderr, "tas audio %lld: sound %d %s%s\n", (long long)pass, v.id, ring ? "music " : "",
                         ring ? (v.pcm->stream ? v.pcm->stream->source.c_str() : "-") : v.pcm->source.c_str());
        }
        if (ms)
            std::fprintf(stderr, "tas audio %lld: music %s file %s playing %d loop %d vol %d pan %d freq %d voice %d at %u read %u\n", (long long)pass,
                         rt.lastMusic.empty() ? "-" : rt.lastMusic.c_str(), rt.musicName().empty() ? "-" : rt.musicName().c_str(),
                         (int)ms->isPlaying(), (int)ms->isLooped(), ms->volume(), ms->pan(), ms->frequency(), ms->voice(), ms->progress(), ms->sourcePos());
    };
    // a pass of a held tas run (or a checks' deviceless one): the voices moved on by its samples, 44100 / 60, silently
    auto tasAudioPass = [&] {
        if (tasMixManual || (tasAudioHeldSet && tasHoldsAudio())) mixer.advance(735);
    };
    if (tasRun) {
        // the first start: the movie's pass 0 is the next one. a slot's, the ring's or the start's load: the pass it
        // goes on at
        auto& S = *platform::tas::session();
        if (!S.loadingNow) {
            // the movie's start state's screen (its blob's screen.webp), where the screen is state
            if (!S.started && gfx::regionsActive() && !S.startPoint.blob.empty()) {
                std::string z, w, sw;
                std::vector<savezip::File> sv;
                if (platform::tas::openBlob(S.startPoint.blob, z, sv, w, &sw) && !sw.empty()) platform::tas::screenFromWebp(sw, rt.screen);
            }
            if (!S.started) S.base = frame, S.started = true;
        } else if (S.relaunching) {
            // a relaunch's start: the movie goes on at the pass after the quit, nothing cut, nothing loaded
            S.loadingNow = false;
            S.relaunching = false;
            const int64_t p = S.passOf(frame);
            if (S.seeking() && S.seekTo == p) {
                S.seekTo = -1;
                std::fprintf(stderr, "tas: seek %lld -> %lld took %.0f ms (with the game's start again)\n", (long long)S.seekFrom, (long long)p, (double)(SDL_GetTicksNS() - S.seekT0) / 1e6);
                gTasShotPending = true;
                if (tasAudioLog) tasAudioDump(p);
                if (const char* q = std::getenv("BLOOMOO_TAS_SEEKS_QUIT"); q && ++S.seeksDone >= std::atoi(q)) running = false;
            }
            if (!S.seeking()) S.say("relaunched: the game started again at pass " + std::to_string(p), SDL_GetTicks());
        } else {
            S.loadingNow = false;
            const int64_t p = S.passOf(frame);
            // the picture the regions draw on, as it was at the point (the regions themselves are in the state)
            if (S.loadingPoint.hasScreen() && gfx::regionsActive()) S.loadingPoint.unpackScreen(rt.screen);
            // a keyframe's first use: its pass's state hash is checked after that pass (the pass loop)
            S.fromKeyframe = -1;
            if (S.loadingPoint.keyframe) {
                S.fromKeyframe = p;
                std::fprintf(stderr, "tas: keyframe %lld loaded\n", (long long)p);
            }
            if (S.loadingPoint.isSlot && !S.readOnly) {
                const uint64_t rr = std::max(S.movie.rerecords, S.loadingPoint.movie.rerecords);
                S.movie = S.loadingPoint.movie;
                S.movie.rerecords = rr;
                S.checks = S.loadingPoint.checks;
            }
            if (S.seeking() && S.seekTo == p) {
                S.seekTo = -1;
                std::fprintf(stderr, "tas: seek %lld -> %lld took %.0f ms (with the game's start again)\n", (long long)S.seekFrom, (long long)p, (double)(SDL_GetTicksNS() - S.seekT0) / 1e6);
                gTasShotPending = true;
                if (tasAudioLog) tasAudioDump(p);
                if (const char* q = std::getenv("BLOOMOO_TAS_SEEKS_QUIT"); q && ++S.seeksDone >= std::atoi(q)) running = false;
            }
            if (!S.seeking()) {
                if (S.seekCuts || S.loadingPoint.isSlot) S.loadedAt(p);
                S.say("at pass " + std::to_string(p) + (S.readOnly ? " (read-only)" : ", rerecords " + std::to_string(S.movie.rerecords)), SDL_GetTicks());
            }
        }
    }
    // a point of the game to go back to, at the end of the pass just run (its frame not ended): the state with no
    // pictures and the save folder; false when this is no save point (a scene loading, ...)
    // ring: a point of the ring (kept in memory only), its blob stored, not deflated: a deflate of the state and the save
    // folder every 30 passes held the frame (ric's, 60 ms a point)
    auto tasPoint = [&](platform::tas::Point& pt, std::string& why, bool keyframe = false, bool ring = false) {
        auto& S = *platform::tas::session();
        stateHost.headless = fixedRun;
        stateHost.frame = frame;
        stateHost.fixedClock = fixedClock.t;
        stateHost.gameClock = gameClock.t;
        stateHost.pacerOwed = pacer.owed();
        stateHost.owed = owed;
        stateHost.vblankGap = vblank.gap;
        stateHost.vblankFlipDone = vblank.flipDone;
        engine::state::SaveCtx c(rt, stateHost);
        c.pictures = false;
        // (no screen in the state: a ring point keeps it beside, deflated, in memory; a keyframe beside it in its blob,
        // a lossless webp. a keyframe's time the game's pinned one: the same bytes on every run)
        c.screen = false;
        if (keyframe) c.savedAt = S.movie.time + (int64_t)(rt.clock().now() / 1000);
        c.saves = false;
        c.deflate = !ring;
        engine::state::Saved saved;
        if (!engine::state::savable(rt, c.why) || !engine::state::save(c, saved)) {
            why = c.why.text;
            return false;
        }
        pt.used = true;
        pt.next = S.passOf(frame) + 1;
        const std::vector<savezip::File> saves = platform::tas::folderFilesNow(S.saveDir);
        if (ring) {
            // stored and raw in the ring at once, packed on the packer's thread (tas.h Session::packLater)
            if (gfx::regionsActive()) pt.keepScreenRaw(rt.screen);
            pt.blob = platform::tas::stateBlob(saved.zip, saves, std::string(), false);
            if (S.packLater(pt, saved.zip, saves)) return true;
            // (no thread for it: packed here, as every point was)
            pt.screenZ.clear(), pt.screenRaw = false, pt.screenW = pt.screenH = 0;
            std::vector<savezip::Entry> e;
            std::string zwhy, inner = saved.zip;
            if (savezip::readZip(saved.zip, e, zwhy)) inner = savezip::writeZip(e, true);
            if (gfx::regionsActive()) pt.packScreen(rt.screen);
            pt.blob = platform::tas::stateBlob(inner, saves);
            return true;
        }
        if (gfx::regionsActive() && !keyframe) pt.packScreen(rt.screen);
        // (a keyframe's screen beside its state as a lossless webp, where the screen is state)
        pt.blob = platform::tas::stateBlob(saved.zip, saves, keyframe && gfx::regionsActive() ? platform::tas::screenWebp(rt.screen) : std::string());
        return true;
    };
    auto tasSaveSlot = [&] {
        auto& S = *platform::tas::session();
        platform::tas::Point pt;
        std::string why;
        if (!tasEndOwed) return S.say("no pass ran since the start or the load: advance one first", SDL_GetTicks());
        if (!tasPoint(pt, why)) return S.say("slot " + std::to_string(S.slot) + " not saved: " + why, SDL_GetTicks());
        pt.isSlot = true;
        pt.movie = S.movie;
        pt.checks = S.checks;
        S.slots[S.slot] = std::move(pt);
        S.say("saved slot " + std::to_string(S.slot) + " at pass " + std::to_string(S.slots[S.slot].next), SDL_GetTicks());
    };
    // the next pass to run
    auto tasNext = [&] { return platform::tas::session()->passOf(frame) + (tasEndOwed ? 1 : 0); };
    // to that pass: forward the movie plays fast up to it, back from the ring's point before it (the start's when
    // there is none), then fast up to it. cuts: the movie is cut there (a rerecord)
    auto tasSeek = [&](int64_t target, bool cuts) {
        auto& S = *platform::tas::session();
        const int64_t next = tasNext();
        target = std::max<int64_t>(0, target);
        S.seekCuts = cuts;
        // a seek back from the movie's end: the end's wait (atEnd's pause) is over, the movie plays on from where it
        // lands (a pause of the player's own stays)
        if (S.endWaiting && target < S.movie.length) S.endWaiting = false, S.paused = false;
        if (target == next) return;
        S.seekFrom = next;
        S.seekT0 = SDL_GetTicksNS();
        S.seekPasses = 0;
        for (auto& v : S.prof) v = 0;
        if (target > next) {
            if (S.mode == platform::tas::Session::Record) return S.say("recording: nothing to go forward to", SDL_GetTicks());
            S.seekTo = target;
            // a point of the ring well ahead: the game starts again from it rather than running every pass up to it
            // (or a keyframe's: Session::pointAt)
            if (const platform::tas::Point* pt = S.pointAt(target); pt && pt->next > next + platform::tas::Session::kRingSparse) S.wantLoad = pt;
            std::fprintf(stderr, "tas: seeking %lld -> %lld from %s %lld (ring %zu points, %zu kB)\n", (long long)next, (long long)target,
                         S.wantLoad ? (S.wantLoad->keyframe ? "keyframe" : "point") : "here", (long long)(S.wantLoad ? S.wantLoad->next : next),
                         S.ring.size(), S.ringBytes / 1024);
            return;
        }
        const platform::tas::Point* pt = S.pointAt(target);
        if (!pt) pt = &S.startPoint;
        S.wantLoad = pt;
        S.seekTo = target;
        std::fprintf(stderr, "tas: seeking %lld -> %lld from %s %lld (ring %zu points, %zu kB)\n", (long long)next, (long long)target,
                     pt == &S.startPoint ? "the start" : pt->keyframe ? "keyframe" : "point", (long long)pt->next, S.ring.size(), S.ringBytes / 1024);
    };
    auto tasKey = [&](platform::tas::Key k) {
        namespace tas = platform::tas;
        auto& S = *tas::session();
        const uint64_t now = SDL_GetTicks();
        // a race's player's game: the hud and the pause only (a load, a seek or a write would be of the player's game)
        if (S.mode == tas::Session::Live && k != tas::Key::None && k != tas::Key::Hud && k != tas::Key::Pause)
            return S.say("racing: tab again from the start, hold tab 3 s for the playback", now);
        switch (k) {
        case tas::Key::None: break;
        case tas::Key::Pause: S.paused = !S.paused; break;
        case tas::Key::Advance: S.paused = true, S.advance++; break;
        case tas::Key::Slow: S.slow = S.slow == 1 ? 2 : S.slow == 2 ? 4 : 1; break;
        case tas::Key::Save: tasSaveSlot(); break;
        case tas::Key::WriteMovie: {
            // (a read-only playback's: a new file beside the movie, never the movie played; an enhanced one's: none)
            if (S.enhancedForced) {
                S.say("enhanced playback (shift): no movie is written", now);
                break;
            }
            std::string why;
            S.ensurePath();
            if (S.writeMovie(tas::wallSeconds(), why)) {
                std::fprintf(stderr, "tas: wrote %s\n", S.path.c_str());
#ifdef __EMSCRIPTEN__
                S.say("tas downloaded: " + hostPathText(hostFsPath(S.path).filename()), now);
#else
                S.say("tas saved: " + hostPathText(hostFsPath(S.path).filename()), now);
#endif
            } else S.say("tas not saved: " + why, now);
            break;
        }
        case tas::Key::SlotNext: S.slot = S.slot % 9 + 1, S.say("slot " + std::to_string(S.slot) + (S.slots[S.slot].used ? " (pass " + std::to_string(S.slots[S.slot].next) + ")" : " (empty)"), now); break;
        case tas::Key::SlotPrev: S.slot = (S.slot + 7) % 9 + 1, S.say("slot " + std::to_string(S.slot) + (S.slots[S.slot].used ? " (pass " + std::to_string(S.slots[S.slot].next) + ")" : " (empty)"), now); break;
        case tas::Key::Load:
            if (S.slots[S.slot].used) S.wantLoad = &S.slots[S.slot];
            else S.say("slot " + std::to_string(S.slot) + " is empty", now);
            break;
        case tas::Key::Back1:
        case tas::Key::Back5: {
            const int64_t target = std::max<int64_t>(0, tasNext() - (k == tas::Key::Back1 ? 60 : 300));
            tasSeek(target, !S.readOnly);
            break;
        }
        case tas::Key::ReadOnly:
            // (an enhanced playback stays read-only: a load never cuts its movie)
            if (S.enhancedForced) S.say("enhanced playback (shift): read-only", now);
            else S.readOnly = !S.readOnly, S.say(S.readOnly ? "read-only" : "read-write", now);
            break;
        case tas::Key::Fork:
            if (S.mode == tas::Session::Record && !S.seeking()) S.say("recording already", now);
            else S.fork(tasNext(), now);
            break;
        case tas::Key::Relaunch:
            // (recording: the next pass's input, the game quits at its end and starts again; a playback relaunches
            // only where its movie says)
            if (S.mode != tas::Session::Record || S.seeking()) S.say("relaunch: recording only (a playback relaunches where its movie does)", now);
            else if (std::none_of(S.pending.begin(), S.pending.end(), [](const engine::HostEvent& e) { return e.kind == engine::HostEvent::Relaunch; })) {
                S.pending.push_back({engine::HostEvent::Relaunch, 0, 0});
                S.say("relaunch: the game quits after this pass and starts again", now);
            }
            break;
        case tas::Key::Resume:
            // (--tas-keys only) as the first key or click after the end
            if (S.endWaiting) S.resumeAtEnd(now);
            else if (S.mode == tas::Session::Play) S.resumeArmed = true;
            break;
        case tas::Key::Hud:
            // off, the status lines, the whole overlay
            if (!S.hud) S.hud = true, S.full = false;
            else if (!S.full) S.full = true;
            else S.hud = false;
            break;
        }
        // (a pause, a seek, slow motion: the sound held from this moment)
        tasAudioSync();
    };
    // --tas-bake's write, once: the played movie as it is, with the keyframes made on the way (none with a hash not
    // taken yet: the last pass of the run)
    bool tasBaked = false;
    auto tasBakeNow = [&] {
        auto& S = *platform::tas::session();
        if (tasBaked) return;
        tasBaked = true;
        std::string why;
        const std::string keep = S.path;
        S.path = opt.tasBake;
        S.keyframesOn = true;
        // (the played file's own text kept: its lines and comments as written, only the keyframes and the format new)
        std::string src;
        const bool own = S.prefixLength == 0 && savezip::readFile(opt.tasPlay, src, savezip::kMaxTotal);
        if (S.writeMovie(platform::tas::wallSeconds(), why, own ? &src : nullptr))
            std::fprintf(stderr, "tas: baked %s: %zu keyframes, %lld passes\n", opt.tasBake.c_str(), S.keyframes.size(), (long long)S.movie.length);
        else {
            std::fprintf(stderr, "tas: not baked: %s\n", why.c_str());
            gExitCode = 2;
        }
        S.path = keep;
    };
    // the race (tasrace.h):
    // what tab asked for, done at the frame's end; tab's press, held
    enum class RaceAsk { None, Start, Retry, Leave };
    RaceAsk raceAsk = RaceAsk::None;
    uint64_t tabDownAt = 0;
    bool tabHeld = false, tabHoldDone = false;
    gfx::Surface racePicture;
    // (the two side by side, tasrace.h raceSplit; the
    // ghost's frame shown, and whether the picture shown now is the split one, for the mouse: only its left half is the
    // player's game, tasrace.h raceMouse)
    platform::tas::GhostFrame raceGhostFrame;
    bool raceGhostNow = false;
    gfx::Surface raceSplitPicture;
    // the fingers that came down on the ghost's half: theirs is no touch of the player's game
    std::vector<int64_t> raceTasFingers;
    // the ghost of the race's start: this program again, headless, the movie from the state of that pass
    auto startGhost = [&] {
        auto& S = *platform::tas::session();
        namespace tas = platform::tas;
        const std::string blob = hostPathText(hostFsPath(S.tempDir.empty() ? S.saveDir : S.tempDir) / "race-start.blob");
        if (!savezip::writeFile(blob, S.racePoint.blob)) return S.say("no race: the state not written", SDL_GetTicks()), false;
        std::vector<std::string> a = {gExePath.empty() ? std::string("bloomoo") : gExePath};
        if (!opt.data.empty()) a.insert(a.end(), {"--data", opt.data});
        a.insert(a.end(), {"--headless", "--tas-play", S.playPath, "--race-ghost", blob, std::to_string(S.racePoint.next)});
        // (the ghost in the mode the playback has: enhanced forced, its too; the page's worker takes the same arguments)
        if (S.enhancedForced) a.push_back("--tas-enhanced");
        std::error_code ec;
        if (!S.verifyPath.empty() && std::filesystem::exists(hostFsPath(S.verifyPath), ec)) a.insert(a.end(), {"--tas-verify", S.verifyPath});
        else a.push_back("--tas-no-verify");
        // BLOOMOO_RACE_CHECKS=FILE (checks): each ghost's check lines into FILE-N
        if (const char* f = std::getenv("BLOOMOO_RACE_CHECKS")) {
            static int ghosts = 0;
            a.insert(a.end(), {"--tas-verify-out", std::string(f) + "-" + std::to_string(++ghosts)});
        }
        if (!gGhost) gGhost = std::make_unique<tas::Ghost>();
        std::string why;
        if (!gGhost->start(a, why)) return S.say("no race: " + why, SDL_GetTicks()), false;
        std::fprintf(stderr, "race: the ghost from pass %lld\n", (long long)S.racePoint.next);
        return true;
    };
    // esc in a playback, space or esc at its end: the game is the player's from this pass (gLiveSaveDir)
    bool tasLiveWanted = false;
    // the player takes the playback over: held at this pass (a seek given up), the state taken at the frame's end
    auto tasLiveAsk = [&] {
        auto& S = *platform::tas::session();
        if (S.seeking() && !S.loadingNow) S.seekTo = -1, S.wantLoad = nullptr;
        S.paused = true;
        tasLiveWanted = true;
        tasAudioSync();
    };
    // the tas tools' entry points in the game: the box's rows, the tas menu (shift with a right click),
    // a .tas dropped on the window (the page: its box's rows, a drop, web/index.html tasOpen). a tas starts by the game
    // starting again into it (gTasAsk, tasSetup)
#ifndef __EMSCRIPTEN__
    std::shared_ptr<FileAsk> tasDialog;
    bool tasDialogEnhanced = false;  // its row was pressed with shift held
#endif
    bool tasHereWanted = false;
    auto tasRefuse = [&](const std::string& why) {
        std::fprintf(stderr, "tas: %s\n", why.c_str());
        if (tasRun) platform::tas::session()->say(why, SDL_GetTicks());
#ifndef __EMSCRIPTEN__
        else if (gameBox) gameBox->message("tas movie", why);
#else
        else EM_ASM({ console.warn('tas: ' + UTF8ToString($0)); }, why.c_str());
#endif
    };
    auto tasRestart = [&](TasAsk a) {
        if (tasRun) gTasEndPending = true;
        if (a.game.empty()) a.game = currentGame().key;
        gRestartGame = a.game;
        gTasAsk = std::move(a);
        running = false;
    };
    // enhanced: shift was held on the row or the drop that asked for it (Session::enhancedForced)
    auto tasPlayFile = [&](const std::string& path, bool enhanced) {
        platform::tas::Movie m;
        int64_t pre = 0;
        std::string why;
        if (!platform::tas::readMovie(path, m, pre, why)) return tasRefuse(why);
        const Game* g = findGame(m.game);
        bool built = false;
        for (const Game* b : builtGames()) built = built || b == g;
        if (!g || !built) return tasRefuse("this movie is of " + m.game + ", which this build does not have: it cannot play");
        // a build, game data or tick step other than the recording's: said, and played when asked (the launcher's look,
        // the keys or the mouse; enter: play anyway)
        if (const std::string w = platform::tas::mismatch(m, opt.data); !w.empty() && !opt.headless) {
            std::fprintf(stderr, "tas: %s\n", w.c_str());
            if (!msgBoxLookRead) msgBoxLookRead = true, loadLauncherLook(opt.data, msgBoxLook);
            // BLOOMOO_TAS_ANSWER=yes|no (checks): the box answered with no box
            if (const char* a = std::getenv("BLOOMOO_TAS_ANSWER")) {
                if (std::string(a) != "yes") return (void)std::fprintf(stderr, "tas: not played\n");
            } else if (msgBoxLook.font && video.window()) {
                gfx::Surface black;
                const gfx::Surface* under = lastShown && !lastShown->px.empty() ? lastShown : nullptr;
                if (!under) {
                    black.resize(launch.w, launch.h);
                    under = &black;
                }
                MsgBoxPane pane(msgBoxLook, "tas movie", w + "\n\nplay it anyway?", under->w, under->h, {"play anyway", "cancel"});
                MsgBoxLoop loop = MsgBoxLoop::forVideo(video);
                loop.run(pane, *under, rt.input().mouseX(), rt.input().mouseY());
                if (pane.choice() != 0) return (void)std::fprintf(stderr, "tas: not played\n");
            }
        }
        tasRestart({"play", path, "", m.game, enhanced});
    };
    auto tasDo = [&](const std::string& what) {
        auto* S = platform::tas::session();
        const uint64_t now = SDL_GetTicks();
        if (what == "save" && S) tasKey(platform::tas::Key::WriteMovie);
        else if (what == "fork" && S) tasKey(platform::tas::Key::Fork);
        else if (what == "stop" && S) {
            // the movie written, the game starts again without a tas
            gTasEndPending = true;
            gRestartGame = currentGame().key;
            running = false;
        } else if (what == "start") tasRestart({"start", "", "", "", false});
        else if (what == "here" && !S) tasHereWanted = true;
        // "play+shift": the box's row pressed with shift held (gamebox.cpp), the movie then played in enhanced mode
#ifndef __EMSCRIPTEN__
        else if (what == "play" || what == "play+shift") {
            tasDialog = askOpenTas(stateslots::tasDir(currentGame(), opt.save));
            tasDialogEnhanced = what == "play+shift";
        }
#else
        else if (what == "play" || what == "play+shift")
            EM_ASM({ if (Module.tasPick) Module.tasPick(null, UTF8ToString($0), !!$1); }, currentGame().key.c_str(), what == "play+shift" ? 1 : 0);
#endif
        (void)now;
    };
    while (running) {
        // a crash point a background job came to (a decode): stopped here, on the game's thread
        objects::strictStopTake();
        SDL_Event ev;
        auto& in = rt.input();
        // a movie playing (or the ring's way back to a pass): the host's input never reaches the game; recording: the
        // host's calls are queued, the pass makes them (as a playback does)
        if (tasRun)
            in.gate = platform::tas::session()->mode == platform::tas::Session::Live ? engine::HostGate::Open
                      : platform::tas::session()->fromMovie()                       ? engine::HostGate::Block
                                                                                    : engine::HostGate::Record;
#ifdef __EMSCRIPTEN__
        // the page's: a .tas dropped or picked, a row of its box; and whether its keys are the tas tools'
        if (std::string& d = platform::tas::webDrop(); !d.empty()) {
            const std::string p = d;
            d.clear();
            const bool enh = platform::tas::webDropEnhanced();
            platform::tas::webDropEnhanced() = false;
            tasPlayFile(p, enh);
        }
        if (std::string& a = platform::tas::webAsk(); !a.empty()) {
            const std::string w = a;
            a.clear();
            tasDo(w);
        }
        EM_ASM({ Module.tasRunning = $0; }, tasRun ? 1 : 0);
#endif
        // the page's state requests (Module.semRequest: a held pass ends for one) and the stepped runs of the state
        // checks (Module.passStep: that many passes, one a frame on the fixed grid, real time and input ignored)
        bool stateWanted = false;
        int stepLeft = -1;
#ifdef __EMSCRIPTEN__
        stateWanted = !opt.headless && EM_ASM_INT({ return Module.semRequest ? 1 : 0; });
        stepLeft = opt.headless ? -1 : EM_ASM_INT({ return typeof Module.passStep === 'number' ? Math.max(0, Module.passStep | 0) : -1; });
#endif
        if (stepRegime) {
            stepLeft = (int)std::max<int64_t>(0, (int64_t)opt.passStep - (int64_t)rt.passCount);
            if (!stepLeft) break;
        }
        stepping = stepLeft >= 0;
        // the voices move with the stepped passes only, from the moment a run is asked for
        // (the page lets the device go on as soon as the box closes)
        if (!headlessMix && mixer.manual() != stepping) {
            mixer.setManual(stepping);
#ifdef __EMSCRIPTEN__
            EM_ASM({ Module.stepArmed = $0; }, stepping ? 1 : 0);
#endif
        }
        // a stepped run's events go by the pass, once each: its frames are the browser's
        if (!opt.events.empty() && (!stepping || fedPass != rt.passCount)) {
            feedScripted(opt.events, stepping ? (int)rt.passCount : frame + (tasEndOwed ? 1 : 0), rt, in);
            fedPass = rt.passCount;
        }
        if (opt.monkey && frame >= opt.monkeyFrom) feedMonkey(monkeySeed, frame, in);
#ifndef __EMSCRIPTEN__
        if (frame == opt.dropAt || (opt.dropAt >= 0 && (frame == opt.dropAt + 2 || (frame == opt.dropAt + 4 && opt.dropAnswer == "yes")))) {
            // the checks' drop and, two frames on, its answer
            SDL_Event e{};
            if (frame == opt.dropAt) {
                e.type = SDL_EVENT_DROP_FILE;
                e.drop.data = SDL_strdup(opt.dropFile.c_str());
                SDL_PushEvent(&e);
            } else {
                for (Uint32 t : {SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_UP}) {
                    SDL_Event k{};
                    k.type = t;
                    const bool yes = opt.dropAnswer == "yes";
                    k.key.scancode = yes ? SDL_SCANCODE_RETURN : SDL_SCANCODE_ESCAPE;
                    k.key.key = yes ? SDLK_RETURN : SDLK_ESCAPE;
                    k.key.down = t == SDL_EVENT_KEY_DOWN;
                    SDL_PushEvent(&k);
                }
            }
        }
        if (opt.boxKeysAt >= 0 && frame >= opt.boxKeysAt) {
            // the checks' keys: the next one of the list, a frame each
            static size_t boxKeyAt = 0;
            // where the checks' pointer is (window points): a rel: goes on from it
            static float boxKeyX = 0, boxKeyY = 0;
            // (from the start once: a frame the loop turns on without a pass, a race's or a pause's, is no new start)
            static bool boxKeysBegun = false;
            const bool boxKeysStart = frame == opt.boxKeysAt && !boxKeysBegun;
            if (boxKeysStart) boxKeyAt = 0, boxKeysBegun = true;
            // wait:MS holds the list that long (the clock's, not the frames': a race's tab held 3 s)
            static uint64_t boxKeysUntil = 0;
            if (SDL_GetTicks() < boxKeysUntil) goto boxKeysDone;
            if (opt.boxKeys.compare(boxKeyAt, 5, "wait:") == 0) {
                boxKeysUntil = SDL_GetTicks() + (uint64_t)std::atoll(opt.boxKeys.c_str() + boxKeyAt + 5);
                const size_t sp = opt.boxKeys.find(' ', boxKeyAt);
                boxKeyAt = sp == std::string::npos ? opt.boxKeys.size() : sp + 1;
                goto boxKeysDone;
            }
            {
            size_t j = opt.boxKeys.find(' ', boxKeyAt);
            const std::string k = boxKeyAt < opt.boxKeys.size() ? opt.boxKeys.substr(boxKeyAt, j == std::string::npos ? std::string::npos : j - boxKeyAt) : "";
            boxKeyAt = j == std::string::npos ? opt.boxKeys.size() : j + 1;
            // what the last frame's events left the box at, for the checks
            static bool boxKeyBefore = false;
            const bool boxKeyNow = !k.empty();
            if (boxKeysStart) boxKeyBefore = false;
            if (boxKeyBefore && gameBox && gameBox->isOpen() && gameBox->modal())
                std::fprintf(stderr, "box: scroll %d hover %d sounds %d clicks %d%s\n", gameBox->modal()->scroll(), gameBox->modal()->hover(),
                             gameBox->soundsPlayed(), gameBox->clicksPlayed(), gameBox->modal()->dragging() ? " dragging" : "");
            boxKeyBefore = boxKeyNow;
            // several in one frame, in the queue's order: A+B (a move and escape read by one poll)
            for (size_t at = 0; at <= k.size();) {
                size_t plus = k.find('+', at);
                if (plus == std::string::npos) plus = k.size();
                const std::string one = k.substr(at, plus - at);
                at = plus + 1;
                const SDL_Keycode code = one == "f1" ? SDLK_F1 : one == "escape" ? SDLK_ESCAPE : one == "up" ? SDLK_UP : one == "down" ? SDLK_DOWN : one == "left" ? SDLK_LEFT : one == "right" ? SDLK_RIGHT : one == "return" ? SDLK_RETURN : one == "space" ? SDLK_SPACE : one == "tab" ? SDLK_TAB : SDLK_UNKNOWN;
                // tabdown / tabup: tab's press or its release alone (a hold: the race's 3 s)
                if (one == "tabdown" || one == "tabup") {
                    SDL_Event e{};
                    e.type = one == "tabdown" ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
                    e.key.scancode = SDL_SCANCODE_TAB;
                    e.key.key = SDLK_TAB;
                    e.key.down = one == "tabdown";
                    SDL_PushEvent(&e);
                }
                // the mouse as sdl gives it, at picture pixels: press:X,Y move:X,Y lift:X,Y (the left button), wheel:DY,
                // warp:X,Y (the system's pointer moved there), rel:DX,DY (a move that far from sdl's point, as a locked
                // pointer's or a hand's: its xrel, yrel told)
                const size_t colon = one.find(':');
                if (colon != std::string::npos) {
                    const std::string what = one.substr(0, colon), arg = one.substr(colon + 1);
                    const int ax = std::atoi(arg.c_str());
                    const size_t comma = arg.find(',');
                    const int ay = comma == std::string::npos ? 0 : std::atoi(arg.c_str() + comma + 1);
                    float wx = 0, wy = 0;
                    video.toWindow(ax, ay, wx, wy);
                    if (what == "shift") SDL_SetModState(ax ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE);
                    // row:LABEL (its spaces as _): the box's row pressed as a click presses it, the mod state as it is
                    if (what == "row" && gameBox) {
                        std::string label = arg;
                        std::replace(label.begin(), label.end(), '_', ' ');
                        std::fprintf(stderr, "box: row %s %s\n", label.c_str(), gameBox->pressRow(label) ? "pressed" : "not there");
                    }
                    SDL_Event e{};
                    if (what == "wheel") {
                        e.type = SDL_EVENT_MOUSE_WHEEL;
                        e.wheel.y = (float)std::atof(arg.c_str());
                        e.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
                    } else if (what == "warp") {
                        // the system's pointer put there (its motion as sdl makes it, SDL_GetMouseState with it)
                        SDL_WarpMouseInWindow(video.window(), wx, wy);
                    } else if (what == "move") {
                        e.type = SDL_EVENT_MOUSE_MOTION;
                        e.motion.x = wx, e.motion.y = wy;
                        e.motion.state = SDL_GetMouseState(nullptr, nullptr);
                        boxKeyX = wx, boxKeyY = wy;
                    } else if (what == "rel") {
                        float ox = 0, oy = 0;
                        video.toWindow(0, 0, ox, oy);
                        e.type = SDL_EVENT_MOUSE_MOTION;
                        e.motion.xrel = wx - ox, e.motion.yrel = wy - oy;
                        boxKeyX += e.motion.xrel, boxKeyY += e.motion.yrel;
                        e.motion.x = boxKeyX, e.motion.y = boxKeyY;
                        e.motion.state = SDL_GetMouseState(nullptr, nullptr);
                    } else if (what == "press" || what == "lift" || what == "rpress" || what == "rlift") {
                        // rpress, rlift: the right button (shift:1 / shift:0 holds shift or lets it go)
                        const bool press = what == "press" || what == "rpress";
                        e.type = press ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                        e.button.button = what[0] == 'r' ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
                        e.button.down = press;
                        e.button.clicks = 1;
                        e.button.x = wx, e.button.y = wy;
                    }
                    if (e.type) {
                        e.common.timestamp = SDL_GetTicksNS();
                        SDL_PushEvent(&e);
                    }
                }
                if (code != SDLK_UNKNOWN)
                    for (Uint32 t : {SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_UP}) {
                        SDL_Event e{};
                        e.type = t;
                        e.key.scancode = SDL_GetScancodeFromKey(code, nullptr);
                        e.key.key = code;
                        e.key.down = t == SDL_EVENT_KEY_DOWN;
                        SDL_PushEvent(&e);
                    }
            }
            }
        boxKeysDone:;
        }
        if (frame == opt.loadSaveAt && gameBox) {
            openGameBox();
            gameBox->loadFile(opt.loadSaveZip);
        }
#endif
        if (frame == opt.escAt)
            for (Uint32 t : {SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_UP}) {
                SDL_Event k{};
                k.type = t;
                k.key.scancode = SDL_SCANCODE_ESCAPE;
                k.key.key = SDLK_ESCAPE;
                k.key.down = t == SDL_EVENT_KEY_DOWN;
                SDL_PushEvent(&k);
            }
        while (SDL_PollEvent(&ev)) {
#ifdef __EMSCRIPTEN__
            webEscAlias(ev);  // § and ` are escape (esckey.h)
#endif
            // a tas run's ctrl keys are the f keys they stand for, the ctrl keys alone nobody's
            if (tasRun && platform::tas::ctrlKeys(ev, tasCtrlHeld)) continue;
            // the button the game hears, decided for every press and release, the ones it does not get too (cmdclick.h)
            int gameButton = 0;
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP)
                gameButton = cmdClick.button(ev.button.button, ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN, CmdClick::cmdIn(SDL_GetModState()));
            // the DirectInput mouse and keyboard are DISCL_FOREGROUND (flags 6 at 0x100d495b /
            // 0x100d4e1b): while another window is active nothing reaches the game
            bool device = ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP ||
                          ev.type == SDL_EVENT_MOUSE_MOTION || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                          ev.type == SDL_EVENT_MOUSE_BUTTON_UP;
#ifndef __EMSCRIPTEN__
            // a zip dropped on the window: its pane over the game (dropzip.h), nothing before a confirmation
            if (ev.type == SDL_EVENT_DROP_FILE) {
                if (ev.drop.data) {
                    // a tas movie: it plays in the game its header names (the game starts again into it)
                    const std::string path = fromSdlPath(ev.drop.data);
                    if (path.size() > 4 && (path.compare(path.size() - 4, 4, ".tas") == 0 || path.compare(path.size() - 4, 4, ".TAS") == 0)) {
                        // (shift held as it is dropped: enhanced, as on the row)
                        tasPlayFile(path, platform::tas::shiftHeld());
                        continue;
                    }
                }
                if (gameBox && gameBox->ready() && ev.drop.data) {
                    const std::string path = fromSdlPath(ev.drop.data);
                    dropzip::Where w;
                    w.inGame = true;
                    w.game = currentGame().key;
                    w.release = engine::state::runRelease();
                    for (const Game* b : builtGames()) w.built.push_back(b->key);
                    // a zip of a game's data, known by its names read in place (any size): its refusal
                    if (dropzip::isGameDataFile(path)) {
                        dropzip::Found f;
                        f.kind = dropzip::Kind::GameData;
                        gameBox->dropped(f, w, rt.input().mouseX(), rt.input().mouseY());
                        continue;
                    }
                    std::string buf;
                    savezip::readFile(path, buf, savezip::kMaxTotal);
                    gameBox->dropped(buf, w, SDL_GetTicks(), rt.input().mouseX(), rt.input().mouseY());
                }
                continue;
            }
            // the box up: the wheel (a trackpad's two fingers) scrolls its list of states
            if (ev.type == SDL_EVENT_MOUSE_WHEEL && gameBox && gameBox->isOpen()) {
                gameBox->wheel(ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -ev.wheel.y : ev.wheel.y);
                continue;
            }
            // and a finger is its pointer as the mouse is (one: the first that lands while it is up), a drag of it
            // scrolls the list
            const bool boxFingerEvent = (ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_FINGER_MOTION || ev.type == SDL_EVENT_FINGER_UP ||
                                         ev.type == SDL_EVENT_FINGER_CANCELED) && gameBox && gameBox->isOpen();
            // a trackpad's fingers are no pointer of the box: sdl on macos sends each finger on it
            // as a touch of an indirect device, at the pad's place stretched over the window, beside the mouse
            // events the same hand makes. taken as the box's finger, its press and moves went to other places than
            // the mouse's and a hold and move of the mouse never dragged the list. the box takes none of them
            if (boxFingerEvent && !GameBox::takesFinger(SDL_GetTouchDeviceType(ev.tfinger.touchID))) continue;
            if (boxFingerEvent && ev.tfinger.touchID != SDL_MOUSE_TOUCHID && ev.tfinger.touchID != SDL_PEN_TOUCHID) {
                static SDL_FingerID boxFinger = 0;
                int ww = 0, wh = 0, gx = 0, gy = 0;
                float wx = 0, wy = 0;
                SDL_GetWindowSize(video.window(), &ww, &wh);
                Pointers::fingerAt(ev, ww, wh, wx, wy);
                video.toGame(wx, wy, gx, gy);
                if (ev.type == SDL_EVENT_FINGER_DOWN && !boxFinger) {
                    boxFinger = ev.tfinger.fingerID;
                    gameBox->pointer(0, gx, gy);
                    gameBox->pointer(1, gx, gy);
                } else if (ev.tfinger.fingerID == boxFinger) {
                    if (ev.type == SDL_EVENT_FINGER_MOTION) gameBox->pointer(0, gx, gy);
                    else {
                        // a cancel presses nothing
                        if (ev.type == SDL_EVENT_FINGER_UP) gameBox->pointer(2, gx, gy);
                        else gameBox->cancelPointer();
                        boxFinger = 0;
                    }
                }
                continue;
            }
            // the box up: the keys and the mouse are its own (the game holds, as behind the page's box)
            if (device && gameBox && gameBox->isOpen()) {
                if (ev.type == SDL_EVENT_KEY_UP) sendKey(KeySource::Keyboard, dikFromSdl(ev.key.scancode), false, false);
                if (ev.type == SDL_EVENT_KEY_DOWN) {
                    if (isFullscreenKey(ev.key.key, ev.key.mod)) video.toggleFullscreen();
                    // the opening press's repeats close nothing
                    else if (!ev.key.repeat) gameBox->key(ev.key.key);
                } else if (ev.type == SDL_EVENT_KEY_UP) {
                    escKey.up(ev.key.scancode, SDL_GetTicks());
                } else {
                    // none made while the pointer was locked or before its let go: their point is sdl's own or the
                    // parked one, not the pointer's (PointerLock::boxTakes)
                    if (ev.type == SDL_EVENT_MOUSE_MOTION && !lock.boxTakes(ev.motion.timestamp)) continue;
                    if (ev.type == SDL_EVENT_MOUSE_MOTION) lock.freeMove();
                    float wx = ev.type == SDL_EVENT_MOUSE_MOTION ? ev.motion.x : ev.button.x;
                    float wy = ev.type == SDL_EVENT_MOUSE_MOTION ? ev.motion.y : ev.button.y;
                    int gx = 0, gy = 0;
                    video.toGame(wx, wy, gx, gy);
                    int kind = ev.type == SDL_EVENT_MOUSE_MOTION ? 0 : ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? 1 : 2;
                    if (kind == 0 || ev.button.button == SDL_BUTTON_LEFT) gameBox->pointer(kind, gx, gy);
                }
                continue;
            }
#endif
            if (device && !stepping && menuEvent(ev, gameButton)) {
                // a key or button held from before the menu goes up for the game too: none stays down after it
                if (ev.type == SDL_EVENT_KEY_UP) sendKey(KeySource::Keyboard, dikFromSdl(ev.key.scancode), false);
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                    const int b = gameButton == SDL_BUTTON_LEFT ? 0 : gameButton == SDL_BUTTON_RIGHT ? 1 : 2;
                    if (in.buttonDown(b)) in.mouseButton(b, false);
                }
                continue;
            }
            if (device && (!in.appActive || stepping)) {
                // a key let go meanwhile is no longer the keyboard's, the game hears nothing as before
                if (ev.type == SDL_EVENT_KEY_UP) sendKey(KeySource::Keyboard, dikFromSdl(ev.key.scancode), false, false);
                continue;
            }
            // a playback's seek bar (the hud's bottom line): the pointer over it is the bar's, never the game's
            if (tasRun && !opt.headless &&
                (ev.type == SDL_EVENT_MOUSE_MOTION || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP)) {
                auto& S = *platform::tas::session();
                const bool shown = S.hud && (S.mode == platform::tas::Session::Play || S.seeking());
                const float fx = ev.type == SDL_EVENT_MOUSE_MOTION ? ev.motion.x : ev.button.x;
                const float fy = ev.type == SDL_EVENT_MOUSE_MOTION ? ev.motion.y : ev.button.y;
                int gx = 0, gy = 0;
                video.toGame(fx, fy, gx, gy);
                const int h = rt.screen.h > 0 ? rt.screen.h : launch.h, w = rt.screen.w > 0 ? rt.screen.w : launch.w;
                const bool on = shown && gy >= h - platform::tas::kBarH && gy < h;
                if (ev.type == SDL_EVENT_MOUSE_MOTION) S.barX = on || S.barDrag ? std::clamp(gx, 0, w - 1) : -1;
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && on && ev.button.button == SDL_BUTTON_LEFT) {
                    S.barDrag = true;
                    S.barX = gx;
                    continue;
                }
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && S.barDrag) {
                    S.barDrag = false;
                    tasSeek(platform::tas::barPass(S, w, gx), false);
                    continue;
                }
                if (S.barDrag || on) continue;
            }
            // a playback's own keys (a video player's): left / right a seek back / forward 5 s (shift:
            // 1 s), space pause; paused, right one pass on and left one pass back. a playback's game takes no live
            // input, so they are never the game's; recording, they are the game's keys as ever (tas.h playKey)
            if (tasRun && (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) && platform::tas::isPlayKey(ev.key.key)) {
                auto& S = *platform::tas::session();
                if (S.mode == platform::tas::Session::Play || S.seeking()) {
                    if (ev.type == SDL_EVENT_KEY_DOWN && (!ev.key.repeat || ev.key.key != SDLK_SPACE)) {
                        const bool shift = (ev.key.mod & SDL_KMOD_SHIFT) != 0;
                        const int64_t next = S.seeking() ? S.seekTo : tasNext(), step = shift ? 60 : 300;
                        // (space at the movie's end: the game the player's from there, as escape)
                        if (ev.key.key == SDLK_SPACE && S.endWaiting) tasLiveAsk();
                        else if (ev.key.key == SDLK_SPACE) tasKey(platform::tas::Key::Pause);
                        else if (ev.key.key == SDLK_RIGHT) {
                            if (S.paused && !S.seeking()) tasKey(platform::tas::Key::Advance);
                            else tasSeek(std::min<int64_t>(next + step, S.movie.length), false);
                        } else if (S.paused && !S.seeking()) tasSeek(next - 1, false);
                        else tasSeek(next - step, false);
                    }
                    continue;
                }
            }
            // a playback waiting at its end: the first key or click to the game records on from there (tas.h
            // resumeAtEnd), and is the new pass's input
            if (tasRun && platform::tas::session()->endWaiting &&
                ((ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat && !platform::tas::isTasKey(ev.key.key) && ev.key.key != SDLK_ESCAPE) ||
                 ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN)) {
                platform::tas::session()->resumeAtEnd(SDL_GetTicks());
                in.gate = engine::HostGate::Record;
            }
            // the race's tab (never the game's, neither the one that starts a race nor any during it): let go after a
            // press shorter than 3 s, a race from this pass in a playback, the race again from its start in a race;
            // held 3 s in a race, the playback again (the frame's end does it, raceAsk)
            if (tasRun && (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) && ev.key.key == SDLK_TAB &&
                !platform::tas::session()->raceGhost &&
                (platform::tas::session()->mode != platform::tas::Session::Record)) {
                auto& S = *platform::tas::session();
                if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat && !tabHeld) {
                    tabHeld = true;
                    tabHoldDone = false;
                    tabDownAt = SDL_GetTicks();
                } else if (ev.type == SDL_EVENT_KEY_UP && tabHeld) {
                    tabHeld = false;
                    if (!tabHoldDone) raceAsk = S.mode == platform::tas::Session::Live ? RaceAsk::Retry : RaceAsk::Start;
                }
                continue;
            }
            if (!pointers.mouseAllowed(ev)) continue;
            // the time played written down before the app may go without a word (a quit, cmd-q, sigterm, which sdl
            // makes a quit, the system ending it, the background, the window going away or out of focus). a kill
            // loses at most what came since the last checkpoint (kPlaySaveMs)
            switch (ev.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_TERMINATING:
            case SDL_EVENT_WILL_ENTER_BACKGROUND:
            case SDL_EVENT_DID_ENTER_BACKGROUND:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            case SDL_EVENT_WINDOW_HIDDEN:
            case SDL_EVENT_WINDOW_MINIMIZED:
            case SDL_EVENT_WINDOW_FOCUS_LOST: played.flush(); break;
            default: break;
            }
            switch (ev.type) {
            case SDL_EVENT_QUIT: running = false; break;
            // WM_ACTIVATEAPP -> CWindow::OnActivateApp (FUN_00406fa0 case 0x1c); the sound goes
            // quiet with the focus (Mixer::setMuted)
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
            case SDL_EVENT_WINDOW_FOCUS_LOST:
#ifndef __EMSCRIPTEN__
                // a timed run stays active behind other windows, it has no 100 ms sleeps in it
                windowFocused = ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED || frameLog;
                // back from another app:
                // the window heard none of the pointer's moves meanwhile, one move at it now (pointerback.h).
                // a scene that locks the pointer (magic) keeps its own cursor where it was: the lock is taken again
                // below, a locked pointer's place means nothing
                if (ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED && !opt.headless && opt.events.empty() && video.window()) {
                    int cx = 0, cy = 0;
                    const bool locks = !(gameBox && gameBox->isOpen()) && engine::game().recentredCursor && rt.currentScene() &&
                                       engine::game().recentredCursor(*rt.currentScene(), cx, cy);
                    setPointerWindow(video.window());
                    pointerBack({false, !locks});
                }
#endif
                break;
            case SDL_EVENT_KEY_DOWN:
                // GetKeyState(VK_CAPITAL)'s toggle, which ric's CKeyboard::onChar 0x100310a0 reads
                if (in.capsLock != ((ev.key.mod & SDL_KMOD_CAPS) != 0) || in.numLock != ((ev.key.mod & SDL_KMOD_NUM) != 0))
                    in.setLocks((ev.key.mod & SDL_KMOD_CAPS) != 0, (ev.key.mod & SDL_KMOD_NUM) != 0);
                // a playback's escape (at any pass, its end too): the game is the player's from this pass, live, no
                // recording, no file (tasLiveWanted)
                if (tasRun && ev.key.key == SDLK_ESCAPE && !ev.key.repeat && (platform::tas::session()->mode == platform::tas::Session::Play || platform::tas::session()->seeking())) {
                    tasLiveAsk();
                    break;
                }
                // the tas tools' keys (and escape: no box over a tas run) are never the game's
                if (tasRun && platform::tas::isTasKey(ev.key.key)) {
                    if (!ev.key.repeat || ev.key.key == SDLK_F3) tasKey(platform::tas::keyOf(ev.key.key, (ev.key.mod & SDL_KMOD_SHIFT) != 0));
                    break;
                }
                // escape: the game options box or the game's (esckey.h)
                if (escKey.down(ev.key.scancode, ev.key.repeat, SDL_GetTicks())) break;
                if (ev.key.repeat) {
                    // ric's window procedure ticks the keyboard on the system's repeated WM_KEYDOWN too
                    if (!isFullscreenKey(ev.key.key, ev.key.mod) && ev.key.key != SDLK_F1 && ev.key.key != SDLK_F7)
                        in.keyRepeat(dikFromSdl(ev.key.scancode));
                    break;
                }
                if (isFullscreenKey(ev.key.key, ev.key.mod)) {
                    fullscreenKey = ev.key.scancode;
#ifndef __EMSCRIPTEN__
                    // the web page toggles fullscreen itself from its keydown handler
                    video.toggleFullscreen();
#endif
                    break;
                }
                if (ev.key.key == SDLK_F1) {
                    overlay.toggle();
                    break;
                }
                if (ev.key.key == SDLK_F7) {
                    fastKey = true;
                    break;
                }
                sendKey(KeySource::Keyboard, dikFromSdl(ev.key.scancode), true);
#ifdef __EMSCRIPTEN__
                // the presses the game got, by dinput code, for the page's checks (tests/web/escmenu_e2e.js)
                EM_ASM({ var k = Module.gameKeys || (Module.gameKeys = {}); k[$0] = (k[$0] || 0) + 1; }, dikFromSdl(ev.key.scancode));
#endif
                break;
            case SDL_EVENT_KEY_UP:
                if (in.capsLock != ((ev.key.mod & SDL_KMOD_CAPS) != 0) || in.numLock != ((ev.key.mod & SDL_KMOD_NUM) != 0))
                    in.setLocks((ev.key.mod & SDL_KMOD_CAPS) != 0, (ev.key.mod & SDL_KMOD_NUM) != 0);
                if (tasRun && platform::tas::isTasKey(ev.key.key)) break;
                if (escKey.up(ev.key.scancode, SDL_GetTicks())) break;
                if (ev.key.scancode == fullscreenKey) {
                    fullscreenKey = SDL_SCANCODE_UNKNOWN;
                    break;
                }
                if (ev.key.key == SDLK_F7) fastKey = false;
                if (ev.key.key == SDLK_F1 || ev.key.key == SDLK_F7 || ev.key.key == SDLK_F11) break;
                sendKey(KeySource::Keyboard, dikFromSdl(ev.key.scancode), false);
                break;
            case SDL_EVENT_MOUSE_MOTION: {
                int gx = in.mouseX(), gy = in.mouseY();
                video.toGame(ev.motion.x, ev.motion.y, gx, gy);
                // a race's split picture: its right half is the ghost's, no part of the player's game; a move there takes
                // the game's mouse to its right edge (tasrace.h raceMouse)
                if (raceSplitShown && !pointerLocked) gx = platform::tas::raceMouse(gx, rt.screen.w).x;
#ifndef __EMSCRIPTEN__
                // the free pointer's own move: no locked one from before waits on (PointerLock::freeMove)
                if (!pointerLocked) lock.freeMove();
#endif
                // off the picture (a drag out of it, the black around it) as it is, outside 0..799 / 0..599:
                // CDXMouse::tick 0x10001b59 takes GetCursorPos through ScreenToClient, no limit of its own
                if (pointerLocked) {
                    // the locked pointer's moves from where the mouse is, as a mouse under the game's warps moves (the
                    // picture is the screen: the pointer stops at its edges)
                    float mx = ev.motion.xrel, my = ev.motion.yrel;
#ifndef __EMSCRIPTEN__
                    // one made before the lock was taken and read after it waits for the first made after it
                    // (PointerLock::lockedMove)
                    if (!lock.lockedMove(ev.motion.timestamp, mx, my)) break;
#endif
                    float dx = 0, dy = 0;
                    if (!video.moveToGame(mx, my, dx, dy)) break;
                    if (!lockRel.step(dx, dy, in.mouseX(), in.mouseY(), launch.w, launch.h, gx, gy)) break;
                } else if (warpPending) {
                    if (ev.motion.timestamp < warpNs) break;
                    // the warp's own motion, at its point give or take the rounding to the window's points
                    warpPending = false;
                    if (std::abs(gx - warpX) <= 1 && std::abs(gy - warpY) <= 1) break;
                }
                if (tracePointer) std::fprintf(stderr, "pointer: game move %d,%d %s\n", gx, gy, pointerLocked ? "locked" : "absolute");
                in.mouseMoved(gx, gy);
                touchPointer = false;
                pointerSeen = true;
                break;
            }
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP: {
                int gx = in.mouseX(), gy = in.mouseY();
                // a locked pointer clicks where its moves took the mouse
                if (!pointerLocked) video.toGame(ev.button.x, ev.button.y, gx, gy);
                // a race's split picture: a press on the ghost's half is left out, a release reaches the game at its
                // right edge (no button stays down; tasrace.h raceMouse)
                if (raceSplitShown && !pointerLocked) {
                    const auto rm = platform::tas::raceMouse(gx, rt.screen.w);
                    if (tracePointer)
                        std::fprintf(stderr, "pointer: race %s at %d,%d%s\n", ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? "press" : "release", rm.onTas ? gx : rm.x,
                                     gy, rm.onTas ? (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? " on the tas's half, left out" : " on the tas's half, at the edge") : "");
                    if (rm.onTas && ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) break;
                    gx = rm.x;
                }
                if (gx != in.mouseX() || gy != in.mouseY()) in.mouseMoved(gx, gy);
                int b = gameButton == SDL_BUTTON_LEFT ? 0 : gameButton == SDL_BUTTON_RIGHT ? 1 : 2;
                in.mouseButton(b, ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
                // the press itself still comes through DirectInput; the window procedure
                // also gets WM_LBUTTONDBLCLK for the second one of a pair
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && isLButtonDblClk(b, ev.button.clicks))
                    in.postLButtonDblClk(gx, gy);
                break;
            }
            case SDL_EVENT_FINGER_DOWN:
            case SDL_EVENT_FINGER_MOTION:
            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_CANCELED:
#ifdef __EMSCRIPTEN__
                // after a state's load on a touch screen: the canvas's fingers from before it go, a new touch ends it
                if (staleTouch && (int64_t)ev.tfinger.fingerID < Pointers::pageFingerBase && ev.tfinger.touchID != SDL_MOUSE_TOUCHID &&
                    ev.tfinger.touchID != SDL_PEN_TOUCHID) {
                    if (ev.type != SDL_EVENT_FINGER_DOWN || !Pointers::touchFreshPending()) break;
                    staleTouch = false;
                }
#endif
                // a race's split picture: a finger that comes down on the ghost's half is no touch of the player's game,
                // nor are its moves and its lift
                if (raceSplitShown || !raceTasFingers.empty()) {
                    const int64_t id = (int64_t)ev.tfinger.fingerID;
                    auto it = std::find(raceTasFingers.begin(), raceTasFingers.end(), id);
                    if (it != raceTasFingers.end()) {
                        if (ev.type == SDL_EVENT_FINGER_UP || ev.type == SDL_EVENT_FINGER_CANCELED) raceTasFingers.erase(it);
                        break;
                    }
                    if (ev.type == SDL_EVENT_FINGER_DOWN && raceSplitShown) {
                        int ww = 0, wh = 0, fx = 0, fy = 0;
                        float wx = 0, wy = 0;
                        SDL_GetWindowSize(video.window(), &ww, &wh);
                        Pointers::fingerAt(ev, ww, wh, wx, wy);
                        video.toGame(wx, wy, fx, fy);
                        if (platform::tas::raceMouse(fx, rt.screen.w).onTas) {
                            raceTasFingers.push_back(id);
                            break;
                        }
                    }
                }
                if (!stepping) pointers.finger(ev, video, in.mouseX(), in.mouseY());
                break;
            default: break;
            }
        }
#ifdef __EMSCRIPTEN__
        // a page loses focus to things that are not another window (ios's three finger
        // editing bar, the address bar): only a hidden page counts as the window gone. the
        // page's save box (web/saves.js) holds the game the same way while it is open
        // what GAME^EXIT sets, for the page's checks (tests/web/launcher_e2e.js)
        if (rt.app() && EM_ASM_INT({ return Module.exitRequest ? 1 : 0; })) rt.app()->exitRequested = true;
        // the page's load of a save state (web/saves.js semLoad, the state in Module.semStateIn, checked by this game):
        // the game ends and starts again from it in this instance, as the desktop's box loads one (runMain's loop),
        // not in a new instance (statefast 2026-11-17: some 170 ms of the load were the new instance's)
        if (EM_ASM_INT({ var a = Module.stateInPlace && Module.semStateIn; Module.stateInPlace = 0; return a ? 1 : 0; })) {
            loadMark("request");
            gRestartGame = currentGame().key;
            running = false;
            // no pass of this game after the load was asked, no wait for the next frame
            break;
        }
        focusActive = opt.headless || EM_ASM_INT({ return document.visibilityState !== 'hidden' && !Module.saveBoxOpen ? 1 : 0; });
#endif
#ifndef __EMSCRIPTEN__
        // the box up holds the game as the window in the background does (the page's box the same)
        focusActive = windowFocused && !(gameBox && gameBox->isOpen());
        // (the box's last pane, "saves replaced", may close before the end is taken: the end is looked at either way)
        if (gameBox && (gameBox->isOpen() || gameBox->endGame())) {
            if (gameBox->isOpen()) gameBox->tick(SDL_GetTicks());
            // "exit to launcher": the game ends as closing the window ends it (the launcher's "exit game" pushes the same
            // quit), then runMain starts the launcher again
            if (const std::string t = gameBox->takeTas(); !t.empty()) {
                gameBox->close();
                tasDo(t);
            }
            if (gameBox->takeToLauncher()) {
                gameBox->close();
                gToLauncherAfter = true;
                SDL_Event q{};
                q.type = SDL_EVENT_QUIT;
                q.common.timestamp = SDL_GetTicksNS();
                SDL_PushEvent(&q);
            }
            // saves loaded: the game ends and starts again in this window (runMain writes them again in between)
            if (gameBox->takeEndGame()) {
                gameBox->close();
                if (rt.app()) rt.app()->exitRequested = true;
                setSavesAfterGame(gameSaveDir, gameBox->replaced(), gameBox->settingsAfter());
                gPlayAfterGame = currentGame().key;
                gPlayAfter = gameBox->playAfter();
                gStatesAfterDir = gameBox->stateDir();
                gStatesAfter = gameBox->statesAfter();
                gRestartGame = currentGame().key;
                std::fprintf(stderr, "load save: %zu files, the game starts again\n", gameBox->replaced().size());
            }
            // a dropped state confirmed: checked by this game as the save box's load is, then the game ends and
            // starts again from it (as --state-load-at); refused, the pane says why and the game goes on
            std::string dropped;
            if (gameBox->takeState(dropped)) {
                loadMark("request");
                // the load shows from here on: the game's picture without the box, 20% black over
                // it and "loading save state..." in the middle. it stays up through the check, the end of this game
                // and the start of the next, whose first picture takes its place (a refusal's next frame the same)
                stateLoading = true;
                {
                    // its point first (the json alone is read before the check): the system's pointer goes there at
                    // once, for the whole load (MouseKeep::beforeStart, as the start does again)
                    engine::state::File peek;
                    engine::state::Refusal peekWhy;
                    engine::state::readZip(dropped, std::string(), peek, peekWhy);
                    loadingMouseOf(peek.meta);
                    loadCursorOf(peek);
                    if (!opt.headless && !std::getenv("BLOOMOO_HIDDENWINDOW") && video.window())
                        MouseKeep::beforeStart(peek.meta, [&](int x, int y) {
                            float wx = 0, wy = 0;
                            if (video.toWindow(x, y, wx, wy)) SDL_WarpMouseInWindow(video.window(), wx, wy);
                        });
                }
                if (!opt.headless) {
                    video.present(composeLoading(overlay.compose(rt), false, ""));
                    std::fprintf(stderr, "state: loading shown at frame %d, the cursor at %d,%d\n", frame,
                                 loadingMouseKnown ? loadingMouseX : rt.input().mouseX(), loadingMouseKnown ? loadingMouseY : rt.input().mouseY());
                }
                auto st = std::make_unique<engine::state::Opened>();
                engine::state::Refusal why;
                bool opened = engine::state::open(dropped, engine::game().key, *st, why);
                loadMark("checked");
                if (!opened) {
                    std::fprintf(stderr, "state: dropped refused: %s\n", why.text.c_str());
                    stateLoading = false;
                    gameBox->loadRefused(why.text);
                } else {
                    std::fprintf(stderr, "state: dropped, the game starts again from it\n");
                    gameBox->close();
                    gStateToLoad = std::move(st);
                    gStateLoadTried = true;
                    gRestartGame = currentGame().key;
                    // the kept cursor hands over to the started game's own on its first picture: no dim there; a
                    // state with none shows that first picture darkened with the state's cursor
                    gLoadDimNext = !loadCursorKnown;
                    gLoadShotNext = true;
                    gStartedFromLoad = true;
                    running = false;
                }
            }
        }
#endif
        // (a tas run's game is always the active window: a movie's focus lines are its only focus changes)
        if (!tasRun && focusActive != appActive) {
            appActive = focusActive;
            in.onActivateApp(appActive);  // the canvas focus notifications too (Input::activateScreen)
#ifdef __EMSCRIPTEN__
            const bool boxHolds = !opt.headless && EM_ASM_INT({ return Module.saveBoxOpen ? 1 : 0; });
#else
            const bool boxHolds = gameBox && gameBox->isOpen();
#endif
            mixer.setMuted(!appActive && quietUnfocused(objects::strictMode(), platform::settings().pauseUnfocused, boxHolds));
            if (!appActive) fastKey = fastTouch = false;  // F7's release would not be seen
            // enhanced mode: the keys the keyboard holds go up with the focus, as F7 does. the
            // original reads its keyboard only while the window is active: rikn's CKeyboard::tick 0x10001438 (rikwa's,
            // riwc's 0x10035fb0 the same) takes GetDeviceData's records, and a release while another window has the
            // focus makes none, so the key stays down for the game until it is pressed and let go again (ric's, riu's
            // and risp's GetDeviceState read the table as it is once the window is back). strict mode leaves them
            if (!appActive && !objects::strictMode()) keys.eachHeld(KeySource::Keyboard, [&](int code) { sendKey(KeySource::Keyboard, code, false); });
            // the page shown again: the first picture is drawn whatever it is
            else video.invalidate();
        }
#ifdef __EMSCRIPTEN__
        auto endFinger = [&] {
            if (heldByFinger) {
                sendKey(KeySource::Finger, heldByFinger, false);
                EM_ASM({ if (Module.gestureKey) Module.gestureKey($0, 0); }, heldByFinger);
                heldByFinger = 0;
            }
            if (clickByFinger) {
                clickByFinger = false;
                in.touchButton(0, false);
                touchUpRest = true;
                touchUpPass = rt.passCount;
                EM_ASM({ if (Module.gestureKey) Module.gestureKey(0, 0); });
            }
        };
        pointers.gestures.landEvents = true;
        pointers.gestures.rightClicks = engine::game().touchRightClicks && rt.currentScene() && engine::game().touchRightClicks(rt.currentScene()->name());
#endif
        // two fingers held still: the debug menu's right click while the overlay is on (debugmenu.h)
        pointers.gestures.debugRightClicks = overlay.on() && !stepping;
        // the scene's action key: the far finger and the two finger tap press it (space where the game names none)
        {
            int action = engine::game().touchActionKey && rt.currentScene() ? engine::game().touchActionKey(rt.currentScene()->name()) : 0;
            pointers.gestures.spaceKey = action ? action : 0x39;
        }
        // a touch reaches the game as a mouse would: the pointer goes to the finger first, and the game runs a pass
        // with it there (its hover: the hotspots' focus, the window's cursor) before a button goes down. a finger
        // that has not moved makes no motion (windows posts WM_MOUSEMOVE, directinput a move record, only for a cursor
        // that moved). what follows a press held back for its pass waits with it, in order
        std::vector<GestureEvent> touchNow;
        touchNow.swap(touchLater);
        for (auto& g : pointers.take((uint32_t)SDL_GetTicks())) touchNow.push_back(g);
        bool touchMoved = false;
        // BLOOMOO_TRACECURSOR: the gestures as the game takes them
        static const bool traceGestures = traceCursorOn();
        // and the window procedure's messages as riu's and risp's take them (512 move, 513 / 514 the left button), with
        // the point: what the hotspots get against where the finger was
        if (traceGestures && !in.messageTrace)
            in.messageTrace = [&frame](int type, int x, int y) {
                std::fprintf(stderr, "message %d at %d,%d frame %d\n", type, x, y, frame);
#ifdef __EMSCRIPTEN__
                EM_ASM({ (Module.traceLog = Module.traceLog || []).push('m ' + $0 + ' ' + $1 + ',' + $2 + ' f' + $3); }, type, x, y, frame);
#endif
            };
        if (traceGestures)
            for (auto& g : touchNow) {
                std::fprintf(stderr, "gesture %d at %d,%d frame %d\n", (int)g.type, g.x, g.y, frame);
#ifdef __EMSCRIPTEN__
                EM_ASM({ (Module.traceLog = Module.traceLog || []).push('g ' + $0 + ' ' + $1 + ',' + $2 + ' f' + $3); }, (int)g.type, g.x, g.y, frame);
#endif
            }
        // only a plain tap's press waits: the button going down (MouseDown, or a Land that is no key and that the
        // scene's hold key does not take). the stick, the scene's key, the far finger and the two finger tap go as
        // they came, and a press is held back once only (until a pass has run, below)
        const bool wasHeld = touchHeld;
        touchHeld = false;
        // the wait is a pass of the game, not a frame of the page: a frame runs none when the game's clock has not
        // come to its next pass, and then the move and the press would reach the same pass (ric's exe poll
        // 0x4072c0 reads them together, unlike a mouse's click). what comes meanwhile waits behind it; 30 frames at
        // most (a game that runs no pass at all)
        if (wasHeld && !stepping && rt.passCount == touchHeldPass && ++touchHeldFrames < 30) {
            touchLater.swap(touchNow);
            touchNow.clear();
            touchHeld = true;
        }
        // a scene drawing its own cursor from moves away from its warp (GameProfile::recentredCursor): a finger is
        // the warp's point plus the way from that cursor to the finger, the script puts its cursor under it
        // (ric's magic: the wand under the finger; 2026-11-17: in one move, a slowing spell's speed factor
        // times the way, or the wand glided half way each time and the spell's route began behind the finger)
        auto touchUnderCursor = [&](int& x, int& y) {
            int wx = 0, wy = 0, cx = 0, cy = 0;
            if (!engine::game().recentredCursor || !rt.currentScene() || !in.lastWarp(wx, wy) ||
                !engine::game().recentredCursor(*rt.currentScene(), cx, cy))
                return;
            const double d = engine::game().recentredDivisor ? engine::game().recentredDivisor(*rt.currentScene()) : 1.0;
            Pointers::underDrawnCursor(wx, wy, cx, cy, x, y, d);
        };
        auto holdTouch = [&](size_t from) {
            touchLater.assign(touchNow.begin() + (long)from, touchNow.end());
            touchHeld = true;
            touchHeldPass = rt.passCount;
            touchHeldFrames = 0;
        };
        auto plainPress = [&](const GestureEvent& g) {
#ifdef __EMSCRIPTEN__
            // the land pressed already: this down changes nothing, what comes after it need not wait a pass
            if (g.type == GestureEvent::MouseDown) return !heldByFinger && !clickByFinger;
#else
            if (g.type == GestureEvent::MouseDown) return true;
#endif
#ifdef __EMSCRIPTEN__
            if (g.type != GestureEvent::Land || g.key || heldByFinger || clickByFinger || !rt.currentScene()) return false;
            return !engine::game().touchHoldKey || in.findAt(rt.canvas(), g.x, g.y) || !engine::game().touchHoldKey(rt.currentScene()->name());
#else
            return false;
#endif
        };
        // riu, risp: a finger's button let go, and the game has run a pass with it: the window gets a WM_MOUSEMOVE
        // where the pointer rests, as a hand's mouse moves on after its click. their CHotSpot::OnLButtonUp (risp
        // 0x10022d30, riu 0x10027a10) takes the hotspot's focus (+0x4a / +0x3e) and the button's release leaves its
        // hover graphic up (the onMove one shown again); OnMouseMove (risp 0x10022b00, riu 0x100277e0) gives the focus
        // back on the next move inside (focus on, BeginActiveCursor 0x100622f0: the hand), and only a focused hotspot
        // is let go when the pointer leaves it. a mouse always moves inside first; a finger lifts and the next tap
        // jumps away, so without this the hover graphic stayed up for good and the arrow OnLButtonDown 0x10022ca0 set
        // stayed over the hotspot (wioska10's exits). what comes meanwhile waits a pass behind it, so
        // the two moves are not merged into one message. the directinput games (rikn, rikwa, riwc, ric's exe poll)
        // see no motion in place
        if (touchUpRest && !stepping && rt.passCount != touchUpPass) {
            touchUpRest = false;
            if (engine::game().wndProcRiu && rt.currentScene()) {
                in.mouseMoved(in.mouseX(), in.mouseY());
                if (!touchNow.empty()) {
                    holdTouch(0);
                    touchNow.clear();
                }
            }
        }
        // the scene's tap toggle (platform/touchtoggle.h): its animo, whether it is open, and a press there
        auto toggleAnimo = [&]() -> objects::Animo* {
            if (!engine::game().touchToggleAnimo || !rt.currentScene()) return nullptr;
            const char* n = engine::game().touchToggleAnimo(rt.currentScene()->name());
            return n ? dynamic_cast<objects::Animo*>(rt.currentScene()->getObject(n)) : nullptr;
        };
        auto toggleOpen = [&] {
            auto* a = toggleAnimo();
            return a && a->touchOpen;
        };
        auto toggleHolds = [&] {
            auto* a = toggleAnimo();
            if (!touchToggle.press(a && in.clickTakenBy(rt.canvas(), in.mouseX(), in.mouseY(), a))) return false;
            a->touchShow();
            return true;
        };
        for (size_t gi = 0; gi < touchNow.size(); gi++) {
            auto& g = touchNow[gi];
            const bool first = gi == 0 && wasHeld;
            if (touchMoved && !stepping && !first && plainPress(g)) {
                holdTouch(gi);
                break;
            }
            if (stepping || pointers.common(g, video, overlay)) {
#ifndef __EMSCRIPTEN__
                // the five finger tap: the box with the states alone (web/saves.js, a box a touch opened)
                if (pointers.saveBoxAsked) {
                    pointers.saveBoxAsked = false;
                    if (gameBox && gameBox->ready()) gameBox->open(SDL_GetTicks(), rt.input().mouseX(), rt.input().mouseY(), true);
                }
#endif
                continue;
            }
            // the debug menu: a right click opens it while the overlay is on, and a finger is its pointer while it is
            // open (a tap picks a row, one away closes it); the game hears none of it
            if (!stepping && (debugMenu.menu.isOpen() || (overlay.on() && g.type == GestureEvent::RightClick))) {
                auto& m = debugMenu.menu;
                switch (g.type) {
                case GestureEvent::RightClick:
                    // a press the touch made for the game before it was this (a held finger) goes up first
#ifdef __EMSCRIPTEN__
                    endFinger();
#endif
                    if (in.buttonDown(0)) in.touchButton(0, false);
                    openMenu(g.x, g.y);
                    break;
                case GestureEvent::MouseMove: m.handle({MenuInput::Move, g.x, g.y}); break;
                case GestureEvent::MouseDown: m.handle({MenuInput::Press, g.x, g.y}); break;
                case GestureEvent::MouseUp: m.handle({MenuInput::Lift, g.x, g.y}); break;
#ifdef __EMSCRIPTEN__
                // the web's press on landing
                case GestureEvent::Land:
                    if (!g.key) m.handle({MenuInput::Press, g.x, g.y});
                    break;
#endif
                default: break;
                }
                continue;
            }
            touchPointer = pointerSeen = true;
            if (g.type == GestureEvent::RightClick && !first && (g.x != in.mouseX() || g.y != in.mouseY())) {
                // its move now, the click a pass later
                in.mouseMoved(g.x, g.y);
                holdTouch(gi);
                break;
            }
            switch (g.type) {
            case GestureEvent::MouseMove: {
                int x = g.x, y = g.y;
                touchUnderCursor(x, y);
                touchToggle.move(toggleOpen());
                if (x == in.mouseX() && y == in.mouseY()) break;
                in.mouseMoved(x, y);
                touchMoved = true;
                break;
            }
            case GestureEvent::MouseDown:
            case GestureEvent::MouseUp:
                // a press the tap toggle held back: its up too
                if (touchToggle.held()) {
                    if (g.type == GestureEvent::MouseUp) touchToggle.release();
                    break;
                }
                // (and every other press's up, the land's one below included)
                if (g.type == GestureEvent::MouseUp) touchToggle.release();
#ifdef __EMSCRIPTEN__
                // this touch has been pressed on landing (Land below), as the scene's key or the button: what the
                // classifier decided since only ends it
                if (heldByFinger || clickByFinger) {
                    if (g.type == GestureEvent::MouseUp) endFinger();
                    break;
                }
#endif
                if (g.type == GestureEvent::MouseDown && toggleHolds()) break;
                in.touchButton(0, g.type == GestureEvent::MouseDown);
                if (g.type == GestureEvent::MouseUp) {
                    touchUpRest = true;
                    touchUpPass = rt.passCount;
                }
#ifdef __EMSCRIPTEN__
                EM_ASM({ if (Module.gestureKey) Module.gestureKey(0, $0); }, g.type == GestureEvent::MouseDown ? 1 : 0);
#endif
                break;
#ifdef __EMSCRIPTEN__
            case GestureEvent::RightClick:
                // (its move went a pass before, above)
                in.touchButton(1, true);
                in.touchButton(1, false);
                EM_ASM({ if (Module.gestureKey) Module.gestureKey(-1, 1); });
                break;
            case GestureEvent::Land:
            case GestureEvent::LandOver:
                // the press in the frame the finger lands, never a wait for what the touch may become. a second
                // finger after it leaves the click made. a scene's key takes what the game's own test finds nothing under
                endFinger();
                if (g.type == GestureEvent::LandOver) touchToggle.reset();
                else touchToggle.release();
                if (g.type == GestureEvent::Land && rt.currentScene()) {
                    if (engine::game().touchHoldKey && (g.key || !in.findAt(rt.canvas(), g.x, g.y)))
                        heldByFinger = engine::game().touchHoldKey(rt.currentScene()->name());
                    if (heldByFinger) {
                        sendKey(KeySource::Finger, heldByFinger, true);
                        EM_ASM({ if (Module.gestureKey) Module.gestureKey($0, 1); }, heldByFinger);
                    } else if (!g.key && !toggleHolds()) {
                        clickByFinger = true;
                        in.touchButton(0, true);
                        EM_ASM({ if (Module.gestureKey) Module.gestureKey(0, 1); });
                    }
                }
                break;
#endif
            case GestureEvent::KeyDown:
            case GestureEvent::KeyUp:
                // the joystick's keys and its action key, each its own source
                if (!sendKey(g.src, g.key, g.type == GestureEvent::KeyDown)) break;
#ifdef __EMSCRIPTEN__
                // for the checks (tests/web/joystick_e2e.js), the button as key 0
                EM_ASM({ if (Module.gestureKey) Module.gestureKey($0, $1); }, g.key, g.type == GestureEvent::KeyDown ? 1 : 0);
#endif
                break;
            case GestureEvent::FastOn: fastTouch = true; break;
            case GestureEvent::FastOff: fastTouch = false; break;
            default: break;
            }
        }
        pointers.showJoystick(launch.w, launch.h);
        // a scene that recentred the pointer and drew its own cursor (ric's magic) has ended: the pointer to where that
        // cursor was left, the next scene's goes on from there
        // (the original jumps as well, at the first move, to the pointer it left at 400,300)
        // the game's mouse kept with the pointer where the game does not hear it (platform/mousekeep.h): the box
        // (desktop, escape) or the page's save box closing puts it at the pointer,
        // not when the box ended the
        // game for a load; a recentring scene (magic) ending puts the pointer where its wand was left ("on magic end
        // there is a cursor jump"; the original jumps as well, at the first move, to the pointer it left at 400,300)
        // a mouse in a scene that recentres the pointer: locked (sdl's relative mode), its moves come as moves away
        // from the warp's point, as SetCursorPos leaves a mouse. the page cannot warp a pointer; on
        // the desktop the warps back to 400,300 at each move made a fast one a shake macos enlarges the pointer for:
        // the system's pointer is hidden and still there, SetCursorPos leaves it alone
        // (Input::hostWarpOff). let go for a finger, another scene, the box and a window out of focus; on the desktop
        // the system's pointer is put where the scene's own cursor is as it is let go. the browser asks for the lock
        // at the next click, escape lets go of it in the browser itself
        if (!opt.headless) {
            int cx = 0, cy = 0;
            const bool recentred = !stepping && engine::game().recentredCursor && rt.currentScene() &&
                                   engine::game().recentredCursor(*rt.currentScene(), cx, cy);
#ifdef __EMSCRIPTEN__
            const bool boxUp = EM_ASM_INT({ return Module.saveBoxOpen ? 1 : 0; }) != 0;
            const bool focused = true;
#else
            const bool boxUp = gameBox && gameBox->isOpen();
            const bool focused = windowFocused;
#endif
            const bool want = !touchPointer && pointerSeen && recentred && !boxUp && focused && !tasPlayback();
            if (want != pointerLocked) {
                pointerLocked = want;
                lockRel.reset();
#ifdef __EMSCRIPTEN__
                EM_ASM({ Module.pointerLockWanted = $0; }, want ? 1 : 0);
#endif
            }
#ifdef __EMSCRIPTEN__
            // sdl takes it only with the mouse over the canvas (Emscripten_SetRelativeMouseMode): asked again until it
            // does
            if (video.window() && want != lockAsked && SDL_SetWindowRelativeMouseMode(video.window(), want)) {
                lockAsked = want;
                in.hostWarpOff = want;
            }
#else
            lock.frame();
            if (!want) lock.cancelTake();
            if (video.window() && want != lockAsked) letGo(want, recentred, cx, cy);
            // the scene has ended: its warps are the pointer's again (MouseKeep's leaveRecentred below is the first)
            if (!recentred) lock.sceneLeft();
            in.hostWarpOff = lock.warpsHeld();
            // sdl's point at the wand while locked: its own let go (another app's focus) puts the pointer there
            float fx = 0, fy = 0;
            if (lockAsked && recentred && video.toWindow(cx, cy, fx, fy)) lock.follow(fx, fy);
#endif
        }
        bool boxClosed = false;
        if (!stepping && rt.currentScene()) {
            MouseKeep::Frame f;
#ifndef __EMSCRIPTEN__
            f.box = gameBox && gameBox->isOpen();
#else
            f.box = EM_ASM_INT({ return Module.saveBoxOpen ? 1 : 0; }) != 0;
#endif
            f.leaving = !running || !gRestartGame.empty();
            f.recentred = engine::game().recentredCursor && engine::game().recentredCursor(*rt.currentScene(), f.cursorX, f.cursorY);
            if (!touchPointer) {
                float px = 0, py = 0;
#ifndef __EMSCRIPTEN__
                SDL_GetMouseState(&px, &py);
                f.pointerKnown = true;
#else
                px = (float)EM_ASM_DOUBLE({ var p = self.bloomooPointer; var c = Module.canvas; return p && c ? p.x - c.getBoundingClientRect().left : -1e9; });
                py = (float)EM_ASM_DOUBLE({ var p = self.bloomooPointer; var c = Module.canvas; return p && c ? p.y - c.getBoundingClientRect().top : -1e9; });
                f.pointerKnown = px > -1e8 && py > -1e8;
#endif
                f.pointerX = in.mouseX(), f.pointerY = in.mouseY();
                if (f.pointerKnown) video.toGame(px, py, f.pointerX, f.pointerY);
            }
            boxClosed = keep.frame(in, f);
        }
        // escape's tap reaches the game as the keyboard's keys do; its hold opens the game options box
        escKey.update(SDL_GetTicks());
        for (auto& e : escKey.take()) {
            if (e.type == EscKey::Event::OpenBox) {
#ifndef __EMSCRIPTEN__
                // a locked pointer's box opens after this frame's passes (boxAfterPasses below)
                if (lockAsked && gameBox && gameBox->ready()) {
                    boxAfterPasses = true;
                    continue;
                }
#endif
                openGameBox();
                continue;
            }
            if (!stepping && in.appActive) {
                sendKey(KeySource::Keyboard, e.key, e.type == EscKey::Event::KeyDown);
#ifdef __EMSCRIPTEN__
                if (e.type == EscKey::Event::KeyDown) EM_ASM({ var k = Module.gameKeys || (Module.gameKeys = {}); k[$0] = (k[$0] || 0) + 1; }, e.key);
#endif
            }
        }
#ifdef __EMSCRIPTEN__
        for (auto& k : gPageKeys) sendKey(k.src, k.code, k.down, !stepping && in.appActive);
        gPageKeys.clear();
        for (auto& [name, text] : gPageVars)
            if (auto* sc = gRuntime ? gRuntime->currentScene() : nullptr)
                if (auto* v = dynamic_cast<objects::Variable*>(sc->getVariable(name))) v->setRaw(script::Value::ofStr(text));
        gPageVars.clear();
        if (!gPageGoto.empty() && gRuntime) {
            if (auto* ep = gRuntime->currentEpisode()) ep->gotoScene(gPageGoto);
            gPageGoto.clear();
        }
        for (auto& f : gPageFingers) {
            SDL_Event e{};
            e.type = f.kind == 0 ? SDL_EVENT_FINGER_DOWN : f.kind == 1 ? SDL_EVENT_FINGER_MOTION : SDL_EVENT_FINGER_UP;
            e.tfinger.timestamp = SDL_GetTicksNS();
            e.tfinger.touchID = 1;
            e.tfinger.fingerID = (SDL_FingerID)(f.id + Pointers::pageFingerBase);
            e.tfinger.x = f.x;
            e.tfinger.y = f.y;
            SDL_PushEvent(&e);
        }
        gPageFingers.clear();
        // the scene's keys for the touch screen, told only of changes
        {
            auto* sc = dynamic_cast<engine::SceneBase*>(rt.currentScene());
            engine::KeyUse now = sc ? sc->keyUse : engine::KeyUse{};
            // keys shown only while a variable holds a value (GameProfile::touchKeysIf), read as the handler's @IF
            // reads it, once as the scene starts
            if (sc && engine::game().touchKeysIf) {
                if (!sc->touchKeysIfRead) {
                    sc->touchKeysIfRead = true;
                    sc->touchKeysIf = engine::touchKeysIfShown(engine::game().touchKeysIf, sc->name(), [&](const char* name, std::string& text) {
                        objects::Object* v = sc->getVariable(name);
                        if (!v) return false;
                        text = v->value().toStr();
                        return true;
                    });
                }
                now.show(sc->touchKeysIf.c_str());
            }
            // a keyboard the scene has disabled takes no key
            if (sc)
                if (auto* kb = dynamic_cast<objects::Keyboard*>(sc->getObject("KEYBOARD")))
                    if (!kb->enabled) now = engine::KeyUse{};
            // a scene that reads its keys from an array has them named (GameProfile::touchKeysShown); keys no player
            // needs get no button (GameProfile::touchKeysHidden, P everywhere); the keyboard keeps them all
            if (sc && engine::game().touchKeysShown) now.show(engine::game().touchKeysShown(sc->name()));
            now.hide(engine::kTouchKeysHiddenEverywhere);
            if (sc && engine::game().touchKeysHidden) now.hide(engine::game().touchKeysHidden(sc->name()));
            if (sc && engine::game().touchDigitsIdle) now.hide(engine::game().touchDigitsIdle(*sc));
            // space's button presses the scene's action key instead, shown whenever the scene takes keys
            int action = sc && engine::game().touchActionKey ? engine::game().touchActionKey(sc->name()) : 0;
            if (now != shownKeys || action != shownAction) {
                shownKeys = now;
                shownAction = action;
                bool button = action ? now.wanted() : now.space;
                EM_ASM({ if (Module.keyControls) Module.keyControls($0, $1, UTF8ToString($2), UTF8ToString($3), $4); }, now.arrows ? 1 : 0, button ? 1 : 0,
                       now.digits.c_str(), now.wanted() ? now.letters.c_str() : "", action);
            }
        }
#endif
        fast = fastKey || fastTouch;
        if (!opt.headless) {
            bool shown = SDL_CursorVisible();
            // drawn in the picture: the system's pointer stays hidden, the ::ShowCursor count decides the drawing. the
            // debug menu up: the system's pointer is its pointer (the game's cursor holds with the game)
            // a tas playback (the movie's input, the live mouse heard by nobody): the system's pointer shows, an arrow, so
            // the seek bar and the menus can be pointed at; the game's cursor is drawn where the movie's mouse is, as
            // the game draws it
            // (a race's split picture: over the ghost's half the system's arrow, the player's game's cursor is on its own
            // half only)
            bool raceOverTas = false;
            if (raceSplitShown && !pointerLocked && SDL_GetMouseFocus() == video.window()) {
                float mx = 0, my = 0;
                int px = 0, py = 0;
                SDL_GetMouseState(&mx, &my);
                video.toGame(mx, my, px, py);
                raceOverTas = platform::tas::raceMouse(px, rt.screen.w).onTas;
            }
            const bool tasPointer = (tasRun && tasPointerNow() && !pointerLocked) || dialogOpen() || raceOverTas;
            if (tasPointer) {
                if (!shown) SDL_ShowCursor();
                if (cursorShown != -1) {
                    static SDL_Cursor* arrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
                    if (arrow) SDL_SetCursor(arrow);
                    cursorShown = -1;
                    if (const auto* ts = platform::tas::session(); ts && !dialogOpen() && !raceOverTas)
                        std::fprintf(stderr, "tas: the system's pointer shown for the %s\n", ts->fromMovie() ? "playback" : "recording held or slowed");
                }
            } else if (debugMenu.menu.isOpen() && !pointerLocked) {
                if (!shown) SDL_ShowCursor();
            } else if (drawnCursor) {
                if (shown) SDL_HideCursor();
            } else if (!pickShown && shown != in.cursorVisible && !lockHoldsHidden()) in.cursorVisible ? SDL_ShowCursor() : SDL_HideCursor();
            // the window's ::SetCursor: main, active (over a hotspot) or wait, nemo.exe's own
            // images at the size the picture is shown at
            int ww = 0, wh = 0;
            SDL_GetWindowSize(video.window(), &ww, &wh);
            // (a race's split picture is two games wide)
            float scale = std::min(ww / (raceSplitShown ? 1600.0f : 800.0f), wh / 600.0f);
            if (!drawnCursor && !tasPointer && (in.cursorShape != cursorShown || (exeCursors && scale != cursorScale))) {
                int shape = cursorShown = in.cursorShape;
                cursorScale = scale;
                if (!exeCursors || !cursors.apply(shape, scale)) {
                    static SDL_Cursor* system[4] = {};
                    SDL_SystemCursor id = shape == engine::CursorActive ? SDL_SYSTEM_CURSOR_POINTER
                                          : shape == engine::CursorWait ? SDL_SYSTEM_CURSOR_WAIT
                                                                        : SDL_SYSTEM_CURSOR_DEFAULT;
                    if (!exeCursors && shape >= 1 && shape <= 3) {
                        if (!system[shape]) system[shape] = SDL_CreateSystemCursor(id);
                        if (system[shape]) SDL_SetCursor(system[shape]);
                    }
                }
            }
        }
        // the extra passes push game time on by one real frame each, so a timer, an
        // animation or a sound end sees exactly what twenty normal frames would show it
        uint64_t nowMs = SDL_GetTicks();
        // behind another window a pass comes every 100 ms (see the sleep below)
        bool inactiveSleep = !opt.headless && !rt.input().appActive;
        // the window in the background (a hidden page on the web: another app, the phone locked)
        // stops the game outright when the launcher's settings say so (the default, the owner's
        // choice); off, it goes on as the original does, a pass every 100 ms (nemo.exe 0x408192)
        // with the sound quiet. the time it was stopped is skipped, not caught up
        bool pausedWeb = !opt.headless && !focusActive && platform::settings().pauseUnfocused;
        // the debug menu up holds the game outright: no pass, the time it is up skipped (debugmenu.h). it closes with
        // the overlay, a stepped run, the box
        if (debugMenu.menu.isOpen() && (!overlay.on() || stepping
#ifndef __EMSCRIPTEN__
                                        || (gameBox && gameBox->isOpen())
#endif
                                            ))
            debugMenu.menu.handle({MenuInput::Close});
        const bool menuHolds = debugMenu.menu.isOpen();
        // a tas run's sound: held (silent, no voice moves) while paused or at the movie's end,
        // stepping, seeking or in slow motion; the passes run then move the voices on by their own samples, silently
        // (tasAudioPass), so the sound stays at the pass the game is at and goes on from there. fast forward keeps
        // the mixer's sped-up sound (Mixer::setSpeed, the pitch kept)
        tasAudioSync();
        // BLOOMOO_TAS_PAUSE_QUIT_MS=N (checks): a tas pause longer than N ms ends the run, the voices on stderr first
        if (tasRun && platform::tas::session()->paused) {
            static uint64_t pausedAt = 0;
            if (!pausedAt) pausedAt = SDL_GetTicks();
            if (const char* q = std::getenv("BLOOMOO_TAS_PAUSE_QUIT_MS"); q && SDL_GetTicks() - pausedAt > (uint64_t)std::atoll(q)) {
                tasAudioDump(-1);
                running = false;
            }
        }
        // its highlight as it changes, for the checks
        if (menuHolds && debugMenu.menu.highlight() != menuLit) {
            menuLit = debugMenu.menu.highlight();
            std::fprintf(stderr, "debug menu: lit %d\n", menuLit);
        }
        if (!menuHolds) menuLit = -1;
        if (menuHolds != menuWasOpen) {
            menuWasOpen = menuHolds;
#ifdef __EMSCRIPTEN__
            gMenuAudioHold = menuHolds;
            mixer.setHeld(menuHolds || gPageAudioHold || gTasAudioHold);
#else
            mixer.setHeld(menuHolds || tasAudioHold);
#endif
            std::fprintf(stderr, "debug menu: %s at pass %llu\n", menuHolds ? "open" : "closed", (unsigned long long)rt.passCount);
        }
        // stopped (or the page's save box up, focusActive says so too) or held for files counts no play time
        played.tick(nowMs, !pausedWeb && !rt.held());
        uint32_t step = pacer.realStep((uint32_t)(nowMs - lastLoop), pausedWeb || menuHolds, inactiveSleep ? kInactiveSleepMs + 50 : 50);
        lastLoop = nowMs;
        // web: background jobs get a slice of the frame, a bigger one while a frame is held. the slices are
        // for a 60 hz frame, a shorter refresh gets its share of them
        platform::pumpJobs((rt.held() ? 10.0 : 3.0) * frameShare);
        int speedx = fast ? 20 : opt.speed;
        mixer.setSpeed((float)speedx);
        // nemo.exe's loop runs passes as fast as the machine goes (cnc-ddraw maxgameticks=0),
        // and an animation's next frame is timed from the pass that showed the last one
        // (CAnimationManager::domodal 0x10001f46), so the pass rate shows in the game's pace.
        // passes go on a fixed grid of game time instead of one per screen refresh: 60, 120
        // or 240 hz screens get the same passes at the same game times, every refresh shows
        // the latest one. F7 (and --speed) owes twenty times the time, on a coarser grid
        int passes = speedx;
        uint32_t passMs = 17;
        // GameProfile::logicHz: the exe went fullscreen, so CWindow::Redraw flips once something changed, and
        // CSurface::Flip first waits in GetFlipStatus for the flip before it to be done (the next vblank of a
        // logicHz screen). the passes go on the 4 ms grid as before; a pass whose picture changed while a flip
        // is still pending ends at that vblank (its logic ran before the wait, the next pass starts after it).
        // the vblanks are floor(k * 1000 / n) ms of game time. "window" (CreateSurface, a Blt) does not wait
        const uint32_t logicHz = launch.window ? 0 : engine::game().logicHz;
        std::function<uint32_t()> vblankSkip;
        uint32_t& gap = vblank.gap;
        // the pass just run: did it flip (its picture changed), and when does the next one start
        auto afterPass = [&] {
            if (evaluated == rt.passCount) return;
            evaluated = rt.passCount;
            const uint64_t key = rt.canvasKey();
            vblank.passed(rt.clock().now(), key != keyBefore, logicHz);
            keyBefore = key;
        };
        if (stateFirst) {
            if (stepping || startShown || nowMs - stateFirstSince >= 3000) stateFirst = false;
            else if (rt.screenLeaving()) {
                // the load's own redraw had pictures still decoding: composed now, as the load does it (the redraw
                // counter stays the saved one). a scene on its way out has no picture to wait for
                if (rt.canvas().readyToDraw()) {
                    const int32_t counter = rt.canvas().refreshCounter;
                    rt.composeNow();
                    rt.canvas().refreshCounter = counter;
                    if (rt.screenLeaving()) stateFirst = false;
                }
            }
        }
        if (tasRun) {
            passes = 0;
        } else if (stepping) {
            passes = 0;
        } else if (stateFirst || menuHolds) {
            passes = 0;
        } else if (!opt.headless && logicHz && speedx == 1 && !inactiveSleep) {
            afterPass();
            owed = std::min(owed + step, 1000.0);
            if (rt.held()) owed = 0;
            passes = 0;
            // the frame the box closed in runs its pass now (MouseKeep), taken from the next vblank's time
            if (owed >= gap || (boxClosed && !rt.held())) {
                owed -= gap;
                gameClock.t += gap;
                passes = 40;
                vblankSkip = [&]() -> uint32_t {
                    afterPass();
                    if (owed < gap) return engine::Runtime::kStopPasses;
                    owed -= gap;
                    return gap;
                };
            } else if (rt.held() && (!pausedWeb || stateWanted)) {
                passes = 1;
            }
        } else if (!opt.headless) {
            passMs = inactiveSleep ? std::max<uint32_t>(step, 1) : speedx > 1 ? 17 : kPassMs;
            // a frame runs at most twice its share (eight passes at 1x, forty at F7), so a
            // late one is caught up over the next few instead of in one long frame
            int share = std::max(1, (int)((double)step * speedx / passMs + 0.5));
            passes = pacer.take(step, speedx, passMs, rt.held(), std::max(2 * share, speedx > 1 ? 40 : 8));
            // the frame the box closed in runs a pass now, so its picture has the game's cursor at the pointer
            // (MouseKeep)
            if (boxClosed && passes == 0 && !rt.held()) passes = 1;
            if (passes > 0) gameClock.t += passMs;  // the first pass; the rest step on in frames()
            // looks again whether the hold is over (a state request waits for that, box or not)
            else if (rt.held() && (!pausedWeb || stateWanted)) passes = 1;
        }
#ifdef __EMSCRIPTEN__
        // the browser holds the audio context until the first tap (or after an ios
        // interruption) and pulls nothing: the voices go on with the game anyway, mixed and
        // dropped, so the music and sounds are where they should be when it starts
        if (mixer.active() && !pausedWeb && !EM_ASM_INT({ var c = Module.SDL3 && Module.SDL3.audioContext; return !c || c.state === 'running'; })) {
            static std::vector<int16_t> scratch;
            int n = (int)((uint64_t)step * 44100 / 1000);
            scratch.resize((size_t)n * 2);
            mixer.mix(scratch.data(), n);
        }
#endif
        uint64_t t0 = SDL_GetTicksNS();
        if (stepping) {
            // a stepped run starts once the box is closed and the page shown
            if (stepLeft > 0 && !pausedWeb) {
                if (!rt.held()) gameClock.t += kPassMs;
                uint64_t before = rt.passCount;
                if (!rt.frames(1, kPassMs)) running = false;
                if (rt.passCount != before) {
                    // what the pass sent to the background (decodes, files) is done before
                    // the next one, so it lands on the same pass in every run
                    auto quiet = [&] {
#ifdef __EMSCRIPTEN__
                        double w0 = emscripten_get_now();
                        while (!(platform::jobsIdle() && vfs().idle()) && emscripten_get_now() - w0 < 10000) {
                            platform::pumpJobs(20);
                            if (!(platform::jobsIdle() && vfs().idle())) emscripten_sleep(1);
                        }
#else
                        engine::state::settle(10000);
#endif
                    };
                    // (before the voices move too: a sound still being decoded is silence up to where the decoder is)
                    quiet();
                    // the voices move on with the passes, kPassMs of 44.1 khz each (the
                    // fraction carried over)
                    uint64_t k = rt.passCount;
                    static std::vector<int16_t> heard;
                    mixer.advance((int)(k * 441 * kPassMs / 10 - (k - 1) * 441 * kPassMs / 10), traceHash ? &heard : nullptr);
                    quiet();
                    // BLOOMOO_TRACEHASH (the page: ?tracehash, into Module.hashLog): the pass's clock, picture and
                    // sound, the same line on the web and under --pass-step
                    if (traceHash) {
                        uint64_t sound = 1469598103934665603ull;
                        for (int16_t v : heard) sound = (sound ^ (uint16_t)v) * 1099511628211ull;
                        char line[160];
                        std::snprintf(line, sizeof line, "hash pass %llu clock %u screen %016llx sound %016llx", (unsigned long long)rt.passCount,
                                      rt.clock().now(), (unsigned long long)engine::screenHash(rt.screen), (unsigned long long)sound);
#ifdef __EMSCRIPTEN__
                        EM_ASM({ (Module.hashLog = Module.hashLog || []).push(UTF8ToString($0)); }, line);
#else
                        std::fprintf(stderr, "%s\n", line);
#endif
                    }
#ifdef __EMSCRIPTEN__
                    EM_ASM({ Module.passStep--; });
#endif
                }
            }
#ifdef __EMSCRIPTEN__
            // a stepped run at rest ends for the page all the same (a state to load, Module.reloadInGame)
            else if (!stepLeft && rt.app() && rt.app()->exitRequested) running = false;
#endif
        } else {
            if (passes > 0 && !rt.frames(passes, passMs, vblankSkip ? &vblankSkip : nullptr)) running = false;
        }
        // the tas tools' passes: each one a 60 hz step of the fixed clock, its input from the movie (a playback, the
        // ring's way back) or the host's calls queued since the last one (recording), the background work done before
        // the next; how many a loop turn runs is the host's matter (real time at 1x or slow motion, as many as fit in
        // 25 ms fast, one a turn headless), never the game's
        if (tasRun && running) {
            namespace tas = platform::tas;
            auto& S = *tas::session();
            const uint64_t now = SDL_GetTicks();
            int n = 0;
            // (fast forward: F7 held, or --speed N over 1 for the checks)
            const bool budget = S.seeking() || ((fast || opt.speed > 1) && !S.paused);
            if (budget) n = 1 << 20;
            else if (opt.headless) n = 1;
            else if (S.paused) {
                n = S.advance;
                S.advance = 0;
                tasOwed = 0;
            } else {
                tasOwed += (double)(now - tasLast) * 60.0 / 1000.0 / S.slow;
                n = (int)tasOwed;
                tasOwed -= n;
                if (n > 4) n = 4, tasOwed = 0;
            }
            tasLast = now;
            // the checks' keys due before the next pass (also between the passes of one turn, below)
            auto scriptKeys = [&] {
                for (auto& k : S.scriptKeys)
                    // (not while a seek runs over the passes: a key is pressed at a pass a playback is at)
                    if (!k.done && k.pass == tasNext() && !S.wantLoad && !S.seeking()) {
                        k.done = true;
                        if (k.slot) S.slot = k.slot;
                        if (k.seek >= 0) tasSeek(k.seek, false);
                        if (k.quit) running = false;
                        if (k.audio) tasAudioDump(k.pass);
                        tasKey(k.key);
                    }
            };
            scriptKeys();
            if (S.wantLoad) n = 0;
#ifndef __EMSCRIPTEN__
            // the box up holds the movie (as it holds a game)
            if (gameBox && gameBox->isOpen()) n = 0;
#endif
            // and the debug overlay's menu
            if (debugMenu.menu.isOpen()) n = 0;
            for (int i = 0; i < n && running; i++) {
                // (a seek shows a picture every 200 ms: the passes, not the pictures, are what it waits for)
                if (budget && i > 0 && SDL_GetTicks() - now > (S.seeking() ? 200u : 25u)) break;
                if (tasEndOwed) {
                    endFrame();
                    tasEndOwed = false;
                }
                if (i > 0) {
                    scriptKeys();
                    if (S.wantLoad) break;
                }
                const int64_t p = S.passOf(frame);
                if (S.seeking() && p >= S.seekTo) {
                    S.seekTo = -1;
                    // the target's picture (its passes drew none), the redraw counter as it was. the refresh regions
                    // (strict risp / riu) drew every pass already: their picture is the passes' own, kept
                    if (!gfx::regionsActive()) {
                        const int32_t counter = rt.canvas().refreshCounter;
                        rt.composeNow();
                        rt.canvas().refreshCounter = counter;
                    }
                    if (S.seekCuts) S.loadedAt(p);
                    S.say("at pass " + std::to_string(p), now);
                    std::fprintf(stderr, "tas: seek %lld -> %lld took %.0f ms, %lld passes run (passes %.0f, quiet %.0f, checks %.0f, ring %.0f ms)\n", (long long)S.seekFrom, (long long)p,
                                 (double)(SDL_GetTicksNS() - S.seekT0) / 1e6, (long long)S.seekPasses, S.prof[0] / 1e6, S.prof[1] / 1e6, S.prof[2] / 1e6, S.prof[3] / 1e6);
                    gTasShotPending = true;
                if (tasAudioLog) tasAudioDump(p);
                if (const char* q = std::getenv("BLOOMOO_TAS_SEEKS_QUIT"); q && ++S.seeksDone >= std::atoi(q)) running = false;
                    break;
                }
                if (S.mode == tas::Session::Play && !S.seeking() && p >= S.movie.length) {
                    // --tas-bake: the movie as it was, this build's keyframes with it, into the bake's file; then the end
                    if (!opt.tasBake.empty()) {
                        tasBakeNow();
                        running = false;
                        break;
                    }
                    S.atEnd(now);
                    if (S.mode == tas::Session::Play) {
                        if (S.quitAtEnd) running = false;
                        break;
                    }
                }
                // the race's ghost: this pass when its parent allows it (a parent gone: the ghost ends)
                if (S.raceGhost && !tas::ghostWait(p)) {
                    running = false;
                    break;
                }
                // a race's player's game keeps in step with its ghost: at most 3 passes ahead of the ghost's newest
                // frame (the ghost waits for this game the same way, tas::ghostWait); a ghost gone holds nothing
                if (S.mode == tas::Session::Live && gGhost && gGhost->running() && p > std::max<int64_t>(gGhost->newest(), S.racePoint.next - 1) + 3)
                    break;
                // (and none at all while its ghost is about to start again: a retry's, once this game started again)
                if (S.mode == tas::Session::Live && gRaceGhostDue) break;
                std::vector<engine::HostEvent> ev;
                if (S.mode == tas::Session::Live) {
                    // (a race's player's game: its input came to it as the host gave it, none of it the movie's)
                    S.pending.clear();
                } else if (S.fromMovie()) {
                    if (auto* e = S.movie.at(p)) ev = *e;
                    S.pending.clear();
                } else {
                    ev = std::move(S.pending);
                    S.pending.clear();
                    tas::mergeMoves(ev, tasMovesMerge);
                    if (ev.empty()) S.movie.passes.erase(p);
                    else S.movie.passes[p] = ev;
                    S.movie.length = p + 1;
                }
                // a relaunch: the pass is the quit. the game ends as a player's quit ends it (its way out
                // runs, what it writes goes to the save folder, which stays), no pass of the game runs; it starts again
                // from power-on and the next pass is the new game's first. the pass's other input is no part of it
                if (std::any_of(ev.begin(), ev.end(), [](const engine::HostEvent& e) { return e.kind == engine::HostEvent::Relaunch; })) {
                    ev = {{engine::HostEvent::Relaunch, 0, 0}};
                    if (!S.fromMovie()) S.movie.passes[p] = ev;
                    tas::notePass(S, rt, p, 0);
                    if (!S.seeking()) S.check(p, tas::checkLine(rt, p));
                    endFrame();
                    tasEndOwed = false;
                    gTasRelaunch.on = true;
                    gTasRelaunch.frame = frame;
                    gTasRelaunch.fixedClock = fixedClock.t;
                    gTasRelaunch.gameClock = gameClock.t;
                    gRestartGame = currentGame().key;
                    S.loadingNow = true;
                    S.relaunching = true;
                    std::fprintf(stderr, "tas: relaunch at pass %lld\n", (long long)p);
                    running = false;
                    break;
                }
                // (a seek or a step begun in this turn: held from its first pass, not from the next turn's)
                tasAudioSync();
                in.gate = engine::HostGate::Open;
                for (auto& e : ev) in.apply(e);  // a focus line's canvas part inside onActivateApp
                const uint64_t polls = in.polls;
                const void* scene = rt.currentScene();
                const uint64_t passNs = SDL_GetTicksNS();
                rt.noDraw = S.seeking();
                const bool ok = rt.frames(1, 17);
                rt.noDraw = false;
                const uint64_t t1 = SDL_GetTicksNS();
                tas::quiet();
                const uint64_t t2 = SDL_GetTicksNS();
                tas::notePass(S, rt, p, (double)(SDL_GetTicksNS() - passNs) / 1e6);
                tasAudioPass();
                if (in.polls == polls) S.lag++;
                if (rt.currentScene() != scene) S.loads++;
                // a keyframe of this pass: the state after it is its hash. a file's is checked here, the
                // replay's or the game's loaded from it; differing, it is dropped and warned, and a game that came
                // from it starts again from the point before it (its passes run again up to where it was going)
                if (auto kf = S.keyframes.find(p); S.mode != tas::Session::Live && kf != S.keyframes.end() && (kf->second.hashPending || !kf->second.checked)) {
                    const uint64_t h = engine::stateHash(rt, false);
                    if (kf->second.hashPending) {
                        kf->second.hash = h;
                        kf->second.hashPending = false;
                    } else if (S.checkKeyframe(p, h, now)) {
                        if (S.fromKeyframe == p) std::fprintf(stderr, "tas: keyframe %lld checked\n", (long long)p);
                    } else {
                        // (made again when a replay next goes through its pass: the reload below's does at once)
                        if (S.fromKeyframe == p) {
                            const tas::Point* back = S.pointAt(p - 1);
                            S.wantLoad = back ? back : &S.startPoint;
                            S.seekTo = std::max<int64_t>(S.seeking() ? S.seekTo : 0, p + 1);
                            S.fromKeyframe = -1;
                            tasEndOwed = true;
                            break;
                        }
                    }
                }
                if (S.fromKeyframe >= 0 && p >= S.fromKeyframe) S.fromKeyframe = -1;
                if (S.seeking()) S.seekPasses++;
                // a seek's passes are run, not checked (its target's pass is the one shown and checked)
                const bool seekPass = S.seeking();
                const bool live = S.mode == tas::Session::Live;
                const std::string checkNow = !seekPass && !live ? tas::checkLine(rt, p) : std::string();
                if (!seekPass && !live) S.check(p, checkNow);
                // the ghost's frame of this pass to its parent; the parent's own pass lets the ghost run the same one
                if (S.raceGhost && !seekPass) tas::ghostSend(p, rt.screen, rt.input().mouseX(), rt.input().mouseY(), rt.input().cursorShape,
                                                       rt.input().cursorVisible, S.desyncAt >= 0, checkNow);
                if (live && gGhost) gGhost->allow(p);
                const uint64_t t3 = SDL_GetTicksNS();
                S.prof[0] += t1 - passNs, S.prof[1] += t2 - t1, S.prof[2] += t3 - t2;
                tasEndOwed = true;
                if (!ok) {
                    // (a movie whose game ends before its last pass: baked as far as it went)
                    if (!opt.tasBake.empty()) tasBakeNow();
                    running = false;
                    break;
                }
                // a point for the way back, every kRingEvery passes (in every mode, so a playback's game is the
                // recording's: the save's own work is the same)
                // (a seek's: one every kRingSparse passes, every kRingEvery in the last kRingNear before its target)
                const int64_t nx = p + 1;
                const bool ringNow = seekPass ? nx % tas::Session::kRingSparse == 0 ||
                                                    (S.seekTo - nx <= tas::Session::kRingNear && nx % tas::Session::kRingEvery == 0)
                                              : nx % tas::Session::kRingEvery == 0;
                if (ringNow && !live && !S.ringHas(nx)) {
                    tas::Point pt;
                    std::string why;
                    const uint64_t t4 = SDL_GetTicksNS();
                    S.packedIn(nx);
                    const bool taken = tasPoint(pt, why, false, true);
                    const bool later = pt.packId != 0;
                    if (taken) S.keep(std::move(pt), nx);
                    const uint64_t took = SDL_GetTicksNS() - t4;
                    S.prof[3] += took;
                    if (!seekPass && later) S.pointN++, S.pointNs += took, S.pointMaxNs = std::max(S.pointMaxNs, took);
                    else if (!seekPass) S.pointInlineN++, S.pointInlineMaxNs = std::max(S.pointInlineMaxNs, took);
                }
                if (!seekPass) {
                    const uint64_t took = SDL_GetTicksNS() - passNs;
                    S.passN++, S.passNs += took, S.passMaxNs = std::max(S.passMaxNs, took);
                }
                // the keyframes: a file's checked when the replay reaches its pass (dropped, warned and
                // made again from the replay when it differs); one made every keyframeEvery passes where there is
                // none near (at the next ring point's pass when that one is no save point)
                {
                    if (S.keyframesOn && !live && nx % S.keyframeEvery == 0) {
                        auto near = S.keyframes.lower_bound(nx);
                        if (near == S.keyframes.end() || near->first >= nx + S.keyframeEvery / 2) S.keyframeDue = true;
                    }
                    if (S.keyframeDue && !live && nx % tas::Session::kRingEvery == 0 && !S.keyframes.count(nx)) {
                        tas::Point pt;
                        std::string why;
                        if (tasPoint(pt, why, true)) {
                            // (its hash: the state after its pass, above)
                            tas::SessionKeyframe& k = S.keyframes[nx];
                            k.blob = std::move(pt.blob);
                            k.hashPending = true;
                            k.checked = true;
                            S.keyframeDue = false;
                            std::fprintf(stderr, "tas: keyframe at pass %lld (%zu kB)\n", (long long)nx, k.blob.size() / 1024);
                        }
                    }
                }
                if (S.saveWanted) {
                    S.saveWanted = false;
                    tasSaveSlot();
                }
                in.gate = live ? engine::HostGate::Open : S.fromMovie() ? engine::HostGate::Block : engine::HostGate::Record;
                if (!budget && S.paused) break;
            }
            // a slot's or the ring's load: the game ends and starts again from the point's state, its save folder put
            // back after the end (what the game wrote on its way out goes)
            if (S.wantLoad && running) {
                S.loadingPoint = *S.wantLoad;
                S.wantLoad = nullptr;
                std::string zip, why;
                std::vector<savezip::File> saves;
                auto st = std::make_unique<engine::state::Opened>();
                engine::state::Refusal r;
                if (S.loadingPoint.powerOn) {
                    // the movie's start: the game starts again from nothing, its save folder empty
                    gRestartGame = currentGame().key;
                    gTasSavesAfter.clear();
                    gTasSavesPending = true;
                    S.loadingNow = true;
                    running = false;
                } else if (S.loadingPoint.keyframe && (!tas::openBlob(S.loadingPoint.blob, zip, saves, why, &S.loadingPoint.screenWebp) ||
                                                       !engine::state::open(zip, engine::game().key, *st, r))) {
                    // a keyframe that does not open: dropped, the seek from the point before it
                    S.dropKeyframe(S.loadingPoint.next, why.empty() ? r.text : why, now);
                    const tas::Point* back = S.pointAt(S.loadingPoint.next - 1);
                    S.wantLoad = back ? back : &S.startPoint;
                } else if (!tas::openBlob(S.loadingPoint.blob, zip, saves, why, S.loadingPoint.hasScreen() ? nullptr : &S.loadingPoint.screenWebp))
                    S.say("not loaded: " + why, now), S.seekTo = -1;
                else if (!engine::state::open(zip, engine::game().key, *st, r)) S.say("not loaded: " + r.text, now), S.seekTo = -1;
                else {
                    gStateToLoad = std::move(st);
                    gRestartGame = currentGame().key;
                    gTasSavesAfter = std::move(saves);
                    gTasSavesPending = true;
                    S.loadingNow = true;
                    running = false;
                }
            }
#ifndef __EMSCRIPTEN__
            if (!opt.headless && n == 0) SDL_Delay(2);
#endif
        }
#ifdef __EMSCRIPTEN__
        // the game clock for the page (tests, the size panel)
        EM_ASM({ Module.gameMs = $0; }, rt.clock().now());
#endif
#ifdef __EMSCRIPTEN__
        if (mixer.active() && !stepping) webAudio(mixer);
#endif
        double ms = (double)(SDL_GetTicksNS() - t0) / 1e6;
        frameEngineMs = ms;
        if (perf && ms > 8) engine::perfReport(ms);
        if (frameLog) {
            frameLogEngine = ms;
            for (int i = 0; i < engine::PerfKinds; i++) frameLogBuckets[i] = engine::perfBuckets()[i].ms;
        }
        engine::perfClear();
        overlay.timing(ms, passes ? ms / passes : 0);
        frameEngineMs = ms;
        if (perf) {
            perfSum += ms;
            perfMax = std::max(perfMax, ms);
            if (++perfN == 300) {
                std::fprintf(stderr, "perf: %d passes/frame, engine %.2f ms avg %.2f ms max per frame\n", passes,
                             perfSum / perfN, perfMax);
                perfSum = perfMax = 0;
                perfN = 0;
            }
        }
#ifndef __EMSCRIPTEN__
        // escape with the pointer locked (magic): the box opens here, after the frame's passes, and the lock is let go
        // in the same frame with the pointer at the wand, so the box's moves are the pointer's from its first picture.
        // the moves read in this frame (the mouse still moving as escape came) are the game's and its passes have run
        // them: the wand is where they took it, the box's hand and the pointer go there. opened before the passes,
        // the hand stood at the wand of the frame before and ONMOVE ran with the lock already let go
        if (boxAfterPasses) {
            boxAfterPasses = false;
            if (running) openGameBox();
            if (running && gameBox && gameBox->isOpen() && lockAsked) {
                int cx = 0, cy = 0;
                const bool recentred = engine::game().recentredCursor && rt.currentScene() &&
                                       engine::game().recentredCursor(*rt.currentScene(), cx, cy);
                pointerLocked = false;
                lockRel.reset();
                letGo(false, recentred, cx, cy);
            }
        }
#endif
        overlay.tick(SDL_GetTicks());
        overlay.fastMark = fast;
#ifdef __EMSCRIPTEN__
        // a scene that became the current one without Runtime::prepared (the first one, which came
        // with the boot files): what it can load later and its next scenes, in the background
        if (auto* cur = rt.currentScene(); cur && cur != aheadScene) {
            aheadScene = cur;
            vfs().sceneEntered(cur->name());
            aheadRead = 0;
        }
        // the values its other goto targets depend on, read every 30 frames (only reads: engine/peek.h; the
        // engine keeps no change count to go by). a few name lookups: what it costs goes to Module.peekStats
        if (auto* cur = rt.currentScene(); cur && aheadRead % 30 == 0)
            // the boards the next scenes' __INIT__ load by a variable, as the variable stands now (Vfs::aheadBoards)
            vfs().aheadBoards(cur->name(), [&](const std::vector<std::string>& w) { return engine::peekValues(rt, w); });
        if (auto* cur = rt.currentScene(); cur && ++aheadRead % 30 == 1)
            if (auto* w = vfs().watches(cur->name())) {
                double p0 = emscripten_get_now();
                vfs().readTargets(cur->name(), engine::peekValues(rt, *w));
                EM_ASM({
                    var s = Module.peekStats || (Module.peekStats = { n: 0, us: 0, most: 0 });
                    s.n++;
                    s.us += $0;
                    s.most = Math.max(s.most, $0);
                }, (emscripten_get_now() - p0) * 1000);
            }
#endif
        if (perf && !opt.headless) {
            uint64_t now = SDL_GetTicksNS();
            double gap = lastPresent ? (double)(now - lastPresent) / 1e6 : 0;
            if (gap > 12.5) late++;  // a missed refresh at 120 hz
            if (gap > 100) std::fprintf(stderr, "perf: %.0f ms gap before frame %d (engine %.1f ms, held %d)\n", gap, frame, lastEngineMs, (int)rt.held());
            worst = std::max(worst, gap);
            if (perfN == 0 && lastPresent) {
                std::fprintf(stderr, "perf: %d late frames of 300, worst gap %.1f ms\n", late, worst);
                late = 0;
                worst = 0;
            }
            lastPresent = now;
        }
        // BLOOMOO_HEAPLOG: every 60 frames the bytes malloc hands out (and the wasm heap's top), the scene
        // and how many animations play, on stderr: a scene's memory curve (tests/shell/heapbound_test.py)
        static const bool heapLog = std::getenv("BLOOMOO_HEAPLOG") != nullptr;
        if (heapLog && frame % 60 == 0) {
            double used = 0, top = 0;
#ifdef __EMSCRIPTEN__
            used = (double)mallinfo().uordblks;
            top = (double)(uintptr_t)sbrk(0);
#elif defined(__APPLE__)
            // the blocks in use, counted one by one: malloc_zone_statistics' own sum lags the frees of a scene's
            // end by up to 5 mb for as long as the machine is busy (its block count drifts too), so the same run
            // gave another curve each time. the decodes in the background end first: what they hold is no leak
            for (int i = 0; i < 2000 && !platform::jobsIdle(); i++) SDL_Delay(1);
            vm_address_t* zones = nullptr;
            unsigned nzones = 0;
            malloc_get_all_zones(mach_task_self(), nullptr, &zones, &nzones);
            size_t sum = 0;
            for (unsigned i = 0; i < nzones; i++) {
                malloc_zone_t* z = (malloc_zone_t*)zones[i];
                if (!z->introspect || !z->introspect->enumerator) continue;
                z->introspect->force_lock(z);
                z->introspect->enumerator(mach_task_self(), &sum, MALLOC_PTR_IN_USE_RANGE_TYPE, (vm_address_t)z, nullptr,
                                          [](task_t, void* to, unsigned, vm_range_t* r, unsigned n) {
                                              for (unsigned k = 0; k < n; k++) *(size_t*)to += r[k].size;
                                          });
                z->introspect->force_unlock(z);
            }
            used = (double)sum;
#endif
            // the scene with its board (platform/board.h), as the page's memory line has them
            std::string board = platform::currentBoard();
            std::fprintf(stderr, "heap frame %d scene %s/%s used %.0f top %.0f anims %zu\n", frame,
                         rt.currentScene() ? rt.currentScene()->name().c_str() : "-", board.empty() ? "-" : board.c_str(), used,
                         top, rt.anims().list().size());
        }
        // BLOOMOO_TRACE: a picture that has not changed for 20 s of frames is worth a look
        if (trace) {
            uint64_t h = 1469598103934665603ull;
            for (uint16_t v : rt.screen.px) h = (h ^ v) * 1099511628211ull;
            if (h != stillHash) {
                stillHash = h;
                stillFrames = 0;
            } else if (++stillFrames == 1200) {
                std::fprintf(stderr, "still picture for 1200 frames at frame %d, scene %s, %zu playing\n", frame,
                             rt.currentScene() ? rt.currentScene()->name().c_str() : "-", rt.anims().list().size());
            }
        }
        if (!opt.headless) {
            // a load in compose shows no half drawn picture
            lastShown = nullptr;
            cursorUnder = nullptr;
            // (the tas hud's lines at the top: the overlay's readout below them)
            if (tasRun) {
                auto& TS = *platform::tas::session();
                overlay.topInset = TS.hud ? platform::tas::hudHeight(TS, rt, tasNext(), fast, SDL_GetTicks()) : 0;
            }
            // (the tas keys of the mode it is in now: a recording's, a playback's; a fork or a resume changes it)
            if (tasRun) {
                static int helpFor = -1;
                const int now = platform::tas::session()->fromMovie() || platform::tas::session()->mode == platform::tas::Session::Live ? 1 : 0;
                if (now != helpFor) helpFor = now, overlay.tasHelp = platform::tas::keyHelp(now == 1);
            }
            lastShown = &overlay.compose(rt);
            // a race's two games as one picture: side by side (tasrace.h raceSplit, done last, before the present) or
            // the player's over the ghost's (raceBlend), the ghost's frame of this pass or the newest before it
            // (the ghost may run up to the pass this game is at, said again every frame: a word lost to a ghost being
            // started again is said to the new one)
            if (tasRun && platform::tas::session()->mode == platform::tas::Session::Live && gGhost && !gRaceGhostDue && tasNext() > 0)
                gGhost->allow(tasNext() - 1);
            raceGhostNow = false;
            if (tasRun && platform::tas::session()->mode == platform::tas::Session::Live && gGhost && lastShown && !lastShown->px.empty()) {
                auto& gf = raceGhostFrame;
                if (gGhost->frameAt(platform::tas::session()->passOf(frame), gf)) {
                    raceGhostNow = true;
                    // the blend (BLOOMOO_RACE_VIEW=blend) here, under the cursor; the split at the end, over all of the
                    // player's picture (its cursor, the hud, the menus)
                    if (platform::tas::raceView() == platform::tas::RaceView::Blend) {
                        platform::tas::raceBlend(racePicture, *lastShown, gf.screen);
                        lastShown = &racePicture;
                    }
                    // (said once a ghost: its first frame beside the player's, the two passes)
                    static int saidFor = 0;
                    if (saidFor != gGhost->starts()) {
                        saidFor = gGhost->starts();
                        std::fprintf(stderr, "race: the ghost's pass %lld shown %s the player's pass %lld\n", (long long)gf.pass,
                                     platform::tas::raceView() == platform::tas::RaceView::Blend ? "under" : "beside",
                                     (long long)platform::tas::session()->passOf(frame));
                    }
                }
            }
            if (pickShown) {
                // the game's hand takes over with the first picture drawn after it left 0,0, or the mouse moves
                uint64_t now = engine::screenHash(rt.screen);
                if (!pickArrived && !rt.input().seedWaiting() && rt.canvas().handMoved()) pickArrived = true, pickStale = now;
                bool moved = rt.input().mouseX() != pickX || rt.input().mouseY() != pickY;
                if (frame >= 600 || moved || (pickArrived && (now != pickStale || ++pickSettle > 30))) {
                    pickShown = false;
                    rt.canvas().hideHandAtOrigin(false);
                } else if (!lastShown->px.empty()) {
                    pickPicture = *lastShown;
                    gfx::blit(pickPicture, pickHand, pickX + pickHandX, pickY + pickHandY, 255);
                    lastShown = &pickPicture;
                }
            }
            // the window's cursor on top of the game's picture (the launcher's hand is there instead until the game
            // takes over)
            // (and the other games' cursor, the system's pointer's shape there, while a tas shows the arrow: tasPointerNow)
            const bool tasCursorDrawn = tasRun && exeCursors && !opt.headless && tasPointerNow() && !pointerLocked;
            if ((drawnCursor || tasCursorDrawn) && !pickShown && lastShown && !lastShown->px.empty()) {
                const auto& ci = rt.input();
                // BLOOMOO_TRACECURSOR: a line per change of the shape drawn (checks of the cursor's states)
                static const bool traceCursor = traceCursorOn();
                if (traceCursor && ci.cursorShape != tracedShape) {
                    tracedShape = ci.cursorShape;
                    std::fprintf(stderr, "cursor %d at %d,%d frame %d scene %s\n", tracedShape, ci.mouseX(), ci.mouseY(), frame,
                                 rt.currentScene() ? rt.currentScene()->name().c_str() : "-");
#ifdef __EMSCRIPTEN__
                    EM_ASM({ (Module.traceLog = Module.traceLog || []).push('c ' + $0 + ' ' + $1 + ',' + $2 + ' f' + $3); }, tracedShape, ci.mouseX(), ci.mouseY(), frame);
#endif
                }
                cursorUnder = lastShown;
                const gfx::Surface* withCursor = drawCursorOver(*lastShown, ci.mouseX(), ci.mouseY());
                bool drawn = withCursor != nullptr;
                if (drawn) lastShown = withCursor;
                tellCursor(drawn ? ci.cursorShape : 0, ci.mouseX(), ci.mouseY(), false);
            }
            // BLOOMOO_TAS_SHOT=FILE (checks): the picture shown after each seek's landing, FILE-N.png, and the same
            // without the cursor, FILE-N.under.png; a line with the game's mouse
            if (gTasShotPending && lastShown && !lastShown->px.empty())
                if (const char* f = std::getenv("BLOOMOO_TAS_SHOT")) {
                    gTasShotPending = false;
                    static int shots = 0;
                    const std::string base = std::string(f) + "-" + std::to_string(++shots);
                    const gfx::Surface* under = cursorUnder && !cursorUnder->px.empty() ? cursorUnder : lastShown;
                    for (auto [pic, ext] : {std::pair{lastShown, ".png"}, std::pair{under, ".under.png"}})
                        if (FILE* o = openHostFile(base + ext, "wb")) {
                            std::string png = formats::encodePng(pic->w, pic->h, formats::toRgba(pic->px, {}));
                            std::fwrite(png.data(), 1, png.size(), o);
                            std::fclose(o);
                        }
                    tasHudShot = base + ".hud.png";
                    std::fprintf(stderr, "tas: shot %s, the game's mouse %d,%d, cursor shape %d shown %d\n", base.c_str(), rt.input().mouseX(),
                                 rt.input().mouseY(), rt.input().cursorShape, rt.input().cursorVisible ? 1 : 0);
                }
            // the debug menu over all of it
            if (debugMenu.menu.isOpen() && lastShown && !lastShown->px.empty()) {
                menuPicture = *lastShown;
                debugMenu.menu.draw(menuPicture);
                lastShown = &menuPicture;
            }
            // until the game's first picture is up, one composed in a scene it is leaving is not shown: ric's START
            // (the title over the hills) is drawn by the pass whose __INIT__ asks for INTRO_1, and stayed up while
            // INTRO_1's files came. the launcher's picture (the page's black after a pick) stays instead
            bool leaving = !startShown && rt.screenLeaving();
            // BLOOMOO_LEAVEFIRST=N (checks, tests/shell/loadflash_test.sh): a game started again in the window (a
            // state's load) has no picture of its own for its first N frames, as when its first frames run no pass
            static const int leaveFirst = std::getenv("BLOOMOO_LEAVEFIRST") ? std::atoi(std::getenv("BLOOMOO_LEAVEFIRST")) : 0;
            if (restarted && frame - firstFrame < leaveFirst) leaving = true;
            if (leaving) lastShown = nullptr;
#ifdef __EMSCRIPTEN__
            // for the page's checks (tests/web/launcher_e2e.js pickFrames): the frames held back so
            if (leaving) EM_ASM({ Module.startHeld = (Module.startHeld || 0) + 1; });
            // the game's first picture: the page's black screen and its text go. a lit one, or the picture of the scene the
            // game stays in with nothing held (no file, no decode the pass waits for): a game that opens dark is running
            // all the same. riwc's CS_INTRO0 is five seconds of night under its music before the city fades in, and the
            // page stayed at 99.9% over it as if it still loaded. before, only a lit picture counted, for the game's hand
            // and the first black frames (rikn's START, nothing composed yet), which screenLeaving keeps out now
            bool realNow = false;
            if (!realPicture && !leaving) {
                size_t lit = 0, seen = 0;
                for (size_t i = 0; i < rt.screen.px.size(); i += 7, seen++) {
                    uint16_t p = rt.screen.px[i];
                    if ((p >> 11) >= 8 || ((p >> 5) & 63) >= 16 || (p & 31) >= 8) lit++;
                }
                if ((seen && lit * 50 >= seen) || !rt.held()) realPicture = realNow = true;
            }
            // after a pick the black stays until then, as long as the page's own limit on it. the hand on it
            // follows the mouse from here on; while the engine boots or a file holds a pass it waits
            if (!realPicture && !pickBlack.px.empty() && SDL_GetTicks() < 60000 + pickBlackAt) {
                int hx = pickShown ? pickX : rt.input().mouseX(), hy = pickShown ? pickY : rt.input().mouseY();
                if (pickHandDrawn && (hx != pickBlackX || hy != pickBlackY)) {
                    pickBlack.fill(0);
                    gfx::blit(pickBlack, pickHand, hx + pickHandX, hy + pickHandY, 255);
                    pickBlackX = hx, pickBlackY = hy;
                }
                lastShown = &pickBlack;
            }
#endif
            // the tas tools' hud and overlay over the picture (a copy: the game's screen never has them)
            // (and the last action's toast, the hud on or off)
            if (tasRun && lastShown && !lastShown->px.empty()) {
                auto& S = *platform::tas::session();
                static uint64_t lastHudNs = 0;
                const uint64_t ns = SDL_GetTicksNS();
                if (lastHudNs && ns > lastHudNs) S.fps = S.fps * 0.9 + 1e9 / (double)(ns - lastHudNs) * 0.1;
                lastHudNs = ns;
                const uint64_t nowMs = SDL_GetTicks();
                // the debug overlay's all and all + hidden modes (F1 twice, three times) show the mouse's moves and
                // presses too, as the hud's full overlay does
                const bool marks = overlay.texts() && !S.hud;
                if (S.hud || marks || nowMs < S.messageUntil) {
                    tasPicture = *lastShown;
                    if (marks) platform::tas::drawMouseMarks(tasPicture, S, tasNext());
                    if (S.hud) platform::tas::drawHud(tasPicture, S, rt, tasNext(), fast, nowMs);
                    platform::tas::drawToast(tasPicture, S, nowMs);
                    lastShown = &tasPicture;
                }
                // (BLOOMOO_TAS_SHOT: the same picture with the hud, FILE-N.hud.png)
                if (!tasHudShot.empty()) {
                    if (FILE* o = openHostFile(tasHudShot, "wb")) {
                        std::string png = formats::encodePng(lastShown->w, lastShown->h, formats::toRgba(lastShown->px, {}));
                        std::fwrite(png.data(), 1, png.size(), o);
                        std::fclose(o);
                    }
                    tasHudShot.clear();
                }
            }
            // (no picture yet: the launcher's last one stays up, the hand on it)
            if (frameLog) frameLogAt = SDL_GetTicksNS();
            uint64_t presentAt = SDL_GetTicksNS();
            // a picture other than the game's with its cursor (none yet, a scene being left, the launcher's black):
            // a load's redraw keeps to that one
            if (lastShown != cursorUnder && lastShown != &cursorPicture) cursorUnder = nullptr;
#ifndef __EMSCRIPTEN__
            // the box over the game's picture without the game's cursor, the launcher's hand on it
            if (gameBox && gameBox->isOpen() && lastShown && !lastShown->px.empty()) lastShown = &gameBox->compose(cursorUnder ? *cursorUnder : *lastShown);
#endif
            // a save state on its way in (the box's load, a dropped one; the page's: Module.stateLoading, web/saves.js
            // semLoad): the picture 20% darker, "loading save state..." in its middle, until the game that starts
            // from it draws (the window keeps it over the restart; the page holds it, index.html holdPicture)
#ifdef __EMSCRIPTEN__
            stateLoading = EM_ASM_INT({ return Module.stateLoading ? 1 : 0; }) != 0;
            // the page's load: the kept cursor and picture read from the zip its check carries, from the first dim
            // picture it is there on. the box's load shows the dim at once, before the page has read the state (web/
            // saves.js semLoadShown): the running game's picture darkened, none of a state before it, until then
            static bool cursorPeeked = false, dimBegun = false;
            if (!stateLoading) cursorPeeked = dimBegun = false;
            else {
                if (!dimBegun) {
                    dimBegun = true;
                    loadScreenKnown = loadCursorKnown = false;
                }
                const int n = cursorPeeked ? 0 : EM_ASM_INT({ var r = Module.semRequest; return r && r.op === 'check' && r.zip ? r.zip.length : 0; });
                if (n) {
                    cursorPeeked = true;
                    std::string zip((size_t)n, '\0');
                    EM_ASM({ HEAPU8.set(Module.semRequest.zip, $0); }, zip.data());
                    engine::state::File peek;
                    engine::state::Refusal peekWhy;
                    if (engine::state::readZip(zip, std::string(), peek, peekWhy)) loadCursorOf(peek);
                }
            }
#endif
            // the game that started from it: its first picture still darkened, the state's cursor over it, then the
            // dim goes
            // BLOOMOO_LOADSHOT: FILE.started.png, the started game's first picture as it is (checks)
            if (loadShotFirst && !leaving && lastShown && !lastShown->px.empty()) {
                loadShotFirst = false;
                if (FILE* o = openHostFile(std::string(std::getenv("BLOOMOO_LOADSHOT")) + ".started.png", "wb")) {
                    std::string png = formats::encodePng(lastShown->w, lastShown->h, formats::toRgba(lastShown->px, {}));
                    std::fwrite(png.data(), 1, png.size(), o);
                    std::fclose(o);
                }
            }
            const bool loadDimNow = loadDimFirst && !leaving && lastShown && !lastShown->px.empty();
            if ((stateLoading || loadDimNow) && lastShown && !lastShown->px.empty()) {
                // the game's picture under the window's cursor (a cursor the engine draws goes on top again)
                lastShown = &composeLoading(cursorUnder && !cursorUnder->px.empty() ? *cursorUnder : *lastShown, loadDimNow, loadDimNow ? ".first" : "");
#ifdef __EMSCRIPTEN__
                // for the page's checks (tests/web/statemouse_e2e.js): the dim's pictures, those with the kept cursor on
                // them, and the last one as shown (self.bloomooWatchLoading)
                EM_ASM({
                    var d = self.bloomooDimFrames || (self.bloomooDimFrames = Array.of(0, 0));
                    d[0]++;
                    if ($0) d[1]++;
                    if (self.bloomooWatchLoading) self.bloomooLoadingPicture = HEAPU16.slice($1 >> 1, ($1 >> 1) + $2);
                }, loadCursorDrawnNow ? 1 : 0, lastShown->px.data(), (int)lastShown->px.size());
                loadCursorDrawnNow = false;
#endif
                cursorUnder = nullptr;
            }
            // a race's two games side by side (tasrace.h raceSplit):
            // the player's picture as it is shown (its cursor, the hud, the toasts, the menus, the box) on the
            // left, the ghost's on the right with the movie's cursor on it (black until its first frame, a retry's
            // too). the picture is twice as wide; the window or the page fits it (video.h present)
            raceSplitShown = false;
            if (tasRun && platform::tas::session()->mode == platform::tas::Session::Live && gGhost &&
                platform::tas::raceView() == platform::tas::RaceView::Split && lastShown && lastShown->w == rt.screen.w &&
                lastShown->h == rt.screen.h && !lastShown->px.empty()) {
                static gfx::Surface ghostHalf;
                static const gfx::Surface none;
                const auto& gf = raceGhostFrame;
                const gfx::Surface* ghostPic = raceGhostNow && !gRaceGhostDue ? &gf.screen : &none;
                if (ghostPic != &none && exeCursors && gf.cursorVisible) {
                    ghostHalf = gf.screen;
                    if (cursors.draw(ghostHalf, gf.cursorShape, gf.mouseX, gf.mouseY)) ghostPic = &ghostHalf;
                }
                platform::tas::raceSplit(raceSplitPicture, *lastShown, *ghostPic);
                // BLOOMOO_RACE_SHOT=FILE (checks, tests/shell/tasrace_test.sh): the first split picture with a ghost's
                // frame in it, once a ghost: FILE-N.png, the player's half as it went in (FILE-N.mine.png) and the
                // ghost's frame (FILE-N.ghost.png), and a line
                static const char* raceShot = std::getenv("BLOOMOO_RACE_SHOT");
                static int raceShotFor = 0;
                if (raceShot && ghostPic != &none && raceShotFor != gGhost->starts()) {
                    raceShotFor = gGhost->starts();
                    const std::string base = std::string(raceShot) + "-" + std::to_string(raceShotFor);
                    for (auto [pic, ext] : {std::pair{(const gfx::Surface*)&raceSplitPicture, ".png"}, std::pair{lastShown, ".mine.png"},
                                            std::pair{(const gfx::Surface*)&gf.screen, ".ghost.png"}})
                        if (FILE* o = openHostFile(base + ext, "wb")) {
                            std::string png = formats::encodePng(pic->w, pic->h, formats::toRgba(pic->px, {}));
                            std::fwrite(png.data(), 1, png.size(), o);
                            std::fclose(o);
                        }
                    std::fprintf(stderr, "race: split shot %s %dx%d, the ghost's pass %lld, its mouse %d,%d, cursor shape %d shown %d\n", base.c_str(),
                                 raceSplitPicture.w, raceSplitPicture.h, (long long)gf.pass, gf.mouseX, gf.mouseY, gf.cursorShape,
                                 gf.cursorVisible && exeCursors ? 1 : 0);
                }
                lastShown = &raceSplitPicture;
                raceSplitShown = true;
            }
            if (lastShown && (!pickShown || !lastShown->px.empty())) {
                // BLOOMOO_TRACEPRESENT (checks, tests/shell/escframe_test.sh): a line per picture shown, the game's
                // mouse and its own small cursor on top (Canvas::handBox, ric's G_CURSOR), the box up or not
                static const bool tracePresent = std::getenv("BLOOMOO_TRACEPRESENT") != nullptr;
                if (tracePresent) {
                    gfx::Rect hb;
                    const bool hand = rt.canvas().handBox(hb);
#ifndef __EMSCRIPTEN__
                    const bool boxUp = gameBox && gameBox->isOpen();
#else
                    const bool boxUp = false;
#endif
                    std::fprintf(stderr, "present frame %d pass %llu mouse %d,%d hand %d,%d box %d\n", frame, (unsigned long long)rt.passCount,
                                 rt.input().mouseX(), rt.input().mouseY(), hand ? hb.x0 : -1, hand ? hb.y0 : -1, boxUp ? 1 : 0);
                }
                video.present(*lastShown);
                if (loadDimNow) {
                    loadDimFirst = false;
                    std::fprintf(stderr, "state: the first picture darkened with the state's cursor at %d,%d, frame %d\n", rt.input().mouseX(),
                                 rt.input().mouseY(), frame);
                }
                if (!leaving) startShown = true;
                if (gLoadTiming && !leaving) {
                    loadMark("first picture");
                    gLoadTiming = false;
                    engine::state::timeMark = nullptr;
                }
            } else if (leaving) {
                video.presentHeld();
            }
#ifdef __EMSCRIPTEN__
            // for ?memwatch: the engine's part of this frame and the present's, up to the wait for the refresh
            EM_ASM({ var f = Module.frameStats || (Module.frameStats = []); f.push($0, $1); if (f.length > 480) f.splice(0, 2); },
                   frameEngineMs, (double)(SDL_GetTicksNS() - presentAt) / 1e6);
#endif
#ifdef __EMSCRIPTEN__
            // a game without a launcher: its first picture is the page's first
            if (frame == firstFrame) EM_ASM({ if (Module.firstPicture) Module.firstPicture(); });
            if (realNow) EM_ASM({ if (Module.firstRealPicture) Module.firstRealPicture(); });
#endif
        }
        if (frame == opt.shotFrame || (opt.shotEvery > 0 && frame % opt.shotEvery == 0)) {
#ifndef __EMSCRIPTEN__
            // the game options box over it when it is up
            const gfx::Surface& shotBase = gameBox && gameBox->isOpen() ? gameBox->compose(overlay.compose(rt)) : overlay.compose(rt);
#else
            const gfx::Surface& shotBase = overlay.compose(rt);
#endif
            // the debug menu over it when it is up
            static gfx::Surface shotMenu;
            if (debugMenu.menu.isOpen()) {
                shotMenu = shotBase;
                debugMenu.menu.draw(shotMenu);
            }
            const gfx::Surface& shot = debugMenu.menu.isOpen() ? shotMenu : shotBase;
            std::string png = formats::encodePng(shot.w, shot.h, formats::toRgba(shot.px, {}));
            std::string file = frame == opt.shotFrame ? opt.shotFile : opt.shotDir + "/" + std::to_string(frame) + ".png";
            if (FILE* f = openHostFile(file, "wb")) {
                std::fwrite(png.data(), 1, png.size(), f);
                std::fclose(f);
            }
        }
        if (frameLog) {
            // scene, passes, the engine's ms, then present (the wait for the refresh in it) and
            // the buckets that have time on them
            uint64_t end = SDL_GetTicksNS();
            std::fprintf(frameLog, "%d %s %d %.3f present %.3f gap %.3f", frame, rt.currentScene() ? rt.currentScene()->name().c_str() : "-", passes,
                         frameLogEngine, frameLogAt ? (double)(end - frameLogAt) / 1e6 : 0.0, lastEnd ? (double)(end - lastEnd) / 1e6 : 0.0);
            for (int i = 0; i < engine::PerfKinds; i++)
                if (frameLogBuckets[i] >= 0.05) {
                    std::string name = engine::perfBuckets()[i].name;
                    std::replace(name.begin(), name.end(), ' ', '_');
                    std::fprintf(frameLog, " %s %.2f", name.c_str(), frameLogBuckets[i]);
                }
            std::fputc('\n', frameLog);
            lastEnd = end;
            if (opt.headless && rt.held()) SDL_Delay(1);  // nothing paces a hold here
        }
        // nemo.exe 0x408192: Sleep(100) after each message while the window is not active, so
        // the game goes on at about ten passes a second behind other windows
#ifndef __EMSCRIPTEN__
        // the box answers at the screen's pace, not the background's ten passes a second (launcher.h loopSleepMs).
        // BLOOMOO_FRAMEMS=N (checks): a hidden window shows no faster than a frame in N ms, as a screen paces a shown one,
        // so every frame has passes to run
        static const int frameMs = std::getenv("BLOOMOO_FRAMEMS") ? std::atoi(std::getenv("BLOOMOO_FRAMEMS")) : 0;
        if (const int sleepMs = loopSleepMs(gameBox && gameBox->isOpen(), frameMs, !opt.headless && !rt.input().appActive))
            SDL_Delay((Uint32)sleepMs);
#else
        if (!opt.headless && !rt.input().appActive) {
            // a hidden page with background pause off waits these 100 ms for its frame (waitForBrowserFrame):
            // a sleep here would be the page's throttled timer, a second or more
            // the page's save box up: the sleep ends, and there is none, once a load of a state begins
            // (Module.stateLoading: web/saves.js semLoadShown, in the tap on "load"). woken so, the next frame comes at
            // once, without the browser's next: its dim goes up in the tap's own frame, with the box gone. the check
            // of the state is answered in the frame after it is read, not 100 ms later
            if (!hiddenFrameMs() || !EM_ASM_INT({ return document.hidden ? 1 : 0; })) {
                if (!EM_ASM_INT({ return Module.saveBoxOpen && !document.hidden ? 1 : 0; })) emscripten_sleep(kInactiveSleepMs);
                else if (!EM_ASM_INT({ return Module.stateLoading ? 1 : 0; })) boxWoken = boxSleep(kInactiveSleepMs) != 0;
            }
        }
#endif
#ifdef __EMSCRIPTEN__
        // what a state save would refuse with "the game is loading" (savestate.cpp), said to the page when it
        // changes: the save box greys its state buttons meanwhile (web/saves.js)
        if (!opt.headless) {
            int loadingNow = rt.held() || !platform::jobsIdle() || !vfs().idle() ? 1 : 0;
            if (loadingNow != loadingSaid) {
                loadingSaid = loadingNow;
                EM_ASM({ Module.engineLoading = $0; if (Module.onEngineLoading) Module.onEngineLoading($0); }, loadingNow);
            }
        }
        // the semantic state's requests (web/saves.js, engine/state/savestate.h), at the end of a pass:
        //   save   the state as a zip, or why not. not a save point yet (a scene loading): asked again next frame,
        //          the page gives up after a while with the reason left in .why
        //   check  a picked file: whether this game can load it (state::open; nothing of the game is touched)
        if (stateWanted && EM_ASM_INT({ return Module.semRequest ? 1 : 0; })) {
            if (EM_ASM_INT({ return Module.semRequest.op === 'save' ? 1 : 0; })) {
                engine::state::SaveCtx c(rt, stateHost);
                engine::state::Saved saved;
                if (saveState(c, saved)) {
                    EM_ASM({ var r = Module.semRequest; Module.semRequest = null; r.done(HEAPU8.slice($0, $0 + $1)); }, saved.zip.data(), (int)saved.zip.size());
                } else if (c.why.kind == engine::state::Refusal::Busy) {
                    EM_ASM({ Module.semRequest.why = UTF8ToString($0); }, c.why.text.c_str());
                } else {
                    std::string text = c.why.text;
                    for (size_t i = 1; i < c.missing.size(); i++) text += "\n" + c.missing[i];
                    EM_ASM({ var r = Module.semRequest; Module.semRequest = null; r.fail(new Error(UTF8ToString($0))); }, text.c_str());
                }
            } else {
                std::string zip((size_t)EM_ASM_INT({ return Module.semRequest.zip.length; }), '\0');
                EM_ASM({ HEAPU8.set(Module.semRequest.zip, $0); }, zip.data());
                engine::state::Opened st;
                engine::state::Refusal why;
                if (engine::state::open(zip, engine::game().key, st, why)) {
                    // its point, for the cursor drawn while it loads on a touch screen
                    loadingMouseOf(st.file.meta);
                    loadCursorOf(st.file);
                    // the game started from it: its first picture darkened with the state's cursor only without one kept
                    EM_ASM({ Module.stateCursorKept = $0; var r = Module.semRequest; Module.semRequest = null; r.done(null); }, loadCursorKnown ? 1 : 0);
                }
                else EM_ASM({ var r = Module.semRequest; Module.semRequest = null; r.fail(new Error(UTF8ToString($0))); }, why.text.c_str());
            }
        }
        if (!boxWoken) waitForBrowserFrame(hiddenFrameMs());
        boxWoken = false;
        platform::markFrameYielded();
        {
            // the refresh interval: a short gap of the last 32 frames, the eighth shortest (late frames only make
            // gaps longer, one early by the browser's jitter is not the screen)
            static double lastAt = 0, gaps[32];
            static int seen = 0;
            double at = emscripten_get_now();
            if (lastAt > 0) gaps[seen++] = at - lastAt;
            lastAt = at;
            if (seen == 32) {
                std::nth_element(gaps, gaps + 7, gaps + 32);
                double ms = std::clamp(gaps[7], 4.0, 1000.0 / 60);
                platform::setFrameMs(ms);
                frameShare = ms * 60 / 1000;
                seen = 0;
            }
        }
#endif
        // BLOOMOO_TRACEHASH: the picture and the clock after every frame, for the state round trip's compare
        if (traceHash && !stepping) {
            // the sound of this frame: the voices moved on to the frame's clock at 44.1 khz, what they mixed hashed
            uint64_t sound = 1469598103934665603ull;
            if (headlessMix) {
                static std::vector<int16_t> heard;
                // a sound still being decoded would be heard as silence up to where the decoder is
                engine::state::settle(5000);
                mixer.advance((int)((uint64_t)fixedClock.t * 441 / 10 - (uint64_t)mixedTo * 441 / 10), &heard);
                mixedTo = fixedClock.t;
                for (int16_t v : heard) sound = (sound ^ (uint16_t)v) * 1099511628211ull;
            }
            std::fprintf(stderr, "hash frame %d pass %llu clock %u screen %016llx sound %016llx\n", frame, (unsigned long long)rt.passCount,
                         rt.clock().now(), (unsigned long long)engine::screenHash(rt.screen), (unsigned long long)sound);
        }
        // --state-save: at the end of this frame's passes, once nothing is on the way
        if (!opt.stateSave.empty() && !stateSaved && (stepRegime ? (int)rt.passCount : frame) >= opt.stateSaveAt && running) {
            // what the game decodes in the background ends first, so the save comes on the frame asked for: a run
            // with no window is as fast as the machine, and a shown one's save right behind a scene's hold is the
            // one place the save asks the vblank for its own pass (tests/shell/state_pacing_test.py)
            engine::state::settle(5000);
            engine::state::SaveCtx c(rt, stateHost);
            engine::state::Saved saved;
            if (saveState(c, saved)) {
                stateSaved = true;
                if (!savezip::writeFile(opt.stateSave, saved.zip)) {
                    std::fprintf(stderr, "state: cannot write %s\n", opt.stateSave.c_str());
                    gExitCode = kStateExitRefused;
                    running = false;
                }
                if (!opt.stateKeepSaves.empty()) {
                    std::string why;
                    if (!savezip::replaceFolder(opt.stateKeepSaves, savezip::folderFiles(opt.save.empty() ? defaultSaveDir() : opt.save), why))
                        std::fprintf(stderr, "state: cannot copy the saves: %s\n", why.c_str());
                }
                std::string parts;
                for (auto& [name, n] : saved.sizes) parts += " " + name + "=" + std::to_string(n);
                std::fprintf(stderr, "state: sizes raw %zu zip %zu%s\n", saved.rawSize, saved.zip.size(), parts.c_str());
                std::fprintf(stderr, "state: saved at frame %d pass %llu clock %u scene %s\n", frame, (unsigned long long)rt.passCount, rt.clock().now(),
                             rt.currentScene() ? rt.currentScene()->name().c_str() : "-");
            } else if (c.why.kind != engine::state::Refusal::Busy) {
                // (busy: the next frame asks again)
                gExitCode = stateExit(c, "save");
                running = false;
            }
        }
#ifndef __EMSCRIPTEN__
        // the box's "save state" (gamebox.h wantSave), at the end of this frame's passes as the page's request is
        // answered at the end of a pass: the zip into a slot, or why not (not now: asked again after the next pass)
        if (gameBox && gameBox->wantSave() && running) {
            // (the box's clock goes on while it is down: the wait runs out the same)
            if (!gameBox->isOpen()) gameBox->tick(SDL_GetTicks());
            engine::state::SaveCtx c(rt, stateHost);
            engine::state::Saved saved;
            if (saveState(c, saved)) {
                std::fprintf(stderr, "state: saved at frame %d pass %llu clock %u scene %s\n", frame, (unsigned long long)rt.passCount, rt.clock().now(),
                             rt.currentScene() ? rt.currentScene()->name().c_str() : "-");
                gameBox->saved(saved.zip);
            } else {
                std::string text = c.why.text;
                for (size_t i = 1; i < c.missing.size(); i++) text += "\n" + c.missing[i];
                gameBox->notSaved(text, c.why.kind == engine::state::Refusal::Busy);
                if (!gameBox->wantSave()) std::fprintf(stderr, "state box: %s\n", gameBox->message().c_str());
            }
        }
#endif
#ifndef __EMSCRIPTEN__
        // "play tas recording" / "play tas...": the movie picked
        if (tasDialog)
            if (auto p = tasDialog->take()) {
                tasDialog.reset();
                if (!p->empty()) tasPlayFile(*p, tasDialogEnhanced);
            }
#endif
        // the race (tasrace.h): tab held 3 s in one, the playback again; what tab asked for, done here at the frame's end
        if (tasRun && tabHeld && !tabHoldDone && platform::tas::session()->mode == platform::tas::Session::Live && SDL_GetTicks() - tabDownAt >= 3000)
            tabHoldDone = true, raceAsk = RaceAsk::Leave;
        if (tasRun && gRaceGhostDue && running && platform::tas::session()->mode == platform::tas::Session::Live && !platform::tas::session()->loadingNow &&
            !platform::tas::session()->wantLoad) {
            gRaceGhostDue = false;
            if (startGhost()) platform::tas::session()->say("race again from pass " + std::to_string(platform::tas::session()->racePoint.next), SDL_GetTicks());
        }
        if (tasRun && raceAsk != RaceAsk::None && running && !platform::tas::session()->loadingNow && !platform::tas::session()->wantLoad) {
            namespace tas = platform::tas;
            auto& S = *tas::session();
            const RaceAsk ask = raceAsk;
            if (ask == RaceAsk::Start) {
                static int tries = 0;
                tas::Point pt;
                std::string why;
                if (S.mode != tas::Session::Play || S.seeking() || S.endWaiting || S.playPath.empty()) {
                    raceAsk = RaceAsk::None;
                    S.say("a race starts in a playback that plays", SDL_GetTicks());
                } else if (!tasEndOwed) {
                    // (paused: a pass runs first, the race starts at its end)
                    S.paused = false;
                } else if (!tasPoint(pt, why, true)) {
                    if (++tries > 120) raceAsk = RaceAsk::None, tries = 0, S.say("no race here: " + why, SDL_GetTicks());
                } else {
                    raceAsk = RaceAsk::None;
                    tries = 0;
                    S.racePoint = std::move(pt);
                    if (startGhost()) {
                        // the player's game is this one, from here on live; the movie's is the ghost
                        S.mode = tas::Session::Live;
                        S.paused = false, S.slow = 1, S.advance = 0;
                        tasAudioSync();
                        S.say("race from pass " + std::to_string(S.racePoint.next) + ": tab again from there, hold tab 3 s for the playback",
                              SDL_GetTicks());
                    }
                }
            } else if (ask == RaceAsk::Retry) {
                raceAsk = RaceAsk::None;
                // both games from the race's start again: this one loads its state, the ghost starts anew after it
                if (gGhost) gGhost->stop();
                S.wantLoad = &S.racePoint;
                gRaceGhostDue = true;
            } else {
                raceAsk = RaceAsk::None;
                // the playback again where the race had got to: the movie from the point before it (never this game's
                // state: the player's), up to that pass
                const int64_t at = tasNext();
                if (gGhost) gGhost->stop();
                S.mode = tas::Session::Play;
                const tas::Point* back = S.pointAt(at);
                S.wantLoad = back ? back : &S.startPoint;
                S.seekTo = at, S.seekCuts = false, S.seekFrom = at, S.seekT0 = SDL_GetTicksNS(), S.seekPasses = 0;
                std::fprintf(stderr, "race: over, the playback again at pass %lld\n", (long long)at);
                S.say("the playback again at pass " + std::to_string(at), SDL_GetTicks());
            }
        }
        // the playback handed to the player: the state of this pass (the screen in it), the game started again from it
        // as a game without a tas, in the tas's save folder; nothing recorded, no movie written (tasEnd sees a
        // playback); not a save point yet: asked again after the next frame
        if (tasLiveWanted && running && !platform::tas::session()->loadingNow && !platform::tas::session()->seeking()) {
            auto& S = *platform::tas::session();
            engine::state::settle(5000);
            engine::state::SaveCtx c(rt, stateHost);
            c.pictures = false;
            c.saves = false;
            engine::state::Saved saved;
            auto st = std::make_unique<engine::state::Opened>();
            engine::state::Refusal r;
            if (saveState(c, saved) && engine::state::open(saved.zip, engine::game().key, *st, r)) {
                tasLiveWanted = false;
                std::fprintf(stderr, "tas: live from pass %lld: the game is the player's, nothing recorded (its save folder %s)\n",
                             (long long)tasNext(), S.saveDir.c_str());
                gLiveSaveDir = S.saveDir;
                gLiveTempDir = S.tempDir;
                S.tempDir.clear();
                S.mode = platform::tas::Session::Play;
                S.path.clear();
                gStateToLoad = std::move(st);
                gRestartGame = currentGame().key;
                gTasEndPending = true;
                running = false;
            } else if (c.why.kind != engine::state::Refusal::Busy) {
                tasLiveWanted = false;
                S.say("not live: " + (r ? r.text : c.why.text), SDL_GetTicks());
            }
        }
        // "start tas recording" / "record tas from here": the state at the end of this frame's passes (no picture) and
        // the save folder, the movie's start; not a save point yet: asked again after the next pass
        if (tasHereWanted && running) {
            engine::state::settle(5000);
            engine::state::SaveCtx c(rt, stateHost);
            c.pictures = false;
            c.saves = false;
            // (the screen beside the state as a lossless webp, where it is state)
            c.screen = false;
            engine::state::Saved saved;
            if (saveState(c, saved)) {
                tasHereWanted = false;
                tasRestart({"here", "", platform::tas::stateBlob(saved.zip, savezip::folderFiles(opt.save.empty() ? defaultSaveDir() : opt.save),
                                                                 gfx::regionsActive() ? platform::tas::screenWebp(rt.screen) : std::string()),
                            ""});
            } else if (c.why.kind != engine::state::Refusal::Busy) {
                tasHereWanted = false;
                tasRefuse("no tas from here: " + c.why.text);
            }
        }
        // --state-load-at: the game ends as an exit to the launcher does and starts again from the state
        if (frame == opt.stateLoadAt && !gStateLoadTried) {
            gStateLoadTried = true;
            loadMark("request");
            std::string zip;
            engine::state::Refusal why;
            auto st = std::make_unique<engine::state::Opened>();
            if (!savezip::readFile(opt.stateLoadAtFile, zip, savezip::kMaxTotal)) why.set(engine::state::Refusal::Corrupt, "cannot read " + opt.stateLoadAtFile);
            else {
                loadMark("read");
                engine::state::open(zip, engine::game().key, *st, why);
                loadMark("checked");
            }
            if (why) {
                // nothing of the running game was touched: it goes on
                stateExit(why, "load");
            } else {
                gStateToLoad = std::move(st);
                gRestartGame = currentGame().key;
                running = false;
            }
        }
        // (a tas run ends a pass's frame just before the next pass: a save in between is of the pass just run)
        if (!tasRun) endFrame();
        if (opt.frames >= 0 && frame + (tasEndOwed ? 1 : 0) >= opt.frames) {
            running = false;
            // (the checks: the voices where the run stopped, "tas audio -1: ...")
            if (tasRun && std::getenv("BLOOMOO_TAS_AUDIO")) tasAudioDump(-1);
        }
    }
#ifdef __EMSCRIPTEN__
    // back to the launcher: the launcher's picture the page keeps goes up in the next frame, the hand where the
    // mouse was, and takes taps (web/index.html launcherBack); the rest of the way out goes after it, a piece a
    // frame. without it the game's picture and its hand stay up until the launcher has one: the page copies them
    // while this draw is still in the canvas
    bool launcherUp = false;
    // a state's load in this instance: the game's last picture (the darkened one with its note) held over the page
    // until the next game's first one (index.html holdPicture, Module.firstPicture), as over a new instance
    if (lastShown && !opt.headless && !gRestartGame.empty()) {
        video.redrawPicture();
        EM_ASM({ if (Module.holdPicture) Module.holdPicture(); });
    } else if (lastShown && !opt.headless) {
        if (rt.input().mouseX() > 0 || rt.input().mouseY() > 0)
            EM_ASM({ Module.lastMouse = Array.of($0, $1); }, rt.input().mouseX(), rt.input().mouseY());
        launcherUp = EM_ASM_INT({ return Module.launcherBack ? Module.launcherBack() : 0; });
        if (!launcherUp) {
            video.redrawPicture();
            EM_ASM({ if (Module.holdPicture) Module.holdPicture(); });
        }
    }
#endif
    if (gLoadTiming || gStateToLoad || !gRestartGame.empty()) loadMark("loop left");
    rt.setMixer(nullptr);
    // a game that starts again (a state's or the saves' load) keeps the device for the next game's mixer
    mixer.close(!gRestartGame.empty());
#ifndef __EMSCRIPTEN__
    if (gameBox) gameBox->closeSound();
#endif
    if (gStateToLoad || !gRestartGame.empty()) loadMark("mixer closed");
#ifdef __EMSCRIPTEN__
    if (launcherUp) {
        // the game's ONDONE and unload (what ~Runtime does first) and the push of the saves they wrote, in this task
        // still: a page closed meanwhile loses none of them
        if (rt.app() && rt.app()->current) rt.app()->unload(nullptr);
        EM_ASM({ if (self.storeSaves) storeSaves(); });
        afterPaint();
    }
#endif
    // a game starting again from a state (not one whose save folder is written again in between, runMain): the pictures
    // it has decoded outlive it, for a state of the scene it is in (gKeptPictures). taken before the runtime goes:
    // what its ONDONE writes again is told by the file's generation, as in a run
    {
#ifdef __EMSCRIPTEN__
        const bool stateComing = gStateToLoad || EM_ASM_INT({ return Module.semStateIn ? 1 : 0; });
#else
        const bool stateComing = gStateToLoad != nullptr;
#endif
        auto* ep = rt.currentEpisode();
        auto* sc = rt.currentScene();
        if (stateComing && !gRestartGame.empty() && gSavesAfterDir.empty() && ep && sc &&
            (!gStateToLoad || (gStateToLoad->episode == ep->name() && gStateToLoad->scene == sc->name()))) {
            gKeptPictures.episode = ep->name();
            gKeptPictures.scene = sc->name();
            gKeptPictures.imgs = rt.resources().liveImgs();
            // (the background goes with the scene's end, in the runtime's: after the scripts' last run)
            rt.canvas().keepBkg = &gKeptPictures.bkg;
        }
    }
    // a game starting again keeps its window (and sdl with it); the picture it showed stays until the new one draws
    if (!gRestartGame.empty()) {
#ifdef __EMSCRIPTEN__
        // (the runtime and the mixer go with this scope: nothing of the page may call into them from here on)
        gRuntime = nullptr;
        gWebMixer = nullptr;
#endif
        gGameEnded = true;
        return 0;
    }
    video.close();
    gVideo.reset();
#ifdef __EMSCRIPTEN__
    if (launcherUp) afterPaint();
#endif
    SDL_Quit();
#ifdef __EMSCRIPTEN__
    if (launcherUp) afterPaint();
    // the page's load of a state: the next instance starts from it
    if (EM_ASM_INT({ return Module.semStateIn ? 1 : 0; })) loadMark("game ended");
#endif
    gGameEnded = true;
    return 0;
}

int runMain(int argc, char** argv) {
    setStrictStopArgs(std::vector<std::string>(argv, argv + argc));
    if (argc > 0) {
        std::error_code ec;
        gExePath = hostPathText(std::filesystem::absolute(hostFsPath(argv[0]), ec));
    }
    int r = runGame(argc, argv);
    // the desktop box's load of saves: the game ended with everything of it (its ONDONE and what it wrote on its way
    // out), the loaded saves go in again over that, and the same game starts again in the same window
    while (!gSavesAfterDir.empty() || gStateToLoad || !gRestartGame.empty()) {
        if (gTasEndPending) {
            gTasEndPending = false;
            tasEnd();
        }
        if (gTasSavesPending && platform::tas::session()) {
            std::string why;
            if (!savezip::replaceFolder(platform::tas::session()->saveDir, gTasSavesAfter, why)) std::fprintf(stderr, "tas: the save folder: %s\n", why.c_str());
            gTasSavesPending = false;
            gTasSavesAfter.clear();
        }
        if (!gSavesAfterDir.empty()) {
            std::string why;
            if (!savezip::replaceFolder(gSavesAfterDir, gSavesAfter, why)) std::fprintf(stderr, "load save: %s\n", why.c_str());
            gSavesAfterDir.clear();
            gSavesAfter.clear();
        }
        if (gSettingsAfter) {
            // the window as it is now, as the load itself keeps it (datamenu.cpp apply)
            Settings s = *gSettingsAfter;
            s.fullscreen = settings().fullscreen;
            settings() = s;
            saveSettings(false);
            gSettingsAfter.reset();
            std::fprintf(stderr, "load all data: the settings written again after the game\n");
        }
        if (gStatesAfter.has && !gStatesAfterDir.empty()) {
            std::string why;
            if (!stateslots::replaceAll(gStatesAfterDir, gStatesAfter.files, why)) std::fprintf(stderr, "load save: %s\n", why.c_str());
            else std::fprintf(stderr, "load save: %zu states from the zip\n", gStatesAfter.files.size());
            gStatesAfter = {};
        }
        if (gPlayAfter.has) {
            settings().play[gPlayAfterGame] = {gPlayAfter.seconds, gPlayAfter.last};
            saveSettings(false);
            std::fprintf(stderr, "load save: %s's play time %llds from the zip\n", gPlayAfterGame.c_str(), (long long)gPlayAfter.seconds);
            gPlayAfter = {};
        }
        if (gRestartGame.empty()) break;
        loadMark("game ended");
#ifdef __EMSCRIPTEN__
        // the page's half of a game that ends and starts again in this instance (index.html restartInPlace): the saves
        // the game wrote on its way out pushed, the sound out and the on screen controls cleared, the game's flags
        // gone as a new instance has them
        EM_ASM({ if (Module.restartInPlace) Module.restartInPlace(); });
#endif
        r = runGame(argc, argv);
    }
    // the tas run's end: the verdict of the checks, the movie written (recording), its temp folder gone
    if (auto* S = platform::tas::session()) {
        if (!S->expect.empty()) {
            if (S->desyncAt >= 0 && S->enhancedForced)
                std::fprintf(stderr, "tas: enhanced (shift): parted from the recording at pass %lld, not an error\n", (long long)S->desyncAt);
            else if (S->desyncAt >= 0) std::fprintf(stderr, "tas: desync at pass %lld\n", (long long)S->desyncAt);
            else if (S->screenDiffAt >= 0)
                std::fprintf(stderr, "tas: in sync, %zu passes checked, the picture differs from pass %lld\n", std::min(S->checks.size(), S->expect.size()),
                             (long long)S->screenDiffAt);
            else std::fprintf(stderr, "tas: in sync, %zu passes checked\n", std::min(S->checks.size(), S->expect.size()));
            if (S->desyncAt >= 0 && !S->enhancedForced && !r) r = 5;
        }
        std::fprintf(stderr, "tas: ended at pass %lld, lag %llu loads %llu\n", (long long)S->checks.size(), (unsigned long long)S->lag, (unsigned long long)S->loads);
        if (std::getenv("BLOOMOO_TAS_PROF") && S->passN)
            std::fprintf(stderr, "tas prof: %llu passes, mean %.3f ms, max %.3f ms; %llu ring points, mean %.3f ms, max %.3f ms; ring %zu points %zu kB; %llu packed on the frame, max %.3f ms\n",
                         (unsigned long long)S->passN, S->passNs / 1e6 / S->passN, S->passMaxNs / 1e6, (unsigned long long)S->pointN,
                         S->pointN ? S->pointNs / 1e6 / S->pointN : 0.0, S->pointMaxNs / 1e6, S->ring.size(), S->ringBytes / 1024,
                         (unsigned long long)S->pointInlineN, S->pointInlineMaxNs / 1e6);
        tasEnd();
    }
    // a save state that was refused ends the run with its own code
    if (gExitCode) r = gExitCode;
#ifndef __EMSCRIPTEN__
    // the box's "exit to launcher": the game is gone with everything of it (as a quit), the launcher starts again in
    // this process (strictstop.h)
    if (gToLauncherAfter) {
        std::fprintf(stderr, "exit to launcher: the launcher starts again\n");
        startLauncherAgain();
        std::fprintf(stderr, "exit to launcher: the launcher could not start again\n");
    }
#endif
    // the game's exit, everything of it gone with the scope above (its ONDONE and unload too): the page
    // goes back to the launcher
#ifdef __EMSCRIPTEN__
    if (gGameEnded) {
        platform::stopJobs();
        EM_ASM({ if (Module.gameEnded) Module.gameEnded(); });
    }
#endif
    // the save folder of a playback the player took over (gLiveSaveDir), gone with the process
    if (!gLiveTempDir.empty()) {
        std::error_code ec;
        std::filesystem::remove_all(hostFsPath(gLiveTempDir), ec);
    }
    return r;
}

}
