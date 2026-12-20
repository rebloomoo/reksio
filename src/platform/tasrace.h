#pragma once
// the tas race: tab in a playback,
// and the player's own game runs live from that pass beside the movie's, a ghost: the two side by side, the player's
// on the left (raceSplit, before drawn under it, raceBlend). the ghost is a game of its own, never this one: on the
// desktop a second process of this same program (--race-ghost), on the page the
// same game in a web worker. it plays the movie from the race's state, pass for pass as this game allows it, its own
// rand, clocks (the passes'), save folder, ini and checks; nothing of it is shared with the player's game but the
// frames it sends back. the link between the two is local only: the child's standard input and output (no socket)
#include "gfx/surface.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::platform::tas {

// a frame of the ghost: the screen after its pass, its game's mouse
struct GhostFrame {
    int64_t pass = -1;
    int mouseX = 0, mouseY = 0;
    bool desync = false;  // its checks have parted from the movie's (it says so on its stderr too)
    int cursorShape = 0;  // its game's cursor (engine::CursorShape), drawn on its half
    bool cursorVisible = false;
    gfx::Surface screen;
};

// the parent's side: the ghost started, told how far it may go, its newest frame
class Ghost {
public:
    Ghost();
    ~Ghost();
    // the ghost process: exe and its arguments (this program, --race-ghost BLOB PASS and the movie's); false with why
    bool start(const std::vector<std::string>& argv, std::string& why);
    bool running() const;
    // the ghost may run its passes up to and with pass
    void allow(int64_t pass);
    // the newest frame at or before pass that came; false when none has
    bool frameAt(int64_t pass, GhostFrame& out);
    // the newest frame's pass, -1 none
    int64_t newest() const;
    // how many times it was started (a race's retries count)
    int starts() const;
    void stop();

    struct Impl;

private:
    std::unique_ptr<Impl> d_;
};

// the ghost's side (--race-ghost): wait until the parent allows the pass (false: the parent is gone, the ghost ends)
bool ghostWait(int64_t pass);
// the frame of the pass just run, to the parent
// (check: the pass's check line, which the page keeps for its checks, Module.raceChecks; the desktop's ghost writes its
// own with --tas-verify-out)
void ghostSend(int64_t pass, const gfx::Surface& screen, int mouseX, int mouseY, int cursorShape, bool cursorVisible, bool desync,
               const std::string& check = "");

// how a race shows the two games: side by side, the
// player's on the left and the ghost's on the right, each at its full size in one picture twice as wide (the
// default); or the old blend, the player's at 2/3 over the ghost's at 1/3 (BLOOMOO_RACE_VIEW=blend, the page's
// ?raceblend)
enum class RaceView { Split, Blend };
RaceView raceView();

// the two pictures side by side: mine on the left, the ghost's on the right, out mine.w * 2 x mine.h. a ghost of
// another size is left out (its half black); "you" and "TAS" small at each half's bottom left
void raceSplit(gfx::Surface& out, const gfx::Surface& mine, const gfx::Surface& ghost);

// the two pictures as one: the player's at 2/3 over the ghost's at 1/3 (the tas 33%, mine 67%); a
// ghost of another size is left out
void raceBlend(gfx::Surface& out, const gfx::Surface& mine, const gfx::Surface& ghost);

// the player's mouse on a split picture: only its left half (0 .. gameW - 1) is the player's game. a point on the
// ghost's half (x >= gameW) is on the tas: a move there goes to the game at its right edge (gameW - 1), a press
// there is left out (onTas); a release reaches the game at the edge, so no button stays down
struct RaceMouse {
    int x = 0;
    bool onTas = false;
};
RaceMouse raceMouse(int pictureX, int gameW);

}
