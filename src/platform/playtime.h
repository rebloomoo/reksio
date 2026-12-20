#pragma once
// how long each game was played, for the launcher's menu of a game (gamepicker.cpp): counted while the game
// runs its passes, so not while it is stopped (the window or the page in the background with background pause
// on, the save box, the desktop's options box), held for files, or not running at all (a frozen page, a machine
// asleep). kept in the launcher's settings (settings.h Settings::play) on the desktop and the web alike
#include <cstdint>
#include <string>

namespace bloomoo::platform {

class PlayClock {
public:
    // on: a real run (no checks); the game's last start is now
    PlayClock(std::string game, bool on, int64_t unixNow);
    ~PlayClock();
    // once a frame, running: the game runs its passes now. the time since the last call counts when it ran then
    // and now, and the loop came round in between (a gap over kPlayGapMs is a frozen page or a machine asleep)
    void tick(uint64_t nowMs, bool running);
    // no frame comes until the game is back (a hidden page that stops): the time up to the next one is not play
    void away() { ran_ = false; }
    // what is counted so far into the settings and their file
    void flush();
    int64_t countedMs() const { return ms_; }

private:
    std::string game_;
    bool on_;
    uint64_t lastMs_ = 0;
    bool ran_ = false;
    int64_t ms_ = 0, flushedMs_ = 0;
};
// the counted time is written this often (ms of play, so only while unpaused): a kill loses at most this much
constexpr int64_t kPlaySaveMs = 10000;
// the longest time between two frames of a running game: a pass every 100 ms in the background, a slow frame
constexpr uint64_t kPlayGapMs = 1000;
// the clock of the game running now, written down (the page going: pagehide, hidden, blur; web/index.html
// through bloomoo_play_flush). none running: nothing
void flushPlayClock();

}
