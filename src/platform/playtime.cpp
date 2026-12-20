#include "platform/playtime.h"

#include "platform/settings.h"

#include <cstdio>
#include <cstdlib>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace bloomoo::platform {

static PlayClock* gRunning = nullptr;

void flushPlayClock() {
    if (gRunning) gRunning->flush();
}

#ifdef __EMSCRIPTEN__
extern "C" EMSCRIPTEN_KEEPALIVE void bloomoo_play_flush() {
    flushPlayClock();
    // a hidden page that stops draws no frame until it is shown again
    if (gRunning && settings().pauseUnfocused && EM_ASM_INT({ return document.visibilityState === 'hidden' ? 1 : 0; })) gRunning->away();
}
// what the running game's clock counted, for the page's checks (tests/web/launcher_e2e.js)
extern "C" EMSCRIPTEN_KEEPALIVE double bloomoo_play_ms() { return gRunning ? (double)gRunning->countedMs() : -1; }
#endif

PlayClock::PlayClock(std::string game, bool on, int64_t unixNow) : game_(std::move(game)), on_(on) {
    if (!on_) return;
    gRunning = this;
    settings().play[game_].last = unixNow;
    saveSettings(false);
}

PlayClock::~PlayClock() {
    flush();
    if (gRunning == this) gRunning = nullptr;
}

void PlayClock::tick(uint64_t nowMs, bool running) {
    if (!on_) return;
    uint64_t d = nowMs > lastMs_ ? nowMs - lastMs_ : 0;
    lastMs_ = nowMs;
    if (running && ran_ && d <= kPlayGapMs) ms_ += (int64_t)d;
    ran_ = running;
    if (ms_ - flushedMs_ >= kPlaySaveMs) flush();
}

void PlayClock::flush() {
    if (!on_) return;
    // whole seconds go in, what is left of one waits for the next
    int64_t whole = (ms_ - flushedMs_) / 1000;
    if (whole <= 0) return;
    flushedMs_ += whole * 1000;
    settings().play[game_].seconds += whole;
    saveSettings(false);
    // for the checks that turn the clock on (BLOOMOO_PLAYCLOCK, tests/shell/dropzip_test.sh): what each write added
    if (std::getenv("BLOOMOO_PLAYCLOCK")) std::fprintf(stderr, "play: %s +%lld s\n", game_.c_str(), (long long)whole);
}

}
