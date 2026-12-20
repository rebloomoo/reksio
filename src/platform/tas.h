#pragma once
// the tas tools: a movie recorded or played pass by pass, on the fixed 60 hz clock, every source of
// time and chance pinned by the movie's header; savestate slots, a rewind ring, rerecords. the session outlives a
// game that starts again from a state in the same window (app_main.cpp's restart), so a slot's load is one
#include "platform/savezip.h"
#include "gfx/canvas.h"
#include "gfx/surface.h"
#include "platform/tasmovie.h"

#include <cstdint>
#include <deque>
#include <map>
#include <SDL3/SDL_events.h>

#include <algorithm>
#include <string>
#include <vector>

namespace bloomoo::engine {
class Runtime;
}

namespace bloomoo::platform::tas {

enum class Key { None, Pause, Advance, Slow, Save, WriteMovie, SlotNext, SlotPrev, Load, Back1, Back5, ReadOnly, Fork, Hud, Resume, Relaunch };

// what a load goes back to: a start state, the movie as it was, the passes' checks
struct Point {
    bool used = false;
    bool isSlot = false;        // a slot's (its movie counts), not the ring's
    bool powerOn = false;       // the movie's power-on or scene start: the game starts again, no state
    int64_t next = 0;           // the pass that runs after the load
    std::string blob;           // stateBlob(): the state's zip and the save folder
    // the picture as the game left it, where it is state (the refresh regions of strict risp / riu draw on what the
    // screen holds): a state taken with SaveCtx::screen off, so put back after the load. in memory only, never in a
    // movie (a movie's start state keeps it in the state)
    // (deflated: raw it was 960 kB a point, the ring's 64 MB some 67 points, fewer than a long route's grid of
    // kRingSparse, so the far ones went and a seek back replayed from the start)
    std::string screenZ;
    int screenW = 0, screenH = 0;
    std::string screenWebp;     // a keyframe's or the start's (from its blob's screen.webp), put back the same way
    void packScreen(const gfx::Surface& s);
    bool unpackScreen(gfx::Surface& out) const;
    bool hasScreen() const { return screenW > 0 || !screenWebp.empty(); }
    size_t bytes() const { return blob.size() + screenZ.size(); }
    // a ring point taken stored and its screen raw, the packing on the packer's thread (Session::packLater): its
    // number there, 0 when packed. screenRaw: screenZ holds the pixels as they are
    uint64_t packId = 0;
    bool screenRaw = false;
    void keepScreenRaw(const gfx::Surface& s);
    Movie movie;                // the movie at the save (a slot), the input up to `next` is what counts
    std::vector<std::string> checks;  // the passes' check lines up to `next`
    // a keyframe's (Session::keyframes): its state has the screen; its hash is checked against the loaded game
    bool keyframe = false;
    uint64_t keyHash = 0;
};

// a keyframe of the session (the movie's, of this build and data, or made by this run as it played)
struct SessionKeyframe {
    std::string blob;
    uint64_t hash = 0;
    bool fromFile = false;      // read from the movie: not yet checked against the replay
    bool checked = false;       // its hash met the replay's at its pass, or the loaded game's
    bool hashPending = false;   // made by this run: its hash is the state's after its pass, not run yet
};

class Session {
public:
    // Live: a race's player's game (tasrace.h): the host's input reaches it as a game's without a tas, nothing of it
    // goes into the movie, no point or keyframe of it is kept, no check
    enum Mode { Record, Play, Live };
    Mode mode = Record;
    bool readOnly = false;      // a load does not cut the movie: it plays on from the loaded pass
    // a strict movie played with enhanced mode forced (shift held on "play tas recording...", --tas-enhanced):
    // this run only, never the movie's header nor the settings. the game may part from the recording:
    // a desync is said in the hud as a note, not an error; read-only always, no fork, no recording on at the end, no
    // movie written (ctrl+s) and no keyframes made or read (they are of the movie's mode)
    bool enhancedForced = false;
    bool headless = false;
    bool quitAtEnd = false;     // a playback ends the run at the movie's end (headless)
    Movie movie;
    std::string path;           // where the movie is written (record) or read from
    int64_t prefixLength = 0;   // passes of a prefix movie in front of this one's (Movie::prefix)
    std::string verifyPath;     // the check lines compared with (a playback), "" none
    std::string verifyOut;      // the check lines written to, "" none
    std::vector<std::string> expect, checks;
    int64_t desyncAt = -1;      // the first pass whose check differs in clock, rand, mouse, scene or state
    std::string desyncWhat;     // which of them
    int64_t screenDiffAt = -1;  // the first whose picture's hash alone differs (another build's picture)
    // a recording goes on from pass: the played movie's checks past it are dropped, the verdicts cleared
    void forgetChecksFrom(int64_t pass);
    int64_t base = 0;           // the loop's frame of the movie's pass 0
    std::string saveDir;        // the run's own save folder (temp)

    // the host's calls since the last pass (recording)
    std::vector<engine::HostEvent> pending;
    bool paused = false;
    int advance = 0;            // frame advance presses waiting
    int slow = 1;               // 1, 2, 4: the passes at 1/slow the speed
    bool hud = true;
    bool started = false;       // the first start was seen (base set)
    bool full = false;          // the emulator-style overlay: input display, mouse trail and clicks, the input roll
    // where the movie starts (pass 0): its state, or the game's start again
    Point startPoint;
    std::string playPath;       // the movie played (a fork's file is named after it)
    int forks = 0;
    // what the overlay shows of the passes run: the mouse's last places, the presses, the host's time per pass
    std::deque<std::pair<int, int>> trail;
    struct Click {
        int x, y, button;
        int64_t pass;
    };
    std::deque<Click> clicks;
    bool buttonsBefore[3] = {};
    double passMs = 0, fps = 0;
    // the seek bar (a playback): a drag under way, where the pointer is over it (picture x, -1 none)
    bool barDrag = false;
    int barX = -1;
    int slot = 1;
    Point slots[10];
    std::deque<Point> ring;
    size_t ringBytes = 0;
    // (the page's heap is the browser's: 64 MB there, 256 MB on the desktop)
#ifdef __EMSCRIPTEN__
    size_t ringMax = 64u << 20;
#else
    size_t ringMax = 256u << 20;
#endif
    static constexpr int kRingEvery = 30;
    // a seek's points: one every kRingSparse passes, every kRingEvery in the last kRingNear before its target
    static constexpr int kRingSparse = 300, kRingNear = 600;

    // the keyframes by their pass (whole movie's, a prefix's passes counted): the file's of this build and data, the
    // ones this run made every keyframeEvery passes; written into the movie (writeMovie), the ring seeded from them
    std::map<int64_t, SessionKeyframe> keyframes;
    int64_t keyframeEvery = kKeyframeEvery;
    // made and written at all: on (the webp and diff form; off only for the interim publish of
    // 2026-11-26). BLOOMOO_TAS_KEYFRAMES=0 (checks) off: a run makes none and writes format 1 with no keyframe lines; a
    // movie's own still seed the seeks
    bool keyframesOn = true;
    std::string dataId;         // this run's game data (dataIdentity), the keyframes' it writes
    bool keyframeDue = false;   // a keyframe's pass was no save point: the next ring point's pass makes it
    Point keyPoint;             // a keyframe as the point a seek loads (pointAt)
    int64_t fromKeyframe = -1;  // the game was loaded from the keyframe of this pass, its pass not checked yet
    // the race (tasrace.h): its start (the state of its pass), the ghost's own run (--race-ghost)
    Point racePoint;
    bool raceGhost = false;
    int64_t seekPasses = 0;     // the passes a seek ran
    // the newest point at or before `pass`: the ring's, or a keyframe's when that is newer (keyPoint)
    const Point* pointAt(int64_t pass);
    // the replay reached a keyframe's pass with this state hash: a file's checked (or dropped and replaced by the
    // replay's when it differs: false, warned); true when it is the same or there is none
    bool checkKeyframe(int64_t pass, uint64_t hash, uint64_t nowMs);
    // the keyframe of pass dropped (its state differs from the replay's, or would not load), warned
    void dropKeyframe(int64_t pass, const std::string& why, uint64_t nowMs);
    // a load asked for (a slot, the ring), done by the loop after its passes
    const Point* wantLoad = nullptr;
    Point loadingPoint;         // the point being loaded, kept until the game started from it
    int64_t seekTo = -1;        // the movie plays fast up to this pass (a seek, a ring load's way to its pass)
    bool seekCuts = false;
    int64_t seekFrom = 0;       // where the seek began, and when (ns): its time on stderr
    uint64_t seekT0 = 0;
    uint64_t prof[4] = {};      // a seek's time in its passes, the waits, the checks, the ring's points (ns)
    // a run's played passes' host time (ns): all, the longest, the ring points' and their longest (BLOOMOO_TAS_PROF=1
    // prints them at the end: tests/shell/tasperf_test.sh)
    uint64_t passN = 0, passNs = 0, passMaxNs = 0, pointN = 0, pointNs = 0, pointMaxNs = 0;
    // (the ring points packed on the frame: the packer was behind, a fast run's)
    uint64_t pointInlineN = 0, pointInlineMaxNs = 0;
    int seeksDone = 0;      // at seekTo the movie is cut there (a rewind while read-write), else it plays on
    bool loadingNow = false;
    bool saveWanted = false;    // F5: at the end of the next pass's frame
    uint64_t lag = 0, loads = 0;
    double recordStart = 0;     // wall seconds when recording last began
    std::string message;
    uint64_t messageUntil = 0;

    // the checks' tas keys (--tas-keys "PASS:save;PASS:load;..."): each done once, at the turn before that pass
    struct ScriptKey {
        int64_t pass;
        Key key;
        int slot;
        int64_t seek = -1;  // "seek:N": the seek bar to pass N
        bool quit = false;  // "quit": the run ends there
        bool audio = false; // "audio": the mixer's voices on stderr ("tas audio: ...", Mixer::describe)
        bool done = false;
    };
    std::vector<ScriptKey> scriptKeys;
    bool parseKeys(const std::string& text, std::string& why);
    // the run's temp folder (the save folder's parent), removed at the end
    std::string tempDir;

    int64_t passOf(int64_t frame) const { return frame - base; }
    bool seeking() const { return seekTo >= 0; }
    bool fromMovie() const { return mode == Play || seeking(); }
    // a load came back at `pass`: read-write cuts the movie there and records on (a rerecord), read-only plays on
    void loadedAt(int64_t pass);
    // recording from this pass on, the movie cut there, rerecords + 1; a read-only playback's fork goes to a file of
    // its own beside the movie (NAME-fork1.tas, ...), the movie it played stays as it was
    void fork(int64_t pass, uint64_t nowMs);
    // where the movie is written: path, or a new file beside the one played (NAME-fork1.tas, ...) when there is none
    void ensurePath();
    // the playback reached the movie's end: it waits there (paused, endWaiting) for the first key or click to the
    // game, which records on (resumeAtEnd); a headless run (--tas-continue) records on at once, a checks run without
    // it ends
    void atEnd(uint64_t nowMs);
    // resume after the end: read-write from here on, the movie appended to (read-write: the movie played, or
    // --tas-record's file; read-only: a file of its own beside it, NAME-fork1.tas, as a fork), rerecords + 1
    void resumeAtEnd(uint64_t nowMs);
    bool endWaiting = false;
    // a relaunch's restart (the game quit at the end of a pass and started again from power-on, its save folder kept):
    // the next start goes on at the pass after it (app_main.cpp)
    bool relaunching = false;
    // --tas-keys P:resume: the first input after the end, scripted (a checks run's): records on there
    bool resumeArmed = false;
    void say(const std::string& text, uint64_t nowMs);
    // the passes' checks: the line of a pass, compared with the expected one
    void check(int64_t pass, const std::string& line);
    // a point into the ring every kRingEvery passes, the oldest dropped past ringMax
    void keep(Point p, int64_t playhead = 0);
    // the ring past ringMax: dense near the playhead, sparse far from it
    void trim(int64_t playhead);
    // a ring point's deflate (the state's zip, the save folder, the screen) off the frame: the point is kept stored and
    // raw, the packer's thread packs it, packedIn puts the packed one in its place (a deflate on the frame held it 20
    // to 60 ms every 30 passes: the movie stuttered twice a second).
    // false: no thread for it (the packer behind, a web build with no threads), the point is packed here
    bool packLater(Point& p, const std::string& stateZip, const std::vector<savezip::File>& saves);
    void packedIn(int64_t playhead);
    // the points after a pass go (the movie was cut there: they are of another branch)
    void ringCut(int64_t pass);
    // the ring's newest point at or before `pass`
    const Point* ringAt(int64_t pass) const;
    bool ringHas(int64_t next) const {
        for (auto& p : ring)
            if (p.next == next) return true;
        return false;
    }
    // the movie written (record mode), with the record time
    // keepText: the file's own text, kept letter for letter but for its format line and keyframes (--tas-bake)
    bool writeMovie(double nowSeconds, std::string& why, const std::string* keepText = nullptr);
    // the check lines written (verifyOut)
    void writeChecks() const;
};

Session*& session();
// the page's (web): a .tas written into the file system to play, a tas row of its box ("here", "play", ...)
std::string& webDrop();
std::string& webAsk();
// the page's: the movie of webDrop to play with enhanced mode forced (shift held on the click that picked it)
bool& webDropEnhanced();
// shift held now (sdl's key state): "play tas recording..." with it plays the movie in enhanced mode
bool shiftHeld();
// the note an enhanced playback shows (the toast at its start, the hud's verdict line)
constexpr const char* kEnhancedNote = "enhanced mode (shift): may not match the recording";

// the movie read with its prefix movies in front (their passes first); false with why
bool readMovie(const std::string& path, Movie& out, int64_t& prefixLength, std::string& why);

// a keyframe as the movie keeps it (format 3): what changed since
// the one before it (the first: since the movie's start state, or nothing for a power-on or scene start). a zip of
// "kf" (the base's pass), state.json whole, "sections" (each section of state.bin: same / xor / full) with
// "sec/N", and the save folder's files that changed ("saves/...", "gone" the ones removed)
std::string keyDelta(const std::string& baseBlob, const std::string& fullBlob, int64_t basePass);
bool keyApply(const std::string& baseBlob, const std::string& delta, std::string& fullBlob, std::string& why);
// a parsed movie's keyframes from the file's deltas to whole blobs (format 3; a format 2 file's whole ones were never
// published: dropped). keyframes that do not apply are dropped from there on, said in why
void resolveKeyframes(Movie& m, std::string& why);
// whole blobs to deltas, for writing (the first against the start state)
void deltaKeyframes(Movie& m);

// every source of time and chance the game has, pinned to the movie's header for this runtime: the crt seed and the
// counter half (engine::pinRandom), System's time() and GETUSERNAME, sekai's QueryPerformanceCounter / timeGetTime on
// the game clock, strict or enhanced, the music's cursor on the game clock
void pin(const Movie& m, engine::Runtime& rt);
// a pass's check line: pass, clock, the crt's seed and draws, the mouse, the scene, the picture's hash; every 60th
// pass the full state hash too
std::string checkLine(engine::Runtime& rt, int64_t pass);
// the background work of the pass done before the next one (decodes, file reads; the web's fetches): a load takes
// the same passes on any machine
void quiet();

// a state's zip and the save folder as one zip (state.zip, saves/...), the zip with no pictures; and back
// screenWebp: the screen beside the state (a keyframe's, a movie's start state's under the refresh regions), "" none
// packed=false: stored, not deflated (a ring point: in memory only, taken every 30 passes while the movie plays)
// the save folder's files as savezip::folderFiles reads them, read again only when the game wrote or removed one
// (Vfs::writeCount) or a file's size or time is other: a ring point read the whole folder every 30 passes
std::vector<savezip::File> folderFilesNow(const std::string& dir);
std::string stateBlob(const std::string& stateZip, const std::vector<savezip::File>& saves, const std::string& screenWebp = "", bool packed = true);
bool openBlob(const std::string& blob, std::string& stateZip, std::vector<savezip::File>& saves, std::string& why,
              std::string* screenWebp = nullptr);
// the screen as a lossless webp: each 16-bit pixel as 8-bit rgb by
// bit replication (5, 6, 5 bits), which gives back every 16-bit value exactly; and back
std::string screenWebp(const gfx::Surface& s);
bool screenFromWebp(const std::string& webp, gfx::Surface& out);

// the game data's identity: fnv64 of its manifest (index.txt) or its application.def, "" when neither is there
std::string dataIdentity(const std::string& dataDir, const std::string& game);
// what of this machine is not the recording's (the build, the game data, the tick step), a line each; "" all the same.
// such a movie plays all the same when asked (a box: "play anyway"), it may part from the recording's game
std::string mismatch(const Movie& m, const std::string& dataDir);
std::string buildText();
std::string nowText();
double wallSeconds();

// the controls: true when the key is the tas tools' (not the game's). F2 pause, F3 one pass, F4 slow motion, F5 save
// (shift: write the movie), F6 next slot (shift: previous), F8 load, F9 back 1 s (shift: 5 s), F10 read-only, F12 hud
Key keyOf(int sdlKey, bool shift);
// the tas controls for the debug overlay (F1's last mode): a line each, the
// key in a column of its own and what it does, under "-- group --" lines; a recording's keys or a playback's (with
// its seeking), only
std::string keyHelp(bool playback = false);
// a tas run's ctrl keys as the f keys they stand for (ctrl+1..ctrl+0 / ctrl+- / ctrl+= f1..f12, ctrl+s shift+f5,
// ctrl+e f10, ctrl+k shift+f10), its release too (held: the presses made so); the ctrl keys alone: true, dropped
bool ctrlKeys(SDL_Event& ev, std::map<int, std::pair<int, int>>& held);
// the message of the last action (Session::say) as a toast at the bottom, the hud on or off
void drawToast(gfx::Surface& pic, const Session& s, uint64_t nowMs);
bool isTasKey(int sdlKey);
// the names of the fields two check lines differ in, ", " apart ("screen", "clock, rand", ...)
std::string differingFields(const std::string& a, const std::string& b);
// a playback's own keys (left, right, space: seek, pause, a pass on or back); the game's while recording
inline bool isPlayKey(int k) { return k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_SPACE; }

// the hud's input roll: at most kRollPast lines of the passes before next
// (grey), then the next input's (yellow) and kRollAhead after it: at most 5. each pass's text as hudInputs
constexpr int kRollPast = 2, kRollAhead = 2;
struct RollLine {
    int64_t pass;
    std::string text;
    bool next;  // the first at or after the next pass: yellow
};
// two rolls side by side: the right one the mouse's moves only, the left one the rest (the buttons,
// the keys, a relaunch, the focus, ...). each takes its own 2 past and 2 coming lines of its own kind, a pass's
// other inputs left out of it
enum class RollKind { All, Moves, Rest };
std::vector<RollLine> inputRoll(const Movie& m, int64_t next, RollKind kind = RollKind::All);
// where a roll is drawn (its black box at its most lines; the moves' at the right edge, the rest's left of it), the
// characters a line keeps
struct RollRect {
    int x0, y0, x1, y1, chars;
};
inline RollRect rollRect(int w, RollKind kind) {
    const int y0 = 47, y1 = y0 + 10 * (kRollPast + 1 + kRollAhead) + 5;
    return kind == RollKind::Moves ? RollRect{w - 300, y0, w - 2, y1, 48} : RollRect{w - 604, y0, w - 304, y1, 49};
}
// a pass's inputs for the hud: at most kHudInputs of them, then "+N more"; "-" for none
constexpr size_t kHudInputs = 5;
std::string hudInputs(const std::vector<engine::HostEvent>& ev);
// the hud's lines
std::vector<std::string> hudLines(const Session& s, engine::Runtime& rt, int64_t pass, bool fast, uint64_t nowMs);
// what a pass leaves the overlay: the mouse's place, the presses (after the pass)
void notePass(Session& s, engine::Runtime& rt, int64_t pass, double hostMs);
// the hud and the overlay drawn into a copy of the picture (never the game's screen); the seek bar of a playback at
// the bottom
// the hud's lines' height at the picture's top (drawHud), for the debug overlay's readout below it
int hudHeight(const Session& s, engine::Runtime& rt, int64_t next, bool fast, uint64_t nowMs);
// the mouse's trail and the presses' rings (the hud's full overlay; the debug overlay's all and all + hidden modes)
void drawMouseMarks(gfx::Surface& pic, const Session& s, int64_t next);
void drawHud(gfx::Surface& pic, Session& s, engine::Runtime& rt, int64_t next, bool fast, uint64_t nowMs);
// the seek bar: its top in the picture, and the pass under a picture x
constexpr int kBarH = 14;
inline bool onBar(const gfx::Surface& pic, int y) { return y >= pic.h - kBarH; }
// the full overlay's input row (the buttons, the keys held, the pass's time): above the seek bar
inline gfx::Rect inputRowRect(int w, int h) { return {6, h - kBarH - 30, w, h - kBarH - 8}; }
// the debug overlay's tas key lines (overlay.cpp): a block stacked above the input row, never over it or the bar,
// lines of `wide` letters at most (the debug font's 6 px)
inline gfx::Rect keyHelpRect(int w, int h, int lines, int wide) {
    const int y1 = h - kBarH - 30 - 4;
    return {0, y1 - 11 * lines - 2, std::min(w, wide * 6 + 8), y1};
}
int64_t barPass(const Session& s, int width, int x);

}
