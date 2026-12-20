#include "engine/runtime.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/peek.h"

#include "engine/perf.h"
#include "engine/rvecstatics.h"
#include "formats/refs.h"
#include "formats/startorder.h"
#include "objects/canvasobserver.h"
#include "platform/hostpath.h"
#include "platform/jobs.h"

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <set>

#include <SDL3/SDL_timer.h>

#include "platform/vfs.h"
#include "script/cnv.h"

namespace bloomoo::engine {

Runtime::~Runtime() {
    // nemo.exe deletes the CApplication after its loop; ~CMC_Application 0x10037bb0 starts with
    // ONDONE (no flag check) and the current episode's unload(0) (vtable +0xf8):
    // NAPISYOFERTA's GAME^EXIT is followed by "sig GAME ONDONE". the scene tree goes down before
    // the engine members it uses
    app_.reset();
    // riwc's ~CApplication 0x1000e2a0: CSoundCodec::done_codecs 0x100d9a60
    if (auto f = game().codecsDone) f();
    if (auto f = game().runtimeEnded) f();
}

bool Runtime::boot(const std::string& defPath) {
    Runtime::defPath = defPath;
    // riwc's CApplication ctor 0x1000df90: CSoundCodec::init_codecs 0x100d9990, before preinitializeApplication
    if (auto f = game().codecsInit) f();
    // preinitializeApplication 0x100172c0: an application.bin next to the def is read instead
    std::string bin = defPath;
    if (bin.size() > 4 && bin.compare(bin.size() - 4, 4, ".def") == 0) bin.replace(bin.size() - 4, 4, ".bin");
    if (bin != defPath)
        if ((app_ = loadApplicationBinary(*this, bin))) {
            app_->initialize(nullptr);
            return true;
        }
    if (!loadApp(defPath)) return false;
    app_->initialize(nullptr);
    // debug start: the episode's first scene still runs (it creates the shared objects the
    // other scenes use), then the requested one replaces whatever it queued
    if (!startScene.empty())
        if (SceneBase* ep = currentEpisode()) ep->gotoScene(startScene);
    return true;
}

bool Runtime::loadApp(const std::string& path) {
    defPath = path;
    auto data = platform::vfs().read(path);
    if (!data) return false;
    auto def = std::make_shared<script::CnvFile>(script::parseCnv(*data));
    defs.push_back(def);
    app_ = loadApplication(*this, *def);
    return app_ != nullptr;
}

void Runtime::composeNow(bool wait) {
    if (!wait && !canvas().readyToDraw()) return;
    if (screen.w != canvas().width || screen.h != canvas().height) screen.resize(canvas().width, canvas().height);
    if (gfx::regionsActive()) canvas().renderWhole(screen);
    else canvas().render(screen);
    composedIn_ = currentScene();
    if (composed) composed();
}

bool Runtime::bootAt(const std::string& defPath, const std::string& episode, const std::string& scene, const std::array<int32_t, 3>& temps) {
    if (auto f = game().codecsInit) f();
    if (!loadApp(defPath)) return false;
    SceneBase* ep = app_->find(episode);
    SceneBase* sc = ep ? ep->find(scene) : nullptr;
    if (!ep || !sc) {
        app_.reset();
        return false;
    }
    // the STARTWITH pointers (+0x13c, +0x138) are what initialize goes into: the saved ones for this one call
    SceneBase* appStart = app_->start;
    SceneBase* epStart = ep->start;
    app_->start = ep;
    ep->start = sc;
    app_->forcedTemps = temps[0];
    ep->forcedTemps = temps[1];
    sc->forcedTemps = temps[2];
    app_->initialize(nullptr);
    app_->start = appStart;
    ep->start = epStart;
    return true;
}

// a held frame shows the last picture again and runs no pass; the real time it took is taken
// back off the game clock, so the next pass sees the clock where the held one would have.
// a hold gives up after 250 ms and decodes on the spot
struct ScenePrep {
    SceneBase* target = nullptr;
    std::atomic<int> left{1};  // jobs not finished yet
    std::mutex lock;
    Resources::Prepared res;
    std::set<std::string> seen;
    std::vector<std::string> dirs;
    std::string cnvPath;
    std::shared_ptr<script::CnvFile> cnv;
    bool done() const { return left.load(std::memory_order_acquire) == 0; }
};

SceneBase* Runtime::pendingTarget() const {
    if (!app_) return nullptr;
    if (app_->pending) return nullptr;  // an episode switch is rare, it loads in place
    SceneBase* ep = app_->current;
    return ep ? ep->pending : nullptr;
}

namespace {
bool fileExists(const std::string& f) { return platform::vfs().exists(f); }

void prepFile(const std::shared_ptr<ScenePrep>& p, const std::string& path);

// queues the files not seen yet; the counter goes up before the jobs exist
void prepMore(const std::shared_ptr<ScenePrep>& p, const std::vector<std::string>& paths) {
    std::vector<std::string> fresh;
    {
        std::lock_guard<std::mutex> l(p->lock);
        for (auto& f : paths)
            if (p->seen.insert(f).second) fresh.push_back(f);
    }
    p->left.fetch_add((int)fresh.size(), std::memory_order_acq_rel);
    for (auto& f : fresh) platform::runInBackground([p, f] { prepFile(p, f); }, true);
}

// one job per file, so the workers share them and the web slices them into frames
void prepFile(const std::shared_ptr<ScenePrep>& p, const std::string& path) {
    std::string ext = path.substr(path.rfind('.') + 1);
    if (ext == "ann") {
        auto a = Resources::loadAnn(path);
        {
            std::lock_guard<std::mutex> l(p->lock);
            p->res.anns.push_back({path, a});
        }
        if (a) {
            std::vector<std::string> sounds;
            for (auto& e : a->file.events)
                for (auto& f : e.frames)
                    if (!f.sound.empty()) sounds.push_back(f.sound);
            prepMore(p, formats::resolveRefs(sounds, {"wavs"}, fileExists));
        }
    } else if (ext == "img") {
#ifdef __EMSCRIPTEN__
        // a scene can name pictures it only shows one at a time (piraci: bkg, floor and wall of six levels, 8M
        // pixels each, 450 MB with what decoding them takes): those wait for the script's own LOAD. what the
        // web build's memory limit is about; the load is a little later, the game's clock takes it back
        constexpr int64_t kMostAhead = 2000000;
        auto t = platform::vfs().read(path);
        if (t && formats::imgPixels(*t) > kMostAhead) {
            p->left.fetch_sub(1, std::memory_order_acq_rel);
            return;
        }
#endif
        auto i = Resources::loadImg(path);
        std::lock_guard<std::mutex> l(p->lock);
        p->res.imgs.push_back({path, i});
    } else if (ext == "wav") {
        auto w = Resources::loadSound(path);
        std::lock_guard<std::mutex> l(p->lock);
        p->res.sounds.push_back({path, w});
    } else if (ext == "class" || ext == "seq") {
        if (auto t = platform::vfs().read(path)) {
            std::vector<std::string> d2 = p->dirs;
            d2.push_back(path.substr(0, path.rfind('/')));
            prepMore(p, formats::resolveRefs(formats::textFileRefs(*t), d2, fileExists));
        }
    }
    p->left.fetch_sub(1, std::memory_order_acq_rel);
}
}

// reads, parses and decodes ahead what the target scene's script names: its cnv, the classes
// and sequences that names, their animations, pictures and sounds
bool Runtime::prepared(SceneBase* target) {
    if (prep_ && prep_->target == target) {
        if (!prep_->done()) return false;
        resources().adopt(prep_->res);
        if (prep_->cnv) putPreparsed(prep_->cnvPath, prep_->cnv);
        keep_ = std::move(prep_);
        return true;
    }
    auto p = std::make_shared<ScenePrep>();
    p->target = target;
    p->cnvPath = target->cnvPath();
    p->dirs = {target->dataDir()};
    if (SceneBase* ep = target->parentScene()) p->dirs.push_back(ep->dataDir());
    prep_ = p;
    // web: everything the build's manifest lists for the scene comes over the network first,
    // in one request (a static host: its start pack and single files); the reading and decoding below then finds it in
    // memory
    const std::vector<std::string>* man = platform::vfs().manifest(target->name());
    static const bool trace = std::getenv("BLOOMOO_TRACE") != nullptr;
    // with what its cnv and classes name in turn (read as soon as the scene loads)
    std::vector<std::string> all = platform::vfs().sceneFetch(target->name(), p->cnvPath), files, later;
    // what only names built at run time reach comes last in the same request, and the start does not wait
    // for it: ric's INTRO_1 held START's last picture for its album's 18 pages and their narration, 6 of
    // its 10 mb, while START's music played and the page said 99%
    platform::vfs().sceneSplit(target->name(), all, files, later);
    // its BACKGROUND too, named in the application's file and not in its script: a big one
    // took the load 25-48 ms on the main loop (DOROZKA, WYKOPALISKA, BDUSA, BDASH)
    std::string background = target->background.empty() ? std::string() : resolveFile(target->background, target->dataDir());
    // web: the board its __INIT__ loads by a variable (ric's ARCADE, the room G_SARCADEOBJECTS names: its pictures,
    // the figure walked there, the talk it starts with), read now and waited for with the start: it is loaded right
    // away. only a read (engine/peek.h); natively there are no such lines
    std::vector<std::string> boardFirst, board;
    if (auto* vars = platform::vfs().initBoards(target->name())) {
        std::vector<std::string> watch;
        for (auto& v : *vars) watch.push_back(v.find(' ') == std::string::npos ? "var " + v : v);
        for (auto& v : peekValues(*this, watch)) {
            if (v.empty() || v.find_first_of("\\/.") != std::string::npos) continue;
            std::string b = platform::Vfs::normalize(resolveFile(v + ".CNV", target->dataDir()));
            if (!platform::vfs().has(b)) continue;
            auto more = platform::vfs().withNamed({b});
            if (trace) std::fprintf(stderr, "prep %s: board %s, %zu files\n", target->name().c_str(), b.c_str(), more.size());
            if (auto* first = platform::vfs().boardFirst(b)) boardFirst.insert(boardFirst.end(), first->begin(), first->end());
            board.insert(board.end(), more.begin(), more.end());
        }
    }
    // web: the files its __INIT__ loads by a variable's value (ric's DIALOGS: [G_SDIALOGCHARACTER+"_TLO.IMG"], the
    // character the room set before its goto; miotlisko's KAMIEN_TLO.IMG waited 2.5 s), read now and waited for with
    // the start, ahead of its other start files (its __INIT__ reads them first: DIALOGS' start is 3.5 MB, past the 3 s
    // hold), out of what the scene's later files and folder would bring. only a read (engine/peek.h)
    std::vector<std::string> initFiles;
    if (auto* loads = platform::vfs().initLoads(target->name()))
        for (auto& [var, post] : *loads) {
            auto v = peekValues(*this, {"var " + var});
            if (v.empty() || v[0].empty() || v[0].find_first_of("\\/.") != std::string::npos) continue;
            std::string f = platform::Vfs::normalize(resolveFile(v[0] + post, target->dataDir()));
            if (!platform::vfs().has(f)) continue;
            if (trace) std::fprintf(stderr, "prep %s: %s from %s\n", target->name().c_str(), f.c_str(), var.c_str());
            later.erase(std::remove_if(later.begin(), later.end(), [&](const std::string& x) { return platform::Vfs::normalize(x) == f; }),
                        later.end());
            initFiles.push_back(f);
        }
    files.insert(files.begin(), initFiles.begin(), initFiles.end());
    // web: the BACKGROUND waited for with the start, the first thing the scene shows (ric's MAGIC read its bkg.img
    // from the request's tail, 0.9 s); what the room reads first ahead of its music and folder (formats/startorder.h:
    // a scene held its 3 s with the room's entry talk still last in the stream, miasto's nar_m223 1.7 s)
    std::string bg;
    if (!background.empty()) {
        bg = platform::Vfs::normalize(background);
        later.erase(std::remove_if(later.begin(), later.end(), [&](const std::string& f) { return platform::Vfs::normalize(f) == bg; }),
                    later.end());
        if (!platform::vfs().manifest(target->name())) bg.clear();
    }
    if (!bg.empty() || !board.empty()) files = formats::startOrder(bg, files, boardFirst, board);
    size_t startFiles = files.size();
    files.insert(files.end(), later.begin(), later.end());
    if (trace)
        std::fprintf(stderr, "prep %s: %zu files (%zu with what its scripts name, %zu of them after it started)\n",
                     target->name().c_str(), man ? man->size() : (size_t)0, all.size(), later.size());
    std::string name = target->name();
    platform::vfs().prefetch(files, [p, background, name] {
        // web: what the scene can load later, then the scenes it can go to, in the background
        platform::vfs().sceneEntered(name);
        platform::runInBackground([p, background] {
            if (!background.empty()) prepMore(p, {background});
            if (auto data = platform::vfs().read(p->cnvPath)) {
                p->cnv = std::make_shared<script::CnvFile>(script::parseCnv(*data));
                prepMore(p, formats::resolveRefs(formats::textFileRefs(*data), p->dirs, fileExists));
            }
            p->left.fetch_sub(1, std::memory_order_acq_rel);
        }, true);
    }, false, false, startFiles);
    return false;
}

uint64_t Runtime::canvasKey() {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](uint64_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    gfx::Canvas& c = canvas();
    mix((uint64_t)(uintptr_t)c.background());
    mix((uint64_t)(uint32_t)c.backgroundX() << 32 | (uint32_t)c.backgroundY());
    for (const auto& it : c.items()) {
        mix((uint64_t)(uintptr_t)it.d);
        mix((uint64_t)(uint32_t)it.priority);
        const bool v = it.d->isVisible();
        mix(v);
        if (!v) continue;
        gfx::Rect r = it.d->getRect();
        mix((uint64_t)(uint32_t)r.x0 << 32 | (uint32_t)r.y0);
        mix((uint64_t)(uint32_t)r.x1 << 32 | (uint32_t)r.y1);
        mix(it.d->drawKey());
    }
    return h;
}

bool Runtime::frames(int n, uint32_t stepMs, const std::function<uint32_t()>* nextSkip) {
    int done = 0;
    if (sceneHold_) {
        uint64_t now = SDL_GetTicks();
        SceneBase* t = pendingTarget();
        if (t && !prepared(t) && now - holdSince_ < 3000) return true;
        sceneHold_ = false;
        takeBackWait((uint32_t)(now - holdSince_));
        // the rest of the held pass: the switch, where the dll's loop would have done it
        appDomodal();
        if (!app_ || app_->exitRequested) return false;
    }
    if (holding_) {
        uint64_t now = SDL_GetTicks();
        if (!canvas().readyToDraw() && now - holdSince_ < 250) return true;
        holding_ = false;
        takeBackWait((uint32_t)(now - holdSince_));
        if (heldSkip_) skipAhead(heldSkip_);
        if (!frame(true)) return false;
        done = 1;
    }
    for (int i = done; i < n; i++) {
        bool last = i == n - 1;
        uint32_t skip = i > 0 ? (nextSkip ? (*nextSkip)() : stepMs) : 0;
        if (skip == kStopPasses) {
            // the pass before did not compose: the picture of the state it left (no pass, no observer)
            // (a picture still decoding keeps the last one shown)
            composeNow();
            return true;
        }
        if (last && allowHold && !canvas().readyToDraw()) {
            holding_ = true;
            heldSkip_ = skip;
            holdSince_ = SDL_GetTicks();
            return true;
        }
        if (skip) skipAhead(skip);
        // only the pass that gets shown composes the picture; the others redraw the state
        if (!frame((last && !noDraw) || composeEveryPass)) return false;
        if (sceneHold_) return true;
    }
    return true;
}

SceneBase* Runtime::currentEpisode() const { return app_ ? app_->current : nullptr; }

SceneBase* Runtime::currentScene() const {
    SceneBase* ep = currentEpisode();
    return ep ? ep->current : nullptr;
}

bool Runtime::screenLeaving() const {
    SceneBase* sc = currentScene();
    if (!sc || composedIn_ != sc) return true;
    return (app_ && app_->pending) || (app_ && app_->current && app_->current->pending);
}

// CWindow::domodal 0x10002d15: Tick 0x100049c6 (Redraw(0) vtable 0x28, the pollers' tick
// (+0xb4, vtable 0), CXTimer::domodal, CAnimationManager::domodal, CSoundManager::domodal,
// CCollisionInspector::tick, the pollers' flushSignals (vtable 4), the MC listeners (+0xa4,
// nobody registers one in this game)) then the application's domodal (vtable 0x2c), which
// runs pending scene changes
// CRefreshScreen 0x100cd0c0: the canvas observers' notifications around the redraw; the
// picture is only composed for the pass that gets shown, the notifications and what the
// redraw leaves on the objects (Canvas::redrawState) come every pass
void Runtime::redrawCanvas(bool draw) {
    if (screen.w != canvas().width || screen.h != canvas().height) screen.resize(canvas().width, canvas().height);
    SceneBase* sc = currentScene();
    bool initial = sc && sc->initialUpdate;
    objects::canvasRedrawFrame(
        canvas(), initial,
        [&] {
            // CUnit6::onInitialUpdate 0x10005f1f: +0x58 = 1, the first redraw starts the music
            sc->initialUpdate = false;
            input().unit().updated = true;
            // risp's onInitialUpdate 0x1005d510: the unit's queued playables first (input_risp.cpp)
            if (auto f = game().unitInitialUpdate) f();
            sc->startMusic(nullptr, false);
        },
        [&] {
            PerfScope ps(PerfRender);
            // risp / riu: the screen keeps its picture between redraws and only the invalidated regions are drawn
            // again (gfx/refreshregion_riwc_ric_riu_risp.cpp), so every pass redraws them, shown or not
            const bool regions = gfx::regionsActive();
            if (draw || regions) canvas().render(screen), composedIn_ = sc;
            else canvas().redrawState(screen);
            if (regions) canvas().presented();
            // CWindow::Redraw 0x10102f60 in window mode: CSurface::Blt 0x100cff40 of each refresh
            // rect hands it to the second display (update 0x10026ae0). the port keeps no refresh
            // rects (CRefreshScreen+0x17c): the shown picture goes as one rect of the screen
            if (draw && secondary) secondary->update(screen, {0, 0, screen.w, screen.h}, clock().now());
            if (draw && composed) composed();
        });
}

// a REDRAW on a hidden pass composes nothing either: the shown pass draws over it
void Runtime::windowRedraw(bool force) {
    if (!force && !appActive) return;
    redrawCanvas(passShown_);
}

bool Runtime::frame(bool draw) {
    if (!app_) return false;
    // risp's PostQuitMessage: Tick 0x10062160 returns -1 on WM_QUIT and domodal ends
    if (quitPosted) return false;
    passCount++;
    setTracePass(passCount);
    input().passBegins();
    passShown_ = draw;
    struct Shown {
        bool& f;
        ~Shown() { f = true; }
    } shown{passShown_};
    graveyard.clear();
    if (game().windowDomodal) {
        // Czarodzieje.exe's loop 0x406bf0: domodal once, then GetMessageA, TranslateMessage, DispatchMessageA, the
        // mouse poll 0x4072c0 and domodal again for every message. a pass here is one message (there is always one:
        // the window procedure leaves WM_PAINT unvalidated) and the domodal after it
        if (firstDomodal_) {
            input().pumpMessage(canvas());
            input().pollMouseDirect(canvas());
        }
        firstDomodal_ = true;
        windowDomodalRic(draw);
    } else if (game().tickRiu) {
        // riu's CWindow::domodal 0x100a3ce0: Tick, then (once a frame has set +0x40) the application's vt 0x30. a
        // Tick with a message dispatches only it (the window procedure, Input::dispatchRiu); the frame comes with the
        // first Tick that finds none. so each waiting message gets its own pass of the application before the frame
        while (input().dispatchRiu(canvas())) {
#ifdef __EMSCRIPTEN__
            // web: a goto a message's handler set (riu's menu, a click on a chapter) waits for its scene's start as
            // the pass's own does (the hold below), before the application's pass that switches; frames() runs that
            // pass once the start came, the messages still waiting after it. without it the switch came at once and
            // the scene read its start one file at a time, a round trip each (riu's chapter 2: 55 files, 5.7 s)
            if (allowHold && !sceneHold_ && firstDomodal_ && app_ && !app_->exitRequested)
                if (SceneBase* t = pendingTarget(); t && !prepared(t)) {
                    sceneHold_ = true;
                    holdSince_ = SDL_GetTicks();
                    return true;
                }
#endif
            if (firstDomodal_ && app_ && !app_->exitRequested) appDomodal();
            if (!app_) return false;
        }
        windowTickRiu(draw);
        firstDomodal_ = true;
    } else {
        // nemo.exe 0x40814d: the window messages GetMessageA handed out are dispatched first
        input().dispatchMessages();
        windowTick(draw);
    }
    if (allowHold && !sceneHold_)
        if (SceneBase* t = pendingTarget(); t && !prepared(t)) {
            sceneHold_ = true;
            holdSince_ = SDL_GetTicks();
            return true;
        }
    PerfScope ps(PerfScenes);
    appDomodal();
    return app_ && !app_->exitRequested;
}

// CWindow::Tick 0x101010d0 (W 0x10101960). riwc's 0x100e9ae0 runs all of it only while the window's
// active byte (+0xac) is 1, nothing otherwise (tickOnlyWhenActive)
void Runtime::windowTick(bool draw) {
    if (!windowTickRuns(game(), input().windowActive)) return;
    redrawCanvas(draw);
    if (redraw) redraw();
    // CWindow::Tick 0x101010d0: the second display's redraw when +0x74 is set
    if (secondary) secondary->redraw(clock().now());
    // CWindow::Tick 0x101010d0: every poller's tick (vtable 0) right after the redraw
    input().tick();
    if (pollInput) pollInput();
    if (objects::dllTraceOn()) objects::dllTrace("tick", "");
    {
        PerfScope ps(PerfTimers);
        timers().poll();
    }
    {
        PerfScope ps(PerfAnims);
        anims().domodal();
    }
    if (tickAnimations) tickAnimations();
    {
        PerfScope ps(PerfSounds);
        sounds().domodal();
        tickMusic();
    }
    if (tickSounds) tickSounds();
    // CWindow::Tick 0x100049c6: CCollisionInspector::tick after timers, animations and sounds
    collisions().tick();
    if (tickCollisions) tickCollisions();
    // the pollers' flushSignals: queued mouse and keyboard events reach the scripts here
    {
        PerfScope ps(PerfInput);
        input().flush(canvas());
    }
}

// ric's CWindow::domodal 0x100e0de0: with the window active (+0x98) its vt 0x28 (CWindow::Redraw 0x100e1440),
// CXTimer::domodal (+0x5c), the application's CAnimationManager::domodal (+0x14) and CSoundManager::domodal (+0x18),
// CCollisionInspector::tick (+0x30); then the application's vt 0x2c (appDomodal, after the scene hold), whose answer
// or the window's +0x28 ends the loop. no pollers: the exe calls the keyboard and the mouse itself (Input::pumpMessage,
// pollMouseDirect)
void Runtime::windowDomodalRic(bool draw) {
    if (!input().windowActive) return;
    redrawCanvas(draw);
    if (redraw) redraw();
    if (objects::dllTraceOn()) objects::dllTrace("tick", "");
    {
        PerfScope ps(PerfTimers);
        timers().poll();
    }
    {
        PerfScope ps(PerfAnims);
        anims().domodal();
    }
    if (tickAnimations) tickAnimations();
    {
        PerfScope ps(PerfSounds);
        sounds().domodal();
        tickMusic();
    }
    if (tickSounds) tickSounds();
    collisions().tick();
    if (tickCollisions) tickCollisions();
}

// riu's CWindow::Tick 0x100a3c10, no message: with the window active (+0xec) CXTimer::domodal (+0xcc), the
// CAnimationManager (0x100f3c40) and the CSoundManager (0x102b5588) domodals, the window's vt 0x20 (Redraw), +0x40 and
// 0x102b55dd set, then the keyboard poll 0x1002a200 (keyboardPoll). no pollers, no collision tick (riu checks
// collisions as objects move), no flushSignals
void Runtime::windowTickRiu(bool draw) {
    if (!input().windowActive) return;
    // risp 0x10062160: the FPS counter before CXTimer::domodal
    if (auto f = game().tickFpsCount) f(clock().now());
    if (objects::dllTraceOn()) objects::dllTrace("tick", "");
    {
        PerfScope ps(PerfTimers);
        timers().poll();
    }
    {
        PerfScope ps(PerfAnims);
        anims().domodal();
    }
    if (tickAnimations) tickAnimations();
    {
        PerfScope ps(PerfSounds);
        sounds().domodal();
        tickMusic();
    }
    if (tickSounds) tickSounds();
    redrawCanvas(draw);
    if (redraw) redraw();
    input().riuFrameRan = true;
    // MOV byte ptr [0x102b55dd], 1: random_vector's write of that byte is gone (rvecstatics.h)
    rvec::frameByteWritten(true);
    // risp 0x10062160: CWindow::processMessages 0x10063a90, then the frame count, then the keyboard poll
    if (auto f = game().tickProcessMessages) f();
    {
        PerfScope ps(PerfInput);
        if (auto f = game().keyboardPoll) f(input(), clock().now());
    }
}

// CApplication::domodal 0x1000270c: CMC_Application::domodal 0x100049bc answers whether a next
// game (RELOAD, +0x148) is set; then the directory of that name under the root: when it exists,
// the application and its structure parser are deleted, the cd path and the Wavs path move
// there and its data folder's application.def is parsed and initialized. a missing directory
// leaves everything running and asks again on the next pass. the window loop goes on either way
void Runtime::appDomodal() {
    if (auto f = game().applicationDomodal) return f(*app_);
    app_->domodal();
    if (app_->nextGame.empty()) return;
    std::string dir = platform::vfs().root() + "/" + app_->nextGame;
#ifndef __EMSCRIPTEN__
    std::error_code ec;
    if (!std::filesystem::is_directory(platform::hostFsPath(dir), ec)) return;
#endif
    prep_.reset();
    keep_.reset();
    sceneHold_ = holding_ = false;
    graveyard.clear();
    app_.reset();
    if (!platform::vfs().mount(dir)) return;
    boot();
}

}
