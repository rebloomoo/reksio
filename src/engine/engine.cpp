#include "engine/engine.h"
#include "engine/random.h"
#include "engine/rvecstatics.h"

#include "engine/game.h"

#include "audio/mixer.h"
#include "engine/paths.h"
#include "platform/board.h"
#include "platform/jobs.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/canvasobj.h"
#include "objects/canvasobserver.h"
#include "objects/classobj.h"
#include "objects/collections.h"
#include "objects/condition.h"
#include "objects/database.h"
#include "objects/dialog.h"
#include "objects/editbox.h"
#include "objects/internet.h"
#include "objects/joystick.h"
#include "objects/grbuffer.h"
#include "objects/filter.h"
#include "objects/misc.h"
#include "objects/pattern.h"
#include "objects/scroll.h"
#include "objects/sequence.h"
#include "objects/sound.h"
#include "objects/structure.h"
#include "objects/image.h"
#include "objects/container.h"
#include "objects/timer.h"
#include "objects/movie.h"
#include "objects/path.h"
#include "objects/queue.h"
#include "objects/variable.h"
#include "objects/vector.h"
#include "objects/vgo.h"
#include "script/xstring.h"

#include <SDL3/SDL_timer.h>

#include <cstdio>
#include <cstdlib>

namespace bloomoo::engine {

using namespace objects;

namespace {
class SdlClock : public Clock {
public:
    uint32_t now() const override { return (uint32_t)SDL_GetTicks(); }
};
}

Engine::Engine(Clock* clock)
    : ownedClock_(clock ? nullptr : std::make_unique<SdlClock>()),
      gameClock_(clock ? *clock : *ownedClock_),
      clock_(&gameClock_),
      timers_(*clock_),
      anims_(*clock_),
      input_(*clock_) {
    registerCoreTypes();
    if (game().registerPlugins) game().registerPlugins(*this);
    // CXTimer::enabled is a static of the dll's image, 1 there (rikn 0x10232a84, rikwa 0x10230a84, riwc 0x1016c4c0,
    // ric 0x1015c048); its one writer is CXTimer::enable (rikn 0x101006d0), called by the scene's PAUSE / RESUME only.
    // a game started again in this process (a tas relaunch, the launcher's) is a new process of the original: a scene
    // quit while paused must not leave the new game's timers off
    TimerList::enabled = true;
    // riu's CXRandom reads GetTickCount (random.cpp)
    randomClock(clock_);
    // the CWindow ctor's last object, CPublicTrash 0x10100800: CXTimer::add(this, 10000, +0x20). riu's CWindow ctor
    // 0x100a2fe0 makes none (no CPublicTrash in PIKLIB71)
    if (!game().noPublicTrash) timers_.add(&publicTrash, 10000, [this] { publicTrash.onTimer(); });
    input_.activateScreen = [this](bool a) { activateApp(a); };
    input_.activated = [this](bool a) { activated(a); };
}

Engine::~Engine() { randomClock(nullptr); }

void PublicTrash::add(objects::Object* o, std::weak_ptr<int> alive) { items_.push_back({o, std::move(alive)}); }

bool PublicTrash::retire(std::unique_ptr<objects::Object>& own, objects::Object* o) {
    bool found = false;
    for (auto& it : items_)
        if (it.o == o) {
            it.toDelete = true;
            found = true;
        }
    if (found && own) owned_.push_back(std::move(own));
    return found;
}

// N 0x10100930: for i < the count (read again each step): the slot's vt 4 isToDelete; set:
// CXVector::remove 0x10002b67 (the first slot holding it, the rest moved down one) and vt 0
// delete. i goes on all the same, so the slot after a removed one is skipped until the next sweep;
// a second slot of the same object now points at freed memory
void PublicTrash::onTimer() {
    for (size_t i = 0; i < items_.size(); i++) {
        Item it = items_[i];
        if (it.alive.expired()) {
            // vt 4 through a freed object: the dll's crash
            if (!objects::guardsOn()) objects::strictCrash("CPublicTrash::onTimer 0x10100930 (a freed object)");
            items_.erase(items_.begin() + (long)i);
            continue;
        }
        if (!it.toDelete) continue;
        for (size_t k = 0; k < items_.size(); k++)
            if (items_[k].o == it.o) {
                items_.erase(items_.begin() + (long)k);
                break;
            }
        for (size_t k = 0; k < owned_.size(); k++)
            if (owned_[k].get() == it.o) {
                owned_.erase(owned_.begin() + (long)k);
                break;
            }
    }
}

void Engine::onCreate() {
    timers_.addWindow(nullptr, 1, [this](const void* id) { return onWindowTimer(id); });
}

int Engine::onWindowTimer(const void*) { return 0; }

void Engine::setTimer(const void* id, uint32_t ms, std::shared_ptr<TimerUnit> unit, bool check) {
    if (unit) {
        timers_.addUnit(id, ms, std::move(unit), check);
        return;
    }
    timers_.addWindow(id, ms, [this](const void* i) { return onWindowTimer(i); });
}

void Engine::killTimer(const void* id) { timers_.remove(id); }

// the tail of CMC_Scene_Runner::pause 0x10001172: the runner flag, CWindow::pause, then the
// timers unless kept (the animation and sound pauses before it are done by the scene's PAUSE)
void Engine::pauseScene(bool keepTimers) {
    if (paused_) return;
    paused_ = true;
    // CWindow::pause writes the static again (rvecstatics.h)
    rvec::windowPauseWritten();
    // riu: no CXTimer::pause / enable (game.h timersNoPause)
    if (game().timersNoPause) return;
    if (!keepTimers) timers_.pauseAll();
    TimerList::enabled = keepTimers;
}

// the tail of CMC_Scene_Runner::resume 0x10002194: no argument means true
void Engine::resumeScene(bool resumeTimers) {
    if (!paused_) return;
    paused_ = false;
    rvec::windowPauseWritten();
    if (game().timersNoPause) return;
    if (resumeTimers) timers_.resumeAll();
    TimerList::enabled = resumeTimers;
}

// CWindow::StartMusic 0x10006ee2 (body 0x10101ca0). the +0x7c / +0x78 / +0x79 checks (music
// object, device, MusicOn) are platform state, always on here
void Engine::startMusic(const std::string& file, bool loop) {
    std::string path = resolveMusic(file);
    if (music_ && music_->isPlaying() && script::lower(path) == script::lower(musicName_)) return;
    stopMusic();
    // FUN_100e94e0: a stream that fails to open stays, not playing, and keeps the old name
    music_ = std::make_unique<MusicStream>(file.empty() ? nullptr : resources_.sound(path), *clock_, mixer_);
    static const bool trace = std::getenv("BLOOMOO_TRACE") != nullptr;
    if (trace) std::fprintf(stderr, "music %s%s\n", path.c_str(), music_->opened() ? "" : " (not opened)");
    if (!music_->opened()) return;
    musicName_ = path;
    // risp's holder FUN_100465a0: CSndStream::Volume(-1000) 0x100513b0 before Play
    if (int v = game().musicStartVolume) music_->setVolume(v);
    music_->play(loop);
}

// CUnit6::startMusic 0x10006429 (body 0x10028270)
void Engine::unitStartMusic(const std::string& name, bool force, bool start) {
    // risp's CUnit6::startMusic(void) 0x1005e760 (input_risp.cpp): no force, no shouldMusicBeStarted
    if (auto f = game().unitStartMusicFn) return f(*this, name);
    // ric's CUnit6::startMusic(char*) 0x100decb0 takes no force: the scene's shouldMusicBeStarted (vt 0xc4) must
    // say 1; an empty name or the name already started (equalsIgnoreCase with +0x98) does nothing, playing or not
    // riu's CUnit6::startMusic(void) 0x1009f250: the scene's vt 0x84 must say 1, then its vt 0x80 name; a non empty one
    // goes to +0x8c and to CWindow::StartMusic 0x100a47b0, whose own test (playing and the same name, ignoring case)
    // is the only one: no unit level compare with the last name
    if (game().unitMusicRiu) {
        if (!start || name.empty()) return;
        lastMusic = name;
        startMusic(lastMusic, true);
        return;
    }
    if (game().unitMusicNoForce) {
        if (!start || name.empty() || script::lower(name) == script::lower(lastMusic)) return;
        lastMusic = name;
        startMusic(lastMusic, true);
        return;
    }
    if (!force && !start) return;
    if (name.empty() || script::lower(name) == script::lower(lastMusic)) {
        if (musicPlaying()) return;
    }
    lastMusic = name;
    startMusic(lastMusic, true);
}

// CWindow::StopMusic 0x100067a8 -> FUN_100e95d0: the stream deleted
void Engine::stopMusic() { music_.reset(); }

void Engine::unitStopMusic() {
    if (game().unitStopMusicEmpty) return;
    stopMusic();
}

// CWindow::setMusicVolume 0x10002da1 -> FUN_100e9650: nothing without a stream. riu's 0x100a5c50 -> 0x10084160 ->
// CSndStream::setVolume 0x10090bb0 reads the stream's buffer (+0x24) and calls its SetVolume with no test: no stream
// or no buffer yet faults (S14_4_STARTRAKIETY's SETMUSICVOLUME(400) at its init, before its music has a buffer)
void Engine::setMusicVolume(int cb) {
    if (game().musicVolumeUnchecked && (!music_ || !music_->opened()) && !guardsOn())
        strictCrash(!music_ ? "CSndStream::setVolume 0x10090bb0 (no stream)" : "CSndStream::setVolume 0x10090bb0 (no buffer)");
    if (music_) music_->setVolume(cb);
}

// CWindow::setMusicPan 0x10102530 -> CMusic setPan 0x100e9680 -> CSndStream::setPan 0x100ecaa0:
// the stream (+0x14) and its buffer (+0x28) unchecked
void Engine::setMusicPan(int cb) {
    if (!music_ || !music_->opened()) {
        if (guardsOn()) return;
        strictCrash(!music_ ? "CMusic setPan 0x100e9680 (no stream)" : "CSndStream::setPan 0x100ecaa0 (no buffer)");
    }
    music_->setPan(cb);
}

// CWindow::setMusicFreq 0x10102540 -> CMusic setFreq 0x100e9690 -> CSndStream::setFreq 0x100ecac0
void Engine::setMusicFreq(int hz) {
    if (!music_ || !music_->opened()) {
        if (guardsOn()) return;
        strictCrash(!music_ ? "CMusic setFreq 0x100e9690 (no stream)" : "CSndStream::setFreq 0x100ecac0 (no buffer)");
    }
    music_->setFrequency(hz);
}

// CWindow::getMusicVolume 0x10102510 -> FUN_100e9670: CSndStream::getVolume 0x100ecae0 on the
// stream without a null check, and GetVolume on its buffer (+0x28) without one: a stream that did
// not open has none. the guard reads the stored 0
int Engine::musicVolume() const {
    if (!music_ || !music_->opened()) {
        if (guardsOn()) return music_ ? music_->volume() : 0;
        strictCrash(!music_ ? "CWindow::getMusicVolume 0x10102510 (no stream)" : "CSndStream::getVolume 0x100ecae0 (no buffer)");
    }
    return music_->volume();
}

void Engine::windowRedraw(bool force) {
    if (!force && !appActive) return;
    objects::canvasRedrawFrame(canvas_, false, {}, [&] {
        if (windowSurface_.w != canvas_.width || windowSurface_.h != canvas_.height)
            windowSurface_.resize(canvas_.width, canvas_.height);
        canvas_.render(windowSurface_);
    });
}

void Engine::activateApp(bool active) {
    // riu 0x100a45d0 / risp 0x10062a90: the flag and the mouse capture only, no screen call
    if (game().wndProcRiu) {
        appActive = active;
        input().windowActive = active;
        return;
    }
    // ric's 0x100e1600 writes +0x98 and calls the screen whatever the state was
    if (appActive != active || game().activateAppAlways) {
        appActive = active;
        input().windowActive = active;
        objects::fireCanvasEvent(canvas_, active ? objects::CanvasEvent::FocusOn : objects::CanvasEvent::FocusOff);
    }
}

void Engine::activated(bool) {
    // the exe's window procedure after OnActivateApp (ric 0x406a00, riwc 0x402380): with the window's flag 1,
    // CWindow::Invalidate(NULL) (the regions), on every WM_ACTIVATEAPP that leaves it active
    if (appActive && game().regionActivateInvalidates) canvas_.invalidate(nullptr);
}

// CWindow::isMusicPlaying 0x1000643d -> FUN_100e9600
bool Engine::musicPlaying() const { return music_ && music_->isPlaying(); }

void Engine::tickMusic() {
    if (!music_) return;
    for (int n = traceMusicLoops(music_->poll()); n > 0; n--) {
        // riu's CSndStream::loopStarted 0x10090c30: window +0x30 +0x3c, the unit container's current unit (vt 0x6c),
        // its current scene (vt 0x6c), signal (vt 0x5c) ONMUSICLOOPED, with no null test anywhere
        if (!musicScene_ && game().seqOps && objects::strictMode())
            objects::strictCrash("CSndStream::loopStarted 0x10090c30 (no current scene)");
        if (musicScene_) musicScene_->onSignal("ONMUSICLOOPED");
    }
}

// the type groups of CMC_ObjectsContainer::resolveObjects 0x10024990
int Engine::phaseOf(const std::string& t) {
    if (t == "BEHAVIOUR") return 0;
    if (t == "BOOL" || t == "DOUBLE" || t == "INTEGER" || t == "STRING") return 1;
    if (t == "CONDITION" || t == "COMPLEXCONDITION" || t == "EXPRESSION" || t == "ARRAY" ||
        t == "MULTIARRAY" || t == "STRUCT" || t == "DATABASE")
        return 2;
    if (t == "CLASS") return 3;
    if (t == "IMAGE" || t == "ANIMO" || t == "VIRTUALGRAPHICSOBJECT" || t == "FONT" || t == "SOUND" ||
        t == "VECTOR" || t == "GRBUFFER")
        return 4;
    return 5;
}

void Engine::registerType(const std::string& type, int phase, Creator c) { types_[type] = {phase, std::move(c)}; }

// the type switch of CMC_ObjectsContainer::resolve 0x10001e15 (the beh_ grouping after it is
// not ported, nothing here uses it)
bool Engine::moduleAnswers(Container* c, const std::string& type) const {
    auto m = moduleTypes_.find(type);
    if (m == moduleTypes_.end()) return true;
    Container* s = c->sceneRef() ? c->sceneRef() : c;
    return s->hasModule(m->second);
}

// riwc's resolve 0x1008ee40 / resolveObjects 0x1008fcf0 have no GRBUFFER and no INTERNET branch: such an
// element goes to resolveEx like any type the switch does not know
static bool noSuchType(const std::string& t, const std::map<std::string, std::string>& moduleTypes) {
    // ric's resolve 0x100870b0 has no MOVIE either (and CMC_RunnerFactory::getRunner 0x100926a0 no pMovieRunner)
    if (game().noMovieType && t == "MOVIE") return true;
    // riu's resolve 0x10065600 knows fewer types (game_scene_riu.cpp); every name its chain does not test goes to
    // resolveEx (vt 0x68, the DLLS modules), so a module's type (Matrix.dll's MATRIX) is asked there (moduleAnswers)
    if (game().typeKnown && !game().typeKnown(t) && !moduleTypes.count(t)) return true;
    return game().noGrBufferInternet && (t == "GRBUFFER" || t == "INTERNET");
}

std::unique_ptr<Object> Engine::create(Container* c, const script::CnvElement* e) {
    auto it = types_.find(e->type());
    if (it == types_.end() || noSuchType(e->type(), moduleTypes_)) return nullptr;
    // resolve 0x100239c0 falls back to +0x3c's vt 0xe8 resolveEx: each module resolveDLLs made
    // from that scene's DLLS is asked (vt 8); without one, null
    if (!moduleAnswers(c, e->type())) return nullptr;
    return it->second.create(c, e);
}

// the MOUSE / KEYBOARD / CANVAS_OBSERVER branches of resolveObjects 0x10004e21: an object
// found up the chain takes the element's handlers (initializeBehaviours, vtable 0x5c) and nothing
// is made. MOUSE only when the element is named MOUSE too (CXString::equals, case sensitive);
// the observer is looked up as CANVASOBSERVER
static Object* reusedSingleton(Container* c, const script::CnvElement* e) {
    const std::string& t = e->type();
    if (t == "MOUSE") {
        Object* o = c->getObject("MOUSE");
        return o && e->name == "MOUSE" ? o : nullptr;
    }
    if (t == "KEYBOARD") return c->getObject("KEYBOARD");
    if (t == "CANVAS_OBSERVER") return c->getObject("CANVASOBSERVER");
    return nullptr;
}

// CMC_ObjectsContainer::resolveObjects 0x10024990: one pass per type group over what is left
// of the element list, in element order, each object added (vtable 0xa4) as soon as it exists;
// the group a type belongs to is its registered phase. CLASS is made with the container's
// scene (+0x3c), which for a scene, episode or application is the container itself (CMC_Scene
// ctor 0x10004ce6), so c here; only a CLASS inside a class file would differ (the game has
// none). a type outside the switch goes to CMC_Scene::resolveEx 0x100060c8, which asks the
// scene's DLLS modules: a module type (registerModuleType) is made only while that scene has
// the module, anything else makes nothing (CNVLOADER, MUSIC)
void Engine::forgetScene(Container* scene) {
    if (musicScene_ == scene) musicScene_ = nullptr;
    // the debug texts' board went with the scene (platform/board.h)
    platform::clearBoard();
    // the files of the scene unloaded before this one go now; this one's wait for the next unload. a scene that
    // still owns objects after its unload keeps its files, as every scene did before
    defsRetired_.clear();
    if (scene && scene->ownedCount()) return;
    for (size_t i = 0; i < defOwners_.size();) {
        if (defOwners_[i].first != scene) {
            i++;
            continue;
        }
        const script::CnvFile* f = defOwners_[i].second;
        for (size_t j = defs.size(); j-- > 0;)
            if (defs[j].get() == f) {
                defsRetired_.push_back(std::move(defs[j]));
                defs.erase(defs.begin() + (std::ptrdiff_t)j);
                break;
            }
        defOwners_.erase(defOwners_.begin() + (std::ptrdiff_t)i);
    }
}

std::vector<Object*> Engine::createObjects(Container* c, std::shared_ptr<script::CnvFile> f) {
    keepDef(c, f);
    std::vector<Object*> out;
    for (int phase = 0; phase <= 5; phase++) {
        for (auto& e : f->elements) {
            // the CLASS pass reads TYPE without the null check the other passes have
            if (phase == 3 && e->type().empty() && !guardsOn())
                strictCrash("CMC_ObjectsContainer::resolveObjects 0x10024990 (element without TYPE)");
            // risp's MULTIIMAGE: its images, no object of its own (GameProfile::multiImage)
            if (game().multiImage && e->type() == "MULTIIMAGE") {
                if (phase == phaseOf("MULTIIMAGE")) game().multiImage(*this, c, *e, out);
                continue;
            }
            auto it = types_.find(e->type());
            if (it == types_.end() || it->second.phase != phase) continue;
            if (noSuchType(e->type(), moduleTypes_)) continue;
            // riwc's resolveObjects 0x1008fcf0 makes MOUSE, KEYBOARD and CANVAS_OBSERVER new every time
            if (Object* s = game().inputObjectsAlwaysNew ? nullptr : reusedSingleton(c, e.get())) {
                s->initHandlers(c, e.get());
                continue;
            }
            if (!moduleAnswers(c, e->type())) continue;
            auto o = it->second.create(c, e.get());
            if (!o) continue;
            o->def = e.get();
            out.push_back(c->adopt(std::move(o)));
            platform::maybeYield();
        }
        // resolveObjects 0x10004e21: after the classes every behaviour of the container
        // looks up its CONDITION object
        if (phase == 3)
            for (Object* b : c->objectsOfType(TBehaviour))
                if (auto* beh = dynamic_cast<Behaviour*>(b)) beh->resolveCondition();
    }
    return out;
}

// ONINIT for what createObjects made, in creation order (the scene and class loaders' loop)
void Engine::initObjects(const std::vector<Object*>& objs) {
    for (Object* o : objs) o->init();
}

void Engine::registerCoreTypes() {
    registerType("BEHAVIOUR", 0, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        auto b = std::make_unique<Behaviour>(c, e->name, e->get("CODE"), e->get("CONDITION"));
        b->initHandlers(c, e);
        return b;
    });
    auto var = [](VType t) {
        return [t](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
            auto v = makeVariable(c, e->name, t, e);
            v->initHandlers(c, e);
            return v;
        };
    };
    registerType("INTEGER", 1, var(VType::Int));
    registerType("STRING", 1, var(VType::Str));
    registerType("BOOL", 1, var(VType::Bool));
    registerType("DOUBLE", 1, var(VType::Dbl));
    registerType("ANIMO", 4, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Animo>(c, e);
    });
    registerType("IMAGE", 4, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Image>(c, e);
    });
    registerType("CANVAS_OBSERVER", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        auto o = std::make_unique<CanvasObserver>(c, e->name);
        o->initHandlers(c, e);
        return o;
    });
    registerType("BUTTON", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Button>(c, e);
    });
    registerType("MOUSE", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Mouse>(c, e);
    });
    registerType("KEYBOARD", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Keyboard>(c, e);
    });
    registerType("STRUCT", 2, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        auto s = std::make_unique<Structure>(c, e->name, e->get("FIELDS"));
        // the CMC_Variable part of the ctor (N 0x10099fb0): +0x4c TOINI, +0x4d TOINI or NETNOTIFY
        s->toIni = e->getBool("TOINI");
        s->netNotify = s->toIni || e->getBool("NETNOTIFY");
        s->initHandlers(c, e);
        return s;
    });
    registerType("DATABASE", 2, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Database>(c, e);
    });
    registerType("CLASS", 3, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<ClassObj>(c, e);
    });
    registerType("SOUND", 4, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Sound>(c, e);
    });
    registerType("SEQUENCE", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Sequence>(c, e);
    });
    registerType("ARRAY", 2, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Array>(c, e);
    });
    registerType("MULTIARRAY", 2, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<MultiArray>(c, e);
    });
    registerType("GROUP", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Group>(c, e);
    });
    registerType("FONT", 4, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Font>(c, e);
    });
    registerType("TEXT", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Text>(c, e);
    });
    // CMC_ObjectsContainer::resolveObjects creates it in the TEXT branch (0x10024066)
    registerType("EDITBOX", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<EditBox>(c, e);
    });
    registerType("STATICFILTER", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<StaticFilter>(c, e);
    });
    // FILTER: CMC_Filter N 0x1005d220 / W 0x1005d6a0 (resolve's other types). unreachable in
    // RiKN/RiKwA: no TYPE=FILTER element in either game
    registerType("FILTER", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Filter>(c, e);
    });
    // CMC_ObjectsContainer::resolve 0x10001e15 / resolveObjects 0x10004e21; SYSTEM is made by
    // CMC_Application::initialize, NETPEER / NETSERVER / NETCLIENT only by saved scenes
    registerType("CONDITION", 2, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Condition>(c, e);
    });
    registerType("COMPLEXCONDITION", 2, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<ComplexCondition>(c, e);
    });
    // EXPRESSION: CMC_Expression(container, element) N 0x1005a100 / W 0x1005a580 (resolve
    // 0x100239c0). unreachable in RiKN/RiKwA: no TYPE=EXPRESSION element in either game
    registerType("EXPRESSION", 2, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<ExpressionObject>(c, e);
    });
    registerType("JOYSTICK", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Joystick>(c, e);
    });
    registerType("DIALOG", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Dialog>(c, e);
    });
    registerType("INTERNET", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Internet>(c, e);
    });
    // CMC_ObjectsContainer::resolve 0x100239c0: CANVAS, PATTERN, SCROLL with the rest;
    // resolveObjects 0x10004e21 makes VIRTUALGRAPHICSOBJECT and GRBUFFER with the graphics
    registerType("CANVAS", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<CanvasObject>(c, e);
    });
    registerType("PATTERN", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<PatternObject>(c, e);
    });
    registerType("SCROLL", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<ScrollObject>(c, e);
    });
    registerType("VIRTUALGRAPHICSOBJECT", 4, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<VirtualGfx>(c, e);
    });
    // VECTOR: CMC_Vector(container, element) N 0x1009f440 / W 0x1009fc00 (resolve 0x100239c0, the
    // graphics phase of resolveObjects). unreachable in RiKN/RiKwA: no TYPE=VECTOR element
    registerType("VECTOR", 4, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Vector>(c, e);
    });
    // PATH: CMC_Path(container, element) N 0x1007bd00 / W 0x1007c190 (resolve 0x100239c0, with the
    // rest). unreachable in RiKN/RiKwA: no TYPE=PATH element
    registerType("PATH", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Path>(c, e);
    });
    // FIFO / LIFO: CMC_Fifo N 0x1007cd00 / W 0x1007d190, CMC_Lifo N 0x1007ce80 / W 0x1007d310
    // (resolve 0x100239c0). unreachable in RiKN/RiKwA: no TYPE=FIFO or TYPE=LIFO element
    registerType("FIFO", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Queue>(c, e, false);
    });
    registerType("LIFO", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Queue>(c, e, true);
    });
    // MOVIE: CMC_Movie N 0x1006eb00 / W 0x1006ef90 (resolve 0x100239c0). unreachable in RiKN/RiKwA:
    // no TYPE=MOVIE element
    registerType("MOVIE", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Movie>(c, e);
    });
    registerType("GRBUFFER", 4, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<GrBuffer>(c, e);
    });
    registerType("TIMER", 5, [this](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        auto t = std::make_unique<Timer>(c, e->name, *this, e);
        return t;
    });
}

}
