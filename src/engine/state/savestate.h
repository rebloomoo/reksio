#pragma once
// a save state: the running game as a file that a later build loads back to the same game, to the pass
//. the same file on every target.
//
//   save   at the end of a pass, with nothing on the way. every section writes its part (state/registry.h); anything
//          alive with no serializer refuses the save, all of them listed
//   open   a picked file checked as far as that goes without the game: the zip, the form, the game, every section
//          known and none newer, the scripts' files unchanged. nothing of the running game is touched
//   start  the game started again at the saved scene through its normal start, with the scripts suspended (no
//          ONINIT, no __INIT__), then every section put back over it, the picture drawn in full. the next pass is
//          the one after the save
#include "engine/state/registry.h"

#include <functional>
#include <vector>

namespace bloomoo::engine {
class Input;
}

namespace bloomoo::engine::state {

struct Saved {
    std::string zip;
    size_t rawSize = 0;  // state.bin before the zip
    // each section's bytes, for reports
    std::vector<std::pair<std::string, size_t>> sizes;
};

// whether now is a place a state can be saved at: the end of a pass (one has run), nothing held for files, no job
// and no file request on the way, no script in flight, not quitting, and every condition a game registered
// (Registry::quiet). false with why (Busy): ask again after the next pass. the one test of the command line and
// of any box that offers "save state"
bool savable(Runtime& rt, Refusal& why);
// waits up to ms for the background's jobs and file requests to end (a run with no window is faster than they
// are); where the main loop cannot block (the web) it only answers. true when quiet
bool settle(int ms);
// false with c.why (and c.missing for what has no serializer yet)
bool save(SaveCtx& c, Saved& out);
// the cursor as the game shows it, beside the state at a save (cursor.webp, state.json cursorX...):
// the host's (app_main.cpp, which knows the picture and the cursors) fills its rgba, its top left on the screen and
// the mouse's point in it; false for none. no hook: no cursor stored
struct CursorPicture {
    std::vector<uint8_t> rgba;
    int w = 0, h = 0, x = 0, y = 0, hotX = 0, hotY = 0;
};
void setCursorCapture(std::function<bool(CursorPicture&)> capture);
// and the game's picture without its cursor or anything over it (screenshot.webp): rgb, w x h
void setScreenshotCapture(std::function<bool(std::vector<uint8_t>& rgb, int& w, int& h)> capture);

struct Opened {
    File file;
    std::string app, episode, scene;
    // script::tempIds() as each of the three began its initialize
    int32_t appTemps = 0, episodeTemps = 0, sceneTemps = 0;
    // a file of the scene tree (CNVS) is not the one saved with: the load takes the objects as the changed scripts
    // make them (one the state has and the scripts no longer make is passed over, one they make new keeps its start)
    bool dataChanged = false;
};

// where a load's time goes (app_main.cpp loadMark, BLOOMOO_LOADTIME): called with each step's name as it ends
inline void (*timeMark)(const char* what) = nullptr;

// game: the running or chosen game's key, "" to take the state's own
bool open(const std::string& zip, const std::string& game, Opened& out, Refusal& why);

// rt: a new runtime, not booted. false with c.why: the runtime is then to be thrown away
bool start(LoadCtx& c, const std::string& defPath, const Opened& st);
// after a start: the game's mouse at the saved point (Meta::mouseX / mouseY) from the first pass, and the real
// pointer warped there (Input::warpCursor, where the host has one), so the next move goes on from it. false for a
// state of before that has no point: nothing changes
bool placeMouse(Input& in, const Meta& m);

}
