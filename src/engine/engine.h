#pragma once
// engine hub: clock, timers, object factory, services used by script objects
#include "engine/anim.h"
#include "engine/collision.h"
#include "engine/input.h"
#include "engine/music.h"
#include "engine/resources.h"
#include "engine/secondary.h"
#include "engine/sound.h"
#include "engine/state/io.h"
#include "engine/timers.h"
#include "gfx/canvas.h"
#include "script/cnv.h"

#include <functional>
#include <map>
#include <memory>
#include <string>

namespace bloomoo::objects {
class Object;
class Container;
class Font5;
}

namespace bloomoo::engine {

// CPublicTrash N 0x10100800 / W 0x10101090, the CWindow's +0xa8, made last in the CWindow ctor: a
// CXVector(0x65, 0.75) with its own 10000 ms notificator entry in the CXTimer list. the only adder
// is CMC_Behaviour::runOnTimer N 0x100415d0 (the window's +0xa8, vt 0x2c CXVector::add 0x100047eb);
// getPublicTrashInterface has no caller in the dll or either exe (export tables only)
class PublicTrash {
public:
    // CXVector::add: appended, a second add of the same object makes a second slot
    void add(objects::Object* o, std::weak_ptr<int> alive);
    // the object left its container set to delete (CXObject::setToDelete, +0xc): the trash frees
    // it when a sweep reaches it. false when it is not in the trash (the dll leaks it then)
    bool retire(std::unique_ptr<objects::Object>& own, objects::Object* o);
    // the notificator's onTimer N 0x10100930 (vtable 0x1019e0b0, thunk 0x10006f73)
    void onTimer();
    size_t size() const { return items_.size(); }

private:
    template <class T>
    friend struct state::StateIo;
    struct Item {
        objects::Object* o;
        std::weak_ptr<int> alive;
        bool toDelete = false;
    };
    std::vector<Item> items_;
    std::vector<std::unique_ptr<objects::Object>> owned_;
};

struct AudioState;

class Engine {
    // the sound's part of a save state reads and puts back the stream and its names (audiostate.h)
    friend struct AudioState;
    // and the other parts (state/registry.h)
    template <class T>
    friend struct state::StateIo;

public:
    explicit Engine(Clock* clock = nullptr);
    virtual ~Engine();

    Clock& clock() { return *clock_; }
    // moves game time on without real time passing (fast forward between ticks)
    void skipAhead(uint32_t ms) { gameClock_.ahead += ms; }
    TimerList& timers() { return timers_; }
    // CWindow::OnCreate N 0x10101a90 (vtable 0x2c): CXTimer::add(0, 1, this), the window form. the
    // exes call it on WM_CREATE only once the CWindow exists (nemo 0x406fa0, Rex5 0x406fc0), and
    // they create the window before the CWindow (nemo WinMain 0x407380): it never runs in either
    // game, and nothing here calls it
    void onCreate();
    // CWindow::OnTimer N 0x10101b10 (vtable 0x34): returns 0
    int onWindowTimer(const void* id);
    // CWindow::SetTimer N 0x10101e00: a unit: the unit form, else the window form. its only
    // caller is CUnit6::setTimer 0x10028230, whose thunk 0x10006d61 only the export table names
    void setTimer(const void* id, uint32_t ms, std::shared_ptr<TimerUnit> unit, bool check);
    // CWindow::KillTimer N 0x10101e40: CXTimer::remove(id); only CUnit6::killTimer 0x10028260 calls
    // it, export only
    void killTimer(const void* id);
    // CWindow+0x70 CRefreshScreen, the CApplication animation manager, shared graphics
    gfx::Canvas& canvas() { return canvas_; }
    // the same CRefreshScreen as a graphics object (getGraphicsObject of a CANVASOBSERVER)
    gfx::ScreenObject& screenObject() { return screen_; }
    // CWindow+0x74: the CSecondaryDisplay CreateSurface makes for a second HWND, else null
    std::unique_ptr<SecondaryDisplay> secondary;
    AnimationManager& anims() { return anims_; }
    Resources& resources() { return resources_; }
    Input& input() { return input_; }
    // CWindow+0x4c CCollisionInspector
    CollisionInspector& collisions() { return collisions_; }
    // CUnit6+0x88 CRandomPlayable (PLAYRAND), kept by objects/animo.cpp
    std::shared_ptr<void> randomPlayable;
    // CApplication::setDefaultFont N 0x10017d40 / W 0x10018090 and getDefaultFont N 0x10017d50 /
    // W 0x100180a0: +0x28, a CFont5 pointer the CApplication ctor (N 0x10017650, W 0x100176e0)
    // sets to 0; not owned. unreachable in RiKN/RiKwA: their stubs 0x10006154 / 0x1000590c are
    // named only by the export table, on both dlls
    void setDefaultFont(objects::Font5* f) { defaultFont_ = f; }
    objects::Font5* getDefaultFont() const { return defaultFont_; }
    // a graphics object is being destroyed: off the canvas, out of buttons and collisions
    void forgetDrawable(gfx::Drawable* d) {
        canvas_.remove(d);
        input_.forget(d);
        collisions_.forget(d);
    }

    using Creator = std::function<std::unique_ptr<objects::Object>(objects::Container*, const script::CnvElement*)>;
    // creation phase follows CMC_ObjectsContainer::resolveObjects
    void registerType(const std::string& type, int phase, Creator c);
    // a type no switch of resolve knows, made through CMC_Scene::resolveEx 0x10083990 by the
    // module the container's scene (+0x3c) names in DLLS: nothing without that module
    void registerModuleType(const std::string& type, const std::string& module) { moduleTypes_[type] = module; }
    static int phaseOf(const std::string& type);

    // creates every object of a definition file in the original phase order, keeps the file alive
    std::vector<objects::Object*> createObjects(objects::Container* c, std::shared_ptr<script::CnvFile> f);
    // runs init (parse, ONINIT) for created objects in order
    void initObjects(const std::vector<objects::Object*>& objs);

    std::unique_ptr<objects::Object> create(objects::Container* c, const script::CnvElement* e);

    // keeps definition files referenced by clones and class instances alive
    std::vector<std::shared_ptr<script::CnvFile>> defs;
    // a file whose objects a scene made (its own cnv, a CNVLOADER's): kept as defs are, and let go once that scene
    // is unloaded and the next one is too (forgetScene; a frame's graveyard may still hold its objects). before, every
    // visit of a scene kept its parsed cnv for good: rikwa's RTYPE, entered again on each lost life, grew the heap
    // 0.3 mb a time. the dll's objects are unchanged, only the port's copy of the text goes
    void keepDef(objects::Container* scene, std::shared_ptr<script::CnvFile> f) {
        defs.push_back(f);
        defOwners_.push_back({scene, f.get()});
    }

    // scene lifecycle hooks, overridden by the runtime (graphics, audio)
    virtual void onSceneInitializing(objects::Container* scene) {}
    virtual void onSceneInitialized(objects::Container* scene) {}
    virtual void onSceneUnloading(objects::Container* scene) {}

    // sound: the mixer is optional (headless), the manager polls finished effects
    audio::Mixer* mixer() const { return mixer_; }
    void setMixer(audio::Mixer* m) { mixer_ = m; }
    SoundManager& sounds() { return sounds_; }

    // CWindow::StartMusic 0x10101ca0: the same file still playing is left alone, anything
    // else stops the old stream at once and opens a new one (no fades)
    void startMusic(const std::string& file, bool loop);
    // CUnit6::startMusic 0x10028270, `start` is the scene's shouldMusicBeStarted
    void unitStartMusic(const std::string& name, bool force, bool start);
    // CWindow::StopMusic: the stream is deleted
    void stopMusic();
    // CMC_Scene::stopMusic's call of the unit's stopMusic (vt 0x70): CWindow::StopMusic, or nothing in risp
    // (unitStopMusicEmpty, the ICF empty body 0x1004bc40)
    void unitStopMusic();
    // PostQuitMessage (risp's CWindow::QuitOnError 0x10063430): the next Tick's PeekMessageA takes WM_QUIT and
    // CWindow::domodal ends (Runtime::frame)
    bool quitPosted = false;
    // straight to the stream's buffer; a new stream starts at 0
    void setMusicVolume(int centibels);
    int musicVolume() const;
    // CWindow::setMusicPan 0x10102530 / setMusicFreq 0x10102540
    void setMusicPan(int cb);
    void setMusicFreq(int hz);
    bool musicPlaying() const;
    // CWindow::OnActivateApp 0x1000301c: on a change of +0xc4 the canvas gets onFocusOn 0x10004ea8 /
    // onFocusOff 0x10003cce (vtable 0x11c / 0x120); riwc's 0x100ea390 the same on +0xac (CRefreshScreen::onFocusOn
    // 0x100d3290 / onFocusOff 0x100d32b0: notify(3) / notify(4) with +0x16c set, the observer's ONWINDOWFOCUSON /
    // ONWINDOWFOCUSOFF); ric's 0x100e1600 has no same state test (+0x50's vt 0x118 / 0x11c every call). the mouse
    // restore / reset around it is the input's (Input::onActivateApp). then the exe's window procedure, after the
    // call: CWindow::Invalidate(NULL) while the flag is 1 (ric 0x406acf..0x406aec, riwc 0x402455..0x402472):
    // activated. both reached through Input::onActivateApp (the input's hooks), the screen before the mouse
    void activateApp(bool active);
    void activated(bool active);
    // CWindow::Redraw(bool force) 0x10002ff4 (vtable 0x28): only when forced or while the app
    // is active (+0xc4), CRefreshScreen::Redraw 0x100cd0c0 into the back surface, then the
    // flip / blit to the window (platform: the runtime presents after its pass)
    virtual void windowRedraw(bool force);
    // +0xc4 (riwc +0xac, ric +0x98) is 0 from the CWindow constructor, but the exe's WinMain calls
    // OnActivateApp(TRUE) (vtable 0x38) right after it, before the screen exists (+0x70 null: no canvas call):
    // nemo.exe 0x407380, Rex5.exe 0x408313, Czarodzieje.exe 0x406e7a, Wehikul.exe 0x402d4f. riu's and risp's exes
    // (ReksioUfo.exe 0x401000, ReksioPiraci.exe 0x401000) make no such call: there the flag follows the input's
    // (Input::appActive, true from the start), the dll window procedure's WM_ACTIVATEAPP
    bool appActive = true;
    MusicStream* musicStream() { return music_.get(); }
    const std::string& musicName() const { return musicName_; }
    // the stream's timer; ONMUSICLOOPED on the current scene for each loopStarted
    void tickMusic();
    void setMusicScene(objects::Container* scene) { musicScene_ = scene; }
    void forgetScene(objects::Container* scene);
    std::string lastMusic;  // CUnit6+0x98

    // objects taken out of their container while their own code still runs; freed next frame
    std::vector<std::unique_ptr<objects::Object>> graveyard;
    // CWindow +0xa8
    PublicTrash publicTrash;

    // scene files parsed ahead on a worker; taken (once) by the scene that loads them
    void putPreparsed(const std::string& path, std::shared_ptr<script::CnvFile> f) { preparsed_[path] = std::move(f); }
    std::shared_ptr<script::CnvFile> takePreparsed(const std::string& path) {
        auto it = preparsed_.find(path);
        if (it == preparsed_.end()) return nullptr;
        auto f = std::move(it->second);
        preparsed_.erase(it);
        return f;
    }

    // CMC_Scene_Runner pause/resume: global animation, sound and timer pause
    virtual void pauseScene(bool keepTimers);
    virtual void resumeScene(bool resumeTimers);
    bool scenePaused() const { return paused_; }

private:
    objects::Font5* defaultFont_ = nullptr;
    gfx::Surface windowSurface_;  // the back surface of a plain Engine (no runtime screen)
    audio::Mixer* mixer_ = nullptr;
    SoundManager sounds_;
    std::unique_ptr<MusicStream> music_;
    std::string musicName_;  // CMusic+0x18
    objects::Container* musicScene_ = nullptr;
    bool paused_ = false;
    std::unique_ptr<Clock> ownedClock_;
    AheadClock gameClock_;
    Clock* clock_;
    TimerList timers_;
    AnimationManager anims_;
    gfx::Canvas canvas_;
    gfx::ScreenObject screen_{canvas_};
    Resources resources_;
    Input input_;
    CollisionInspector collisions_;
    struct TypeInfo {
        int phase;
        Creator create;
    };
    std::map<std::string, TypeInfo> types_;
    std::map<std::string, std::string> moduleTypes_;
    bool moduleAnswers(objects::Container* c, const std::string& type) const;
    std::map<std::string, std::shared_ptr<script::CnvFile>> preparsed_;
    // keepDef's: which scene's objects came from which file of defs, and the files of the scene unloaded last
    std::vector<std::pair<const objects::Container*, const script::CnvFile*>> defOwners_;
    std::vector<std::shared_ptr<script::CnvFile>> defsRetired_;
    void registerCoreTypes();
};

}
