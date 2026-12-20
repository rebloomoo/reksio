#pragma once
// a tas movie: the game's input pass by pass as text, the header on top, an embedded start state as one
// base64 line at the bottom. no sdl, no runtime: the tas tools (platform/tas.h) and the tests use it
#include "engine/input.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace bloomoo::platform::tas {

// 3: keyframes at the bottom, each what changed since the one before (tas.h keyDelta); a movie with none is written
// as format 1, which every build reads. 2 (whole keyframes with screens) was never published: read, its keyframes
// left out
constexpr int kFormat = 3;
// a keyframe every 18000 passes (5 minutes of the 60 hz clock): BLOOMOO_TAS_KEYFRAME_EVERY (checks) sets another
constexpr int64_t kKeyframeEvery = 18000;

// a state of the game at a pass, in the movie for a fast seek on a fresh load: the state
// zip with its screen and the save folder (stateBlob), the build and data that made it (another's is ignored), the
// state's hash (engine::stateHash, the check line's) checked against the loaded game and the replay's
struct Keyframe {
    int64_t pass = 0;           // the pass that runs after it
    uint64_t hash = 0;
    std::string build, data;    // the "keyframes" line's above it
    std::string blob;
};

struct Movie {
    // the header, in the order it is written
    std::vector<std::string> notes;  // the author's lines at the top, "# " taken off
    std::string created;             // "2026-11-21 14:03:22" (local time of the first recording)
    uint64_t rerecords = 0;
    double recordSeconds = 0;        // wall time spent recording and rerecording
    std::string game;                // games.tsv key
    std::string build;               // the port's version and commit that recorded it ("1.0.0 c23c5f1a")
    bool strict = true;              // strict (enhanced off) or enhanced
    enum Start { PowerOn, Scene, State } start = PowerOn;
    std::string scene;               // Start::Scene: the scene the game starts at (as --scene)
    int randMode = 1;                // engine::pinRandom: 1 fixed, 2 seeded
    uint32_t seed = 0;
    int64_t time = 0;                // the game's time() at clock 0, seconds since 1970 (utc)
    std::string user = "TAS";        // GETUSERNAME
    int mouseX = 0, mouseY = 0;      // the mouse at the start (no event)
    std::string tickstep;            // BLOOMOO_TICKSTEP_MS as recorded, "" for the default
    std::string data;                // the game data's identity (fnv64 hex), playback warns when it differs
    std::string prefix;              // another movie this one goes on from ("" none), beside this file
    uint64_t prefixHash = 0;         // fnv64 of that movie's text
    int format = kFormat;

    // the passes: pass -> the host's calls before it, in order. a pass not here had none
    std::map<int64_t, std::vector<engine::HostEvent>> passes;
    int64_t length = 0;              // passes the movie lasts (the last ones may have no input)
    // comment lines of the body ("# ..." or "// ..." as written), each before the first line of pass >= anchor
    std::vector<std::pair<int64_t, std::string>> comments;
    // the start state (Start::State): a zip of state.zip and the save folder (saves/...), its fnv64 in the header
    std::string state;
    // the keyframes, in the order of their passes (above the state: line, which stays the last)
    std::vector<Keyframe> keyframes;

    const std::vector<engine::HostEvent>* at(int64_t pass) const {
        auto it = passes.find(pass);
        return it == passes.end() ? nullptr : &it->second;
    }
};

// the text into a movie; false with why ("line 12: ...")
bool parse(const std::string& text, Movie& out, std::string& why);
std::string write(const Movie& m);
// everything from `pass` on goes: its input, its comments, the keyframes past it; the length becomes `pass`
void truncate(Movie& m, int64_t pass);
// passes as h:mm:ss.mmm of the 60 hz clock
std::string playtime(int64_t passes);
std::string duration(double seconds);
// the input as the checks' --events (the recheck's message replay too): "F:move:X,Y;F:down;..." with F = pass + offset.
// false with why for what that script has no word for (a right button, a key repeat, focus)
bool exportEvents(const Movie& m, int64_t offset, std::string& out, std::string& why);
// one pass's events as the body writes them, and back
std::string eventsText(const std::vector<engine::HostEvent>& ev);
bool parseEvents(const std::string& text, std::vector<engine::HostEvent>& out, std::string& why);

std::string base64(const std::string& bytes);
bool unbase64(const std::string& text, std::string& out);
uint64_t fnv64(const std::string& bytes);
std::string hex64(uint64_t v);

// the moves a game's input merges (consecutive mouseMoved calls of a game that keeps one waiting move, or one record,
// whatever came between: riu / risp's WM_MOUSEMOVE, rikn / rikwa's merged record): a run of them is its last one.
// ric (the device's lX, lY under the clip) and riwc (a record per axis) take every move: left as they are
void mergeMoves(std::vector<engine::HostEvent>& ev, bool movesMerge);

}
