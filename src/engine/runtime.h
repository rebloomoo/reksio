#pragma once
#include <algorithm>
#include <array>
// the running game: application tree plus the per-frame loop (CWindow::domodal / Tick)
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/scene.h"
#include "engine/state/io.h"

namespace bloomoo::engine {

struct ScenePrep;

// passes on a fixed grid of game time, however often the screen refreshes: each presented
// frame owes its real time (times the speed); whole grid steps of it are run, the rest waits
class PassPacer {
public:
    // passes to run now; a held game (a load waiting) owes nothing
    // at most `maxPasses` now; the rest stays owed for the next frames (a slow frame is not
    // followed by a bigger one), and more than a second behind is let go
    int take(uint32_t realMs, int speed, double passMs, bool held, int maxPasses = 1 << 30) {
        if (!held) owed_ += (double)realMs * speed;
        double most = std::max(1000.0 * speed, 4.0 * passMs);
        if (owed_ > most) owed_ = most;
        int n = std::min((int)(owed_ / passMs), maxPasses);
        owed_ -= (double)n * passMs;
        return n;
    }

    // the real time a frame owes the game: a hidden page (web) owes nothing, and neither does
    // the first frame after it, so the time away is skipped, not caught up
    uint32_t realStep(uint32_t elapsedMs, bool hidden, uint32_t maxMs) {
        bool skip = hidden || wasHidden_;
        wasHidden_ = hidden;
        if (skip) return 0;
        return elapsedMs < 1 ? 1 : elapsedMs > maxMs ? maxMs : elapsedMs;
    }

    // a save state keeps what is owed (state/registry.h HostLoop)
    double owed() const { return owed_; }
    void setOwed(double v) { owed_ = v; }

private:
    double owed_ = 0;
    bool wasHidden_ = false;
};

// GameProfile::logicHz: CSurface::Flip waits in GetFlipStatus(DDGFS_ISFLIPDONE) for the flip before it (shown at
// the next vblank, floor(k * 1000 / hz) ms of game time). a pass that flips while one is pending ends at that vblank
// and its own flip shows at the one after; any other pass is followed by the next after `pass` ms
struct VblankPacer {
    explicit VblankPacer(uint32_t pass) : pass(pass), gap(pass) {}
    uint32_t pass;
    uint32_t gap;            // from the start of the pass just run to the next one's
    uint32_t flipDone = 0;   // the vblank the last flip shows at
    static uint32_t vblankAfter(uint32_t t, uint32_t hz) {
        // the first floor(k * 1000 / hz) after t
        uint64_t k = (uint64_t)t * hz / 1000 + 1;
        while (k * 1000 / hz <= t) k++;
        return (uint32_t)(k * 1000 / hz);
    }
    void passed(uint32_t t, bool flips, uint32_t hz) {
        gap = pass;
        if (!flips) return;
        if (t < flipDone) {
            gap = flipDone - t;
            flipDone = vblankAfter(flipDone, hz);
        } else {
            flipDone = vblankAfter(t, hz);
        }
    }
};

// CWindow::Tick: does this pass's tick run for the game, with the window's active byte as given
inline bool windowTickRuns(const GameProfile& g, bool windowActive) { return !g.tickOnlyWhenActive || windowActive; }

class Runtime : public Engine {
public:
    explicit Runtime(Clock* clock = nullptr) : Engine(clock) {}
    ~Runtime() override;

    // loads application.def from the data folder and initializes the start scene
    bool boot(const std::string& defPath = "dane/application.def");
    // a save state's start (state/savestate.h): the same application, but its initialize goes into this episode and
    // scene in place of the STARTWITH ones. the caller has the scripts suspended (objects::suspendScripts), so no
    // ONINIT and no __INIT__ runs. false when the game has no such episode or scene (nothing is started then)
    // temps: the temp_N counter the application, the episode and the scene each began its initialize with
    bool bootAt(const std::string& defPath, const std::string& episode, const std::string& scene, const std::array<int32_t, 3>& temps);
    // the def boot was given, for a save state's file refs
    std::string defPath;
    // the picture of the state as it is, composed now (no pass, no observer). with frames still decoding nothing is
    // composed, unless wait: then they are decoded first
    void composeNow(bool wait = false);
    // one CWindow::domodal pass; false once the game asked to exit
    bool frame(bool draw = true);
    // CWindow::Redraw 0x10002ff4 with the runtime's screen as the back surface
    void windowRedraw(bool force) override;
    // n passes for one presented frame, game time moving stepMs between them (F7: n = 20)
    // nextSkip: the game time before each pass after the first, asked after the pass before it ran (else stepMs);
    // kStopPasses ends the frame there, the picture then composed from the state the last pass left
    static constexpr uint32_t kStopPasses = 0xffffffffu;
    bool frames(int n, uint32_t stepMs, const std::function<uint32_t()>* nextSkip = nullptr);
    // what the canvas shows (every item's priority, visibility, rect and drawKey, the background's place): a
    // change from one pass to the next is a pass whose CWindow::Redraw had something to flip
    uint64_t canvasKey();
    // windowed play may hold a frame for background decodes (headless stays exact in time)
    bool allowHold = false;
    // the caller moves the clock itself and stops moving it while a hold is on, so a released
    // hold does not take its real duration back off the game clock
    bool manualTime = false;
    // real time spent waiting is not game time. a clock that moves by passes never saw that time,
    // and taking it back would run the clock backwards: Inertia's TICK then gets 49 days of
    // elapsed time and never gets through them
    void takeBackWait(uint32_t ms) {
        if (!manualTime) skipAhead((uint32_t)-(int32_t)ms);
    }
    bool held() const { return holding_ || sceneHold_; }
    // passes run so far (calls of frame), for the state checks
    uint64_t passCount = 0;
    // tests: every pass composes the screen, the way the dll's loop does (the reference the
    // split redraw is checked against)
    bool composeEveryPass = false;
    // the tas tools' seek: its passes run as the ones a shown frame does not show (no picture composed), the target's
    // picture composed after them (composeNow)
    bool noDraw = false;

    Application* app() const { return app_.get(); }
    SceneBase* currentScene() const;
    SceneBase* currentEpisode() const;
    // the presenter's question, not the game's: the screen is not the current scene's picture (nothing composed
    // yet, or composed in a scene a GOTO has left or is about to leave once its files are in). only read
    bool screenLeaving() const;

    // debug: start the first episode at this scene instead of its STARTWITH
    std::string startScene;

    // the 16 bit back buffer CWindow::Redraw composes into
    gfx::Surface screen;

    // per-frame subsystems in CWindow::Tick order, filled in by later layers
    std::function<void()> redraw;          // after CWindow::Redraw, e.g. present
    std::function<void()> pollInput;       // DirectInput pollers
    std::function<void()> tickAnimations;  // CAnimationManager::domodal
    std::function<void()> tickSounds;      // CSoundManager::domodal
    std::function<void()> tickCollisions;  // CCollisionInspector::tick
    // right after the screen was composed, before the pass's scripts move anything: the debug overlay's look at the
    // state the picture shows (DebugOverlay::follow). not the dll's, nothing of the game may change in it
    std::function<void()> composed;

private:
    template <class T>
    friend struct state::StateIo;
    // the application of a def, not initialized yet
    bool loadApp(const std::string& defPath);
    void redrawCanvas(bool draw);
    // CWindow::Tick 0x101010d0: from the redraw to the pollers' flush
    void windowTick(bool draw);
    // ric's CWindow::domodal 0x100e0de0, the managers' half (windowDomodal)
    void windowDomodalRic(bool draw);
    // riu's CWindow::Tick 0x100a3c10 with no message waiting (runtime.cpp)
    void windowTickRiu(bool draw);
    // the scene a GOTO waits to switch to; its files are read and decoded on a worker first
    SceneBase* pendingTarget() const;
    bool prepared(SceneBase* target);
    // CApplication::domodal 0x1000270c: the application pass, then a RELOAD's next game
    void appDomodal();
    std::shared_ptr<ScenePrep> prep_;
    std::shared_ptr<ScenePrep> keep_;  // what the last switch loaded, alive until the next one
    bool sceneHold_ = false;
    std::unique_ptr<Application> app_;
    bool holding_ = false;
    bool passShown_ = true;  // the pass running now composes the screen
    const SceneBase* composedIn_ = nullptr;  // the scene current when the screen was last composed
    uint64_t holdSince_ = 0;
    uint32_t heldSkip_ = 0;
    // ric: the exe's loop has called domodal once before its first GetMessageA
    bool firstDomodal_ = false;
};

}
