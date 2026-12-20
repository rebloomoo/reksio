#include "engine/scene.h"
#include "engine/rvecstatics.h"

#include "engine/adpcmglue.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/perf.h"
#include "engine/printer.h"
#include "objects/animo.h"
#include "objects/archive.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/internet.h"
#include "objects/misc.h"
#include "objects/canvasobj.h"
#include "objects/canvasobserver.h"
#include "objects/condition.h"
#include "objects/dialog.h"
#include "objects/editbox.h"
#include "objects/filter.h"
#include "objects/image.h"
#include "objects/net.h"
#include "objects/path.h"
#include "objects/pattern.h"
#include "objects/queue.h"
#include "objects/scroll.h"
#include "objects/sound.h"
#include "objects/collections.h"
#include "objects/rand.h"
#include "objects/system.h"
#include "objects/sequence.h"
#include "objects/timer.h"
#include "objects/variable.h"
#include "objects/vector.h"
#include "objects/vgo.h"
#include "platform/jobs.h"
#include "platform/locale.h"
#include "platform/vfs.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace bloomoo::engine {

using namespace objects;
using script::Ctx;

SceneBase::SceneBase(Engine& eng, std::string name, int type, const script::CnvElement* e)
    : Container(nullptr, std::move(name), type), eng_(eng) {
    def = e;
    setEngine(&eng);
    // 0x100813e4: +0x3c = this, then addObject(this): every scene, episode and the application is
    // in its own table and +0x4c vector until its first unload empties them. riu's CMC_Scene ctor 0x100630a0 makes
    // no table: the scene goes into the one its initialize makes (scene_riu.cpp)
    if (!game().sceneTablesAtInit) addObject(this, false);
    if (!e) return;
    dlls = e->get("DLLS");
    path = e->get("PATH");
    background = e->get("BACKGROUND");
    music = e->get("MUSIC");
    daemon = e->getBool("DEAMON");
    startWith = e->get("STARTWITH");
    if (auto f = game().sceneCtor) f(*this, *e);
}

// the C++ object only: what the dll does on delete is dllDelete; a scene no list holds is never
// deleted in the dll. the table is dropped without done, as ~CMC_ObjectsContainer 0x10022f80 does
SceneBase::~SceneBase() { dropEntries(); }

// ~CMC_Scene 0x10084310: CMC_Scene::unload(null), then the vectors, doneDLLs, the collision
// inspector's monitored objects of +0x108 and the strings
void SceneBase::dllDelete() {
    if (dllDeleted) {
        if (strictMode()) strictCrash("~CMC_Scene 0x10084310 (deleted twice)");
        return;
    }
    dllDeleted = true;
    SceneBase::unload(nullptr);
}

// ~CMC_Episode 0x10059210: CMC_Episode::unload(null), the container's unload, each scene of +0xf8
// deleted, then ~CMC_Scene
void Episode::dllDelete() {
    if (dllDeleted) {
        if (strictMode()) strictCrash("~CMC_Episode 0x10059210 (deleted twice)");
        return;
    }
    dllDeleted = true;
    Episode::unload(nullptr);
    unloadObjects();
    for (SceneBase* s : subs) s->dllDelete();
    SceneBase::unload(nullptr);
}

bool SceneBase::hasModule(const std::string& m) const {
    if (!modulesLoaded) return false;
    for (auto& n : script::tokenize(dlls, ","))
        if (script::equalsIgnoreCase(n, m)) return true;
    return false;
}

// CMC_Scene::getBehavioursList 0x10005ae7
std::vector<std::string> SceneBase::signalNames() const {
    // ric 0x10093c90: its own six
    if (auto* own = game().sceneSignals) return *own;
    std::vector<std::string> v = {"ONINIT", "ONDONE", "ONSIGNAL", "ONDOMODAL", "ONRESTART", "ONMUSICLOOPED", "ONACTIVATE",
                                  "ONDEACTIVATE"};
    // riwc 0x1009be10: a ninth, ONUPGRADED
    if (game().sceneOnUpgraded) v.push_back("ONUPGRADED");
    return v;
}

std::string SceneBase::dataDir() const { return containerDir(path); }

SceneBase* SceneBase::find(const std::string& name) const {
    // risp's CMC_Scene::find 0x1003aac0: getName equalsIgnoreCase the name, the first of +0x154
    const bool loose = game().sceneSignalsUnflagged;
    for (SceneBase* s : subs)
        if (loose ? script::equalsIgnoreCase(s->name(), name) : s->name() == name) return s;
    return nullptr;
}

SceneBase* SceneBase::getScene(const std::string& name) {
    if (this->name() == name) return this;
    for (SceneBase* s : subs)
        if (SceneBase* r = s->getScene(name)) return r;
    return nullptr;
}

// not in the dll: the debug start scene (--scene)
SceneBase* SceneBase::findLoose(const std::string& name) const {
    if (SceneBase* s = find(name)) return s;
    for (SceneBase* s : subs)
        if (script::equalsIgnoreCase(s->name(), name)) return s;
    return nullptr;
}

void SceneBase::gotoScene(const std::string& name) { pending = findLoose(name); }

// getMCApplication: CMC_Scene 0x100056d7 the parent's parent (+0x58, +0x58), CMC_Episode
// 0x10006870 the parent, CMC_Application 0x1000439a itself
Application* SceneBase::application() {
    SceneBase* a = nullptr;
    if (type() == TApplication) a = this;
    else if (type() == TEpisode) a = parentScene();
    else if (SceneBase* p = parentScene()) a = p->parentScene();
    return a && a->type() == TApplication ? static_cast<Application*>(a) : nullptr;
}

std::string SceneBase::cnvPath() const { return dataDir() + "/" + script::lower(name()) + ".cnv"; }

std::string SceneBase::musicFilename() const {
    if (!music.empty()) return music;
    if (SceneBase* p = parentScene()) return p->musicFilename();
    return "";
}

// CMC_Scene::loadCnv 0x10002c93, the text branch (isBinary +0x131 is set only by the binary ctor
// 0x10003d0f): NAME.cnv when it exists, CUnit6::resolveObjects 0x10007ab8 (returns the elements
// as they are), resolveObjects, initializeBehaviours(this, element of the name or null)
bool SceneBase::loadCnv() {
    // CMC_Scene::loadCnv 0x10081720 on a binary scene (+0x131): its NAME.bin (only a binary
    // application makes binary scenes, and neither game has the file)
    if (binary) return loadCnvBinary();
    return loadCnvFile(cnvPath());
}

bool SceneBase::loadCnvFile(const std::string& file, bool ownHandlers) {
    std::shared_ptr<script::CnvFile> f = eng_.takePreparsed(file);
    if (!f) {
        auto data = platform::vfs().read(file);
        if (!data) {
            // CFile::fileExists said no: W's isNet retry (paths_net.cpp) when gameProductPath is set
            cfileExists(file, "");
            return false;
        }
        PerfScope ps(PerfCnv);
        f = std::make_shared<script::CnvFile>(script::parseCnv(*data));
        platform::maybeYield();
    }
    keyUse = keyUseOf(*f);
    {
        PerfScope ps(PerfCreate);
        created = eng_.createObjects(this, f);
    }
    // initializeBehaviours(this, CMElements::get(name)): the scene's own definition adds its
    // handlers; without one the existing handlers are looked up again
    if (ownHandlers) initHandlers(this, f->find(name()));
    loaded = true;
    return true;
}

// CMC_Scene::onInit 0x100057d6: with a non empty name table, init (vtable +0x28) of every object
// on a copy of the +0x4c list (objects added before the cnv and sub scenes too)
void SceneBase::onInit() {
    PerfScope ps(PerfInit);
    if (tableSize() <= 0) return;
    auto list = objects();
    eng_.initObjects(list);
}

// getObject("__INIT__")->run(scene, null, true) (vtable +0xa0)
void SceneBase::runInitBehaviour() {
    PerfScope ps(PerfInitBeh);
    if (auto* b = dynamic_cast<Behaviour*>(getObject("__INIT__"))) b->run(this, nullptr, true);
}

// CUnit6::setBackground 0x100032ce: the scene BACKGROUND image, or a blank one
// CUnit6 0x100284b0 (thunk 0x100032ce): getBackgroundFileName; a name goes through
// CRefreshScreen::SetBackground(CXString) 0x1000299b (the loaded image copied into its own surface
// by CBackgroundManager::SetBackground 0x1000523b, a failed load keeps the old background), an
// empty one through SetBackground(CColor* null) 0x1000646f -> 0x10004291, the screen filled
// with CColor(7, 7, 7) = 565 0x0020 (GetInBPP 0x10005add)
void SceneBase::applyBackground() {
    // CUnit6::setBackground 0x100032ce: an empty name -> CRefreshScreen::SetBackground(CColor*
    // null) 0x1000646f -> CBackgroundManager::SetBackground 0x10004291: a screen sized surface
    // filled with CColor(7,7,7) (Canvas::blankBackground)
    gfx::Canvas& cv = eng_.canvas();
    if (background.empty()) {
        cv.blankBackground();
        return;
    }
    // SetBackground(CXString) 0x1000299b: CImageFile::Load, and only a loaded image replaces the
    // background (CBackgroundManager::SetBackground(CGraphicsObject*) 0x1000523b); a failed load
    // leaves what was there
    // (a save state's mark: every setter clears it, so a load that failed keeps the one of what stays)
    const std::string path = resolveFile(background, dataDir()), was = cv.bkgFile;
    cv.bkgFile = "?";
    objects::setBackgroundFile(cv, this, background, path);
    cv.bkgFile = cv.bkgFile.empty() ? path : was;
}

// CMC_Scene::onSignal 0x10001c71
bool SceneBase::onSignal(const std::string& signal) {
    if (Object::onSignal(signal)) return true;
    // risp's scene vtable has CMC_Object::onSignal 0x10037280 at 0x38: no "__NAME__" behaviour
    if (game().sceneSignalsUnflagged) return false;
    Object* o = getObject("__" + signal + "__");
    if (!o) return false;
    // vtable +0xa0 (scene, null, false); for a behaviour that is run. any other type gets its
    // own vt 0xa0 with those arguments (N 0x10084010), not ported: strict stops
    if (auto* b = dynamic_cast<Behaviour*>(o)) b->run(this, nullptr, false);
    else if (strictMode()) strictCrash("CMC_Scene::onSignal 0x10084010 (vt 0xa0 of a non behaviour)");
    return true;
}

// CMC_Scene::initialize 0x10005407: loadCnv (+0xec), the unit's background and CUnit6::initialize,
// onInit (+0x12c), __INIT__, ONINIT when its flag is set, then +0x130 from the previous music
void SceneBase::noteInitStart() {
    if (forcedTemps >= 0) script::setTempIds(forcedTemps);
    forcedTemps = -1;
    tempsAtInit = script::tempIds();
}

bool SceneBase::initialize(SceneBase* prev) {
    noteInitStart();
    if (auto f = game().sceneInit) return f(*this, prev);
    if (objects::dllTraceOn()) objects::dllTrace("scene", name());
    // 0x100824b2: the wait cursor for the whole load, back to the main one at 0x100827e8
    eng_.input().beginWaitCursor();
    // 0x100824d8: chDir(a copy of rootPath), then DATA_FOLDER + PATH; that failing, chDir(getCDPath()) and again
    // (ric: getEXEPath). random_vector's writes over them (rvecstatics.h): a crash stops here; an empty rootPath leaves
    // the folder as it was, the cd path then puts it right; both empty would keep the previous scene's folder, which
    // the port's scene folders do not model (docs: open)
    // riu's 0x10064710 makes no such copy (noSceneRootCopy)
    if (!game().randomVectorSlots.noSceneRootCopy &&
        rvec::cxCopy(game().randomVectorSlots.localPath, "CMC_Scene::initialize (the copy of rootPath random_vector "
                                                         "wrote)") == rvec::Cx::Empty)
        (void)rvec::cxCopy(game().randomVectorSlots.cdPath, "CMC_Scene::initialize (getCDPath's copy random_vector wrote)");
    eng_.onSceneInitializing(this);
    if (std::getenv("BLOOMOO_TRACE")) std::fprintf(stderr, "scene %s\n", name().c_str());
    // 0x100824f0: a DLLS value loads its modules (resolveDLLs, vt 0xb4) before the cnv
    if (!dlls.empty()) {
        // riu's CMC_Scene::resolveDLLs 0x100675a0 copies CWindow::getEXEPath first (rvecstatics.h)
        (void)rvec::cxCopy(game().randomVectorSlots.dllsPath,
                           "CMC_Scene::resolveDLLs (the copy of CWindow::exePath random_vector wrote)");
        modulesLoaded = true;
    }
    if (!dlls.empty() && game().loadModules) game().loadModules(*this);
    loadCnv();
    if (auto f = game().sceneAfterCnv) f(*this);
    // CUnit6::initialize 0x100011cc: the CRandomPlayable, then setBackground (vtable 0x60)
    objects::startRandomPlayable(eng_);
    applyBackground();
    // +0x80 (set first in the dll, nothing reads it in between) and the listeners
    eng_.input().unitInitialize();
    // risp's CUnit6::initialize 0x1005d360 parts (input_risp.cpp)
    if (auto f = game().unitSceneInit) f(eng_, *this, prev);
    // 0x100826de..0x100826fd: the parent's setScene (vtable +0x34) with this scene, then the
    // parent's parent's when there is one, before onInit
    if (auto* p = dynamic_cast<SceneBase*>(parent())) {
        p->scene3c = this;
        if (auto* g = dynamic_cast<SceneBase*>(p->parent())) g->scene3c = this;
    }
    onInit();
    runInitBehaviour();
    if (signalFlag("ONINIT")) onSignal("ONINIT");
    musicToStart = true;
    initialUpdate = true;
    if (prev && prev->musicFilename() == musicFilename()) musicToStart = false;
    eng_.input().endWaitCursor();
    // 0x100827ed: the start of the stay, in seconds
    if (!game().noSceneStats) statsStart = eng_.clock().now() / 1000;
    // loopStarted signals whatever scene is current when the stream wraps
    eng_.setMusicScene(this);
    eng_.onSceneInitialized(this);
    return true;
}

// CMC_Scene::unload 0x100829b0: onSubSceneDone first; flushBehList drops the signal flags before
// CMC_ObjectsContainer::unload, so the scene's own ONDONE never fires
void SceneBase::unload(SceneBase* next) {
    if (auto f = game().sceneUnload) return f(*this, next);
    PerfScope ps(PerfUnload);
    eng_.onSceneUnloading(this);
    // risp's CUnit6::done 0x1005d5c0 parts (input_risp.cpp)
    if (auto f = game().unitSceneDone) f(eng_, *this, next);
    // onSubSceneDone 0x100262e0 on the parent (+0x58): every object of its name table drops the
    // handlers this scene attached (CMC_Object::onSceneDone 0x10002527), then the parent's parent.
    // the episode's table holds itself, its scenes and the application; the application's holds
    // itself and the scenes; its +0x58 is 0
    for (Container* c = game().noSubSceneDone ? nullptr : parent_; c; c = c->parent()) {
        auto els = c->elements();
        for (Object* o : els) o->onSceneDone(this);
    }
    // saveStats (vt 0xc0), then CMC_Mouse::reset(true) 0x1006d0a0: the clip statics cleared,
    // ClipCursor(NULL)
    if (!game().noSceneStats) saveStats();
    eng_.input().mouseReset(true);
    clearSignalFlags();
    unloadObjects();
    // doneDLLs (vt 0xb8): the modules deleted
    modulesLoaded = false;
    // CUnit6::done 0x10003a8a: canvas flushed, background dropped, the CRandomPlayable deleted
    eng_.canvas().clearBackground();
    objects::stopRandomPlayable(eng_);
    // +0x34, +0x80, +0x58 cleared, the key and mouse listeners removed
    eng_.input().unitDone();
    // flush 0x100038f5 of the unit's resources manager (+0x84) at the end of CUnit6::done 0x10028000
    objects::flushUnitResources(eng_);
    eng_.forgetScene(this);
    created.clear();
    loaded = false;
    if (!next || next->musicFilename() != musicFilename()) stopMusic();
}

// CMC_Scene::saveStats 0x10084150: the application's CConfig (window +0x18, +0x20, the ini of
// TOINI) GetInt "Time" and "Played" under the scene's name; with +0x134 above 0 the seconds since
// then are added to Time and Played counts one more; both are PutInt (CXString = _itoa, then
// WritePrivateProfileString), Time first; +0x134 = 0
void SceneBase::saveStats() {
    int time = iniGetInt(name(), "Time");
    int played = iniGetInt(name(), "Played");
    int since = (int)statsStart;
    if (since > 0) time = (int)((uint32_t)time + (eng_.clock().now() / 1000 - statsStart));
    iniPut(name(), "Time", std::to_string(time));
    iniPut(name(), "Played", std::to_string(played + (since > 0 ? 1 : 0)));
    statsStart = 0;
}

// CMC_Scene::restart 0x10082b60: +0xf8's element 0 becomes pending without a size check (an
// empty vector reads past it), then ONRESTART
void SceneBase::restart() {
    // risp's CMC_Scene::restart 0x100392c0: +0x168 = CXVector::at(0) 0x10064380 (null for an empty vector), then
    // onSignal("onRestart") with no flag
    if (game().sceneSignalsUnflagged) {
        pending = subs.empty() ? nullptr : subs[0];
        onSignal("ONRESTART");
        return;
    }
    if (!subs.empty()) pending = subs[0];
    else if (strictMode()) strictCrash("CMC_Scene::restart 0x10082b60 (no sub scene)");
    if (signalFlag("ONRESTART")) onSignal("ONRESTART");
}

void SceneBase::startMusic(const std::string* name, bool force) {
    if (name && *name != musicFilename()) {
        music = *name;
        musicToStart = true;
    }
    std::string n = name ? *name : musicFilename();
    Application* app = application();
    if (app && !app->musicOn) {
        // CUnit6::startMusic still takes the name, CWindow::StartMusic 0x10101ca0 returns at +0x79
        if (!force && !musicToStart) return;
        if ((n.empty() || script::lower(n) == script::lower(eng_.lastMusic)) && eng_.musicPlaying()) return;
        eng_.lastMusic = n;
        return;
    }
    eng_.unitStartMusic(n, force, musicToStart);
}

void SceneBase::stopMusic() {
    eng_.unitStopMusic();
    musicToStart = true;
}

// CMC_Scene::_goto(next, prev) 0x10007031, rikwa's 0x100070fe: unload(next) (+0xf8, 0x10007400), current,
// next->initialize(prev) (+0xd0, 0x100054ca), history add. the old scene is unloaded before the new one starts
void SceneBase::switchTo(SceneBase* next) {
    SceneBase* old = current;
    // risp's 0x1003ac00 hands unload the current scene, not the next one
    unload(game().gotoUnloadsCurrent ? current : next);
    current = next;
    next->initialize(old);
    if (auto f = game().afterGoto) f(*this);
    history.push_back(next);
}

// CMC_Scene::domodal 0x1000579a (body 0x10082910): +0x100 (pending) cleared after _goto returns
// (0x10082937), so a GOTO made during the switch (the new scene's or its objects' ONINIT, the old
// ones' ONDONE) is dropped and the new scene stays (W 0x10082da0, riwc 0x1009d5e0, ric 0x10095350,
// riu 0x10064d50, risp 0x10039120 the same)
bool SceneBase::domodal() {
    if (pending) {
        switchTo(pending);
        pending = nullptr;
    }
    if (current) current->domodal();
    // risp's CMC_Scene::domodal 0x10039120 ends with onSignal("onDoModal") on itself (no +0x50 list)
    if (game().sceneSignalsUnflagged) {
        onSignal("ONDOMODAL");
        return true;
    }
    // riwc's CMC_Scene::domodal 0x1009d5e0 ends with the current scene's domodal (a tail jump): no +0x50 list
    if (game().noGrBufferInternet) return true;
    // CMC_Scene::domodal 0x1000579a: then vtable 0xa0 of each object on the +0x50 list,
    // which resolve fills with the INTERNET objects (flushDownloadFinished)
    std::vector<std::string> nets;
    for (Object* o : objectsOfType(TInternet)) nets.push_back(o->name());
    for (auto& n : nets)
        if (auto* i = dynamic_cast<Internet*>(getLocal(n))) i->flushDownloadFinished();
    return true;
}

namespace {

bool missingArg(const script::Args& a, size_t n, const char* fn) {
    if (a.size() >= n) return false;
    if (strictMode()) strictCrash(fn);
    return true;
}

// CMC_Scene_Runner::run 0x100847f0 / CMC_Application_Runner::run 0x10038430: (object, method,
// args...) with the object from `cont`. a behaviour asked for RUN / RUNC runs with the rest as
// string params (none: null), RUNC with its condition, and gives null; anything else goes through
// the object's runner by name with `cont` as container and the raw rest. the behaviour runs for
// `source`: the scene runner passes the scene as object and container; the application runner
// (body 0x10038430) looks up in its container argument but runs the behaviour (vtable +0xa0 at
// 0x10038774) for its object argument, the application ([esp+0x7c] read at 0x10038756)
Value runMethod(Ctx& ctx, Container* cont, Object* source, script::Args& a, bool ignoreCase,
                const char* fn) {
    // the name (getParameterString 0) and, once the object is found, the method (getParameterString 1) are read
    // here; the rest goes on as it is (lazy "[...]" ones are calculated by whoever reads them)
    if (missingArg(a, 1, fn) || !cont) return {};
    Object* o = cont->getObject(a[0].toStr());
    if (!o) return {};
    if (missingArg(a, 2, fn)) return {};
    std::string m = a[1].toStr();
    auto is = [&](const char* s) { return ignoreCase ? script::equalsIgnoreCase(m, s) : m == s; };
    if (auto* b = dynamic_cast<Behaviour*>(o); b && (is("RUN") || is("RUNC"))) {
        // getParameterString of each one past the method, in order (0x10084a3d)
        std::vector<std::string> params;
        for (size_t i = 2; i < a.size(); i++) params.push_back(a[i].toStr());
        b->run(source, a.size() > 2 ? &params : nullptr, !is("RUN"));
        return {};
    }
    // the RUN wrapper N 0x100847f0 (W 0x10084c80, the same listing): CMC_RunnerFactory::getRunner
    // 0x10003607 by type, and when that is null (0x100848a3) the object's vt 0x64 getRunner; the
    // runner's vt 0x48 is called through null when both are. unreachable in RiKN/RiKwA: no RUN
    // reaches an object of a type without a factory runner (NETPEER, a plain CMC_Object)
    if (!objects::factoryRunner(o->type()) && !o->ownRunner()) {
        if (objects::strictMode()) objects::strictCrash("CMC_Scene_Runner RUN 0x100847f0 (no runner)");
        return {};
    }
    // a new vector of the slots past the method as they are (vt 0x2c add, 0x10084a07)
    script::Args rest(std::vector<Value>(a.slots().begin() + 2, a.slots().end()));
    Ctx c2 = ctx;
    c2.cont = cont;
    if (objects::dllTraceOn()) objects::dllTrace("run", o->name() + "^" + m);
    return objects::runMethod(*o, c2, m, rest);
}

// CMC_Object::getTypeId 0x100020ae, operator== on each name
int typeIdOf(const std::string& n) {
    static const std::pair<const char*, int> ids[] = {
        {"INTEGER", 1}, {"STRING", 2}, {"BOOL", 3}, {"DOUBLE", 4}, {"VARIABLE", 5}, {"CONDITION", 10},
        {"COMPLEXCONDITION", 11}, {"EXPRESSION", 12}, {"BEHAVIOUR", 13}, {"MOUSE", 100}, {"KEYBOARD", 101},
        {"RANDOM", 102}, {"CANVASOBSERVER", 103}, {"APPLICATION", 1000}, {"EPISODE", 1001}, {"SCENE", 1002},
        {"ANIMO", 2000}, {"BUTTON", 2001}, {"FONT", 2002}, {"SEQUENCE", 2004}, {"SOUND", 2005}, {"TEXT", 2006},
        {"TIMER", 2007}, {"IMAGE", 2008}, {"EDITBOX", 2009}, {"NETPEER", 2010}, {"NETSERVER", 2011},
        {"NETCLIENT", 2012}, {"DIALOG", 2013}, {"FILTER", 2014}, {"STATICFILTER", 2015}, {"VECTOR", 2016},
        {"PATH", 2017}, {"FIFO", 2018}, {"LIFO", 2019}, {"CANVAS", 2020}, {"PATTERN", 2021}, {"SCROLL", 2022},
        {"GROUP", 3000}, {"ARRAY", 3001}, {"STRUCTURE", 3002}, {"DATABASE", 3003}, {"CLASS", 3004},
        {"VIRTUAL_GRAPHICSOBJECT", 3005}, {"MULTIARRAY", 3006}, {"KOLOROWANKA", 10002}, {"MATRIX", 10003},
        {"SWF", 10060},
    };
    for (auto& [s, id] : ids)
        if (n == s) return id;
    return -1;
}

}

// CMC_Scene_Runner::run 0x100010f0: cases 1..0x21, the rest go to CMC_Runner with the scene
// itself as container
Value SceneBase::call(Ctx& ctx, const std::string& m, script::Args& a) {
    if (m == "STARTMUSIC") {
        // startMusic 0x10084520
        if (a.empty()) startMusic(nullptr, true);
        else {
            std::string n = a[0].toStr();
            startMusic(&n, true);
        }
        return {};
    }
    if (m == "STOPMUSIC") {
        // case 2: vcall +0xdc stopMusic
        stopMusic();
        return {};
    }
    // getDraggedName 0x100025a4: CMC_Scene::getDraggedName 0x1000591b, +0x110 (set by the unit's drag)
    if (m == "GETDRAGGEDNAME") return Value::ofStr(eng_.input().unit().draggedName);
    if (m == "GETPLAYINGSEQ") {
        // getPlayingSeq 0x10003e9f -> CMC_Scene::getPlayingSeq 0x100831f0: the names of this scene's
        // playing sequences added to the array (not cleared first)
        if (missingArg(a, 1, "CMC_Scene_Runner::getPlayingSeq 0x10084670")) return {};
        auto* arr = dynamic_cast<Array*>(getObject(a[0].toStr()));
        // risp's CMC_Scene::getPlayingSeq 0x1003ae60: the table's getElements (slot order); a SEQUENCE (0x7d4) whose
        // getSequence (+0x4c) answers isPlaying (vt 0x4c, CPlayable 0x10002210, 0x1003aebd) gets a CMC_String of its
        // name added (vt 0x40). no getLastPlayedEvent here: the event (+0x90) stays as it is
        auto els = game().graphicsAnimoImageOnly ? riu_.slotOrder() : elements();
        for (Object* o : els) {
            auto* sq = o->type() == TSequence ? dynamic_cast<Sequence*>(o) : nullptr;
            if (!sq || !sq->root() || !sq->root()->isPlaying()) continue;
            if (!arr) {
                if (strictMode()) strictCrash("CMC_Scene::getPlayingSeq 0x100831f0 (no array)");
                return {};
            }
            arr->items.push_back(Value::ofStr(o->name()));
        }
        return {};
    }
    if (m == "RUN") return runMethod(ctx, this, this, a, false, "CMC_Scene_Runner::run 0x100847f0");
    if (m == "RUNCLONES") {
        // runClones 0x1000213f: (name, from, to, behaviour, params...); clones 1..getClonesNo, a
        // from / to above 0 replaces either end; $1 is NAME_i, then the params. a behaviour name
        // that finds nothing is code for a "temp" behaviour, deleted after
        if (missingArg(a, 1, "CMC_Scene_Runner::runClones 0x10084d70")) return {};
        // getParameterString 0 once (the base name kept), the clone count, getParameterInteger 1, 2,
        // getParameterString 3, then per clone the params from 4 on (rikn 0x10084da5..0x10084fb9, riwc 0x1009fa07..,
        // ric 0x10097427.., riu 0x10068638..)
        const std::string base = a[0].toStr();
        Object* o = getObject(base);
        if (!o) return {};
        if (missingArg(a, 4, "CMC_Scene_Runner::runClones 0x10084d70")) return {};
        int start = 1, end = o->cloneCount;
        int from = a[1].toInt(), to = a[2].toInt();
        std::string bname = a[3].toStr();
        Object* bo = getObject(bname);
        std::unique_ptr<Behaviour> temp;
        if (!bo && !game().runClonesNoTemp) {
            temp = std::make_unique<Behaviour>(this, "temp", bname);
            bo = temp.get();
        }
        if (from > 0) start = from;
        if (to > 0) end = to;
        // riu's runClones 0x10068610: getObject's behaviour, its vt 0x60 (scene, params, 0) called through null on
        // the first clone when none was found
        if (!bo && start <= end) {
            if (strictMode()) strictCrash("CMC_Scene_Runner::runClones 0x10068610 (no behaviour)");
            return {};
        }
        for (int i = start; i <= end; i++) {
            std::vector<std::string> params{base + "_" + std::to_string(i)};
            for (size_t k = 4; k < a.size(); k++) params.push_back(a[k].toStr());
            // vtable +0xa0 (scene, params, false); on a non behaviour an unrelated slot
            if (auto* b = dynamic_cast<Behaviour*>(bo)) b->run(this, &params, false);
        }
        return {};
    }
    if (m == "CREATEOBJECT") {
        // createObject 0x1000272a -> CMC_Scene::createObject 0x1000727f (type, name): "BUTTON" a
        // bare button; "VGO" a CVirtualGraphicsObject made visible (vtable 0x7c), put on the canvas
        // at priority 0, wrapped by CMC_VirtualGraphicsObject 0x10005191 with the scene's +0x3c
        // (the scene itself, ctor 0x10004ce6) as its container, named, initializeBehaviours(+0x3c, null), then
        // addObject (+0xa4) to the scene; anything else nothing
        if (missingArg(a, 2, "CMC_Scene_Runner::createObject 0x10085200")) return {};
        std::string type = a[0].toStr(), name = a[1].toStr();
        if (type == "BUTTON") {
            // N 0x10083495 (W 0x100838d0, the same listing): new CButton(window, CXRect(0, 0, 0, 0),
            // 0, null) (0x10003bf7 -> 0x100a2d60, the fields CButton(window, id) 0x100a2f50 also
            // sets), vt 0x38 addNotifier(the default unit + 0x10), vt 0x30 Enable(1), its hotspot's
            // +0x34 the default unit; then CMC_Button(scene, the CButton, name) 0x100062e4 -> N
            // 0x10046740: type 0x7d1, the nine strings empty, the CButton kept, +0x48 added to its
            // notifiers (vt 0x38), no element read; the hotspot's +0x3c = it (written without a
            // check). then initializeBehaviours (vt 0x5c) and addObject, as for VGO
            auto b = std::make_unique<Button>(this, nullptr);
            b->enable(true);
            b->setName(name);
            // riu's CMC_Scene::createObject 0x10067390: CButton(window, window +0x68, 0, null, 0), its vt 0x30 and
            // 0x28, CMC_Button(scene, button, name), addObject; no initializeBehaviours, and BUTTON is the only type
            if (!game().createObjectButtonOnly) b->initHandlers(this, nullptr);
            adopt(std::move(b));
        } else if (type == "VGO" && !game().createObjectButtonOnly) {
            auto v = std::make_unique<VirtualGfx>(this, nullptr);
            v->setVisible(true);
            eng_.canvas().put(v.get(), 0);
            v->setName(name);
            // N 0x1008363f: initializeBehaviours (vt 0x5c) on the new object before addObject
            v->initHandlers(this, nullptr);
            adopt(std::move(v));
        }
        return {};
    }
    if (m == "REMOVE") {
        // remove 0x1000347c: the object found from the scene is taken out of the scene (+0xa0)
        // and deleted, no done(). one owned by a parent stays listed there in the dll (dangling);
        // here it leaves its own container. freed next frame, its code may still be running
        if (missingArg(a, 1, "CMC_Scene_Runner::remove 0x100852c0")) return {};
        Object* o = getObject(a[0].toStr());
        if (!o) return {};
        // remove N 0x100852c0: the scene's removeObject (vt 0xa0) and the delete; one found in a
        // parent stays listed there, freed
        if (!contains(o) && strictMode()) strictCrash("CMC_Scene_Runner::remove 0x100852c0 (not in the scene)");
        Container* c = contains(o) ? this : o->container();
        if (c)
            if (auto own = c->removeObject(o)) eng_.graveyard.push_back(std::move(own));
        return {};
    }
    if (m == "REMOVECLONES") {
        // CMC_Scene_Runner::removeClones 0x100032c4: (name, from, to), -1 = 1 / getClonesNo.
        // run 0x100027d4 passes the scene itself as the container, so lookups go through it;
        // each clone is removed, done(false), then deleted; the base keeps its clone count
        if (a.empty()) return {};
        Object* o = getObject(a[0].toStr());
        int from = a.size() > 1 ? a[1].toInt() : -1;
        int to = a.size() > 2 ? a[2].toInt() : -1;
        if (!o) return {};
        if (from == -1) from = 1;
        if (to == -1) to = o->cloneCount;
        std::string base = o->name();
        if (game().removeClonesRiu) {
            // riu's removeClones 0x100696d0: the loop runs from `to` while below `from` (CMP ESI, EDI; JGE past it at
            // 0x10069780), so the defaults remove nothing; each NAME_i found is removeObject (0x100644a0) and deleted
            // (vt 0), no done
            for (int i = to; i < from; i++) {
                Object* c = getObject(base + "_" + std::to_string(i));
                if (!c) continue;
                Container* cc = contains(c) ? this : c->container();
                if (cc)
                    if (auto own = cc->removeObject(c)) eng_.graveyard.push_back(std::move(own));
            }
            return {};
        }
        for (int i = from; i <= to; i++) {
            if (Object* c = getObject(base + "_" + std::to_string(i))) {
                // removeClones N 0x10085390: the scene's removeObject, so a clone another
                // container holds stays listed there, freed
                if (!contains(c) && strictMode())
                    strictCrash("CMC_Scene_Runner::removeClones 0x10085390 (clone not in the scene)");
                if (Container* cc = contains(c) ? this : c->container()) {
                    auto owned = cc->removeObject(c);
                    c->done();
                }
            }
        }
        return {};
    }
    if (m == "SETMUSICVOLUME") {
        // setMusicVolume 0x100062b2: ((v - 800) * 3200) / 800 cb, below -3099 silent
        if (missingArg(a, 1, "CMC_Scene_Runner::setMusicVolume 0x10085620")) return {};
        int cb = ((a[0].toInt() - 800) * 3200) / 800;
        if (cb < -3099) cb = -10000;
        eng_.setMusicVolume(cb);
        return {};
    }
    if (m == "GETMUSICVOLUME") {
        // getMusicVolume 0x10002928: the stream's cb run through the same formula again;
        // CSndStream::getVolume on no stream is a null call in the dll
        if (!eng_.musicStream() && strictMode()) strictCrash("CMusic getVolume 0x100e9670 (no stream)");
        int cb = ((eng_.musicVolume() - 800) * 3200) / 800;
        if (cb < -3099) cb = -10000;
        return Value::ofInt(cb);
    }
    if (m == "SETMUSICPAN" || m == "SETMUSICFREQ") {
        // setMusicPan 0x10005b2d (body 0x10085690): ((v - 400) * 3200) / 1600 clamped to -10000 /
        // 10000 below -3099 / above 3099; setMusicFreq 0x10007a3b (body 0x10085730): the value.
        // both go through CWindow and CMusic to the stream's buffer unchecked
        bool pan = m == "SETMUSICPAN";
        if (missingArg(a, 1, pan ? "CMC_Scene_Runner::setMusicPan 0x10085690" : "CMC_Scene_Runner::setMusicFreq 0x10085730"))
            return {};
        int v = a[0].toInt();
        if (pan) {
            // riu's setMusicPan 0x100699a0 divides by 400
            int cb = ((v - 400) * 3200) / (game().removeClonesRiu ? 400 : 1600);
            eng_.setMusicPan(cb < -3099 ? -10000 : cb > 3099 ? 10000 : cb);
        } else {
            eng_.setMusicFreq(v);
        }
        return {};
    }
    if (m == "PAUSE") {
        // pause 0x10001172: once (runner +0x18); every playing animation (CAnimationManager::pause
        // 0x10003ac6), the sounds, then the timers unless the argument is TRUE
        if (eng_.scenePaused()) return {};
        eng_.anims().pause();
        // CSoundManager::pause 0x100057c7: each node whose sound plays (vtable 0x64) pauses (0x4c)
        auto snds = eng_.sounds().list();
        for (SoundPlayer* sp : snds)
            if (sp->isPlaying()) sp->pause();
        bool keepTimers = !a.empty() && a[0].toBool();
        eng_.pauseScene(keepTimers);
        return {};
    }
    if (m == "RESUME" || m == "RESUMEONLY") {
        // resume 0x10002194: paused animations (CAnimationManager::resume(null) 0x1000265d), the
        // sounds, the timers unless the argument is FALSE. resumeExcept 0x100058f3 (RESUMEONLY):
        // the animations of the group named by argument 0 only, timers by argument 1
        if (!eng_.scenePaused()) return {};
        bool only = m == "RESUMEONLY";
        Group* g = nullptr;
        bool none = false;
        if (only) {
            if (missingArg(a, 1, "CMC_Scene_Runner::resumeExcept 0x10085990")) return {};
            Object* o = getObject(a[0].toStr());
            g = dynamic_cast<Group*>(o);
            // resumeExcept N 0x10085990 hands any object to CAnimationManager::resume as a
            // group, reading its fields as the member vector; nothing resumes here, strict stops
            none = o && !g;
            if (none && strictMode()) strictCrash("CMC_Scene_Runner::resumeExcept 0x10085990 (not a group)");
        }
        if (!none) {
            // CAnimationManager::contains 0x10002f5e: the group's ANIMOs (getAnimo + 0x158)
            std::vector<Playable*> members;
            if (g)
                for (auto& x : g->members)
                    if (auto* an = dynamic_cast<Animo*>(g->live(x))) members.push_back(an->player());
            eng_.anims().resume(g ? &members : nullptr);
        }
        // CSoundManager::resume 0x100014e7: each paused node (vtable 0x68) resumes (0x50)
        auto snds = eng_.sounds().list();
        for (SoundPlayer* sp : snds) {
            auto& live = eng_.sounds().list();
            if (std::find(live.begin(), live.end(), sp) != live.end() && sp->isPaused()) sp->resume();
        }
        size_t ti = only ? 1 : 0;
        bool resumeTimers = a.size() > ti ? a[ti].toBool() : true;
        eng_.resumeScene(resumeTimers);
        return {};
    }
    if (m == "RESUMESEQONLY") {
        // resumeSeqExcept 0x100858d0 -> CMC_Scene::resumeExcept 0x10083290 (W 0x10083720, riwc
        // 0x1009e080): the array's +0x48 read first (a missing array is a null read), then every
        // element of the scene's table (+0x54 getElements, its order) of type 0x7d4 whose getSequence
        // is paused (vt 0x68) and whose name the array holds (CXArray vt 0x50 containsString 0x1002cb60,
        // riwc 0x100eb0f0: each element as a CMC_String, equalsIgnoreCase, the first hit) is resumed
        // (vt 0x50)
        if (missingArg(a, 1, "CMC_Scene_Runner::resumeSeqExcept 0x100858d0")) return {};
        auto* arr = dynamic_cast<Array*>(getObject(a[0].toStr()));
        if (!arr) {
            if (strictMode()) strictCrash("CMC_Scene::resumeExcept 0x10083290 (no array)");
            return {};
        }
        auto holds = [&](const std::string& n) {
            for (const Value& v : arr->items) {
                if (v.type != script::VType::Str) {
                    // getValue of a CMC_String on another variable kind
                    if (strictMode()) strictCrash("CXArray::containsString 0x1002cb60 (an element that is no STRING)");
                    continue;
                }
                if (script::equalsIgnoreCase(v.s, n)) return true;
            }
            return false;
        };
        const std::vector<Object*> els = elements();
        for (Object* o : els) {
            auto* sq = o && o->type() == TSequence ? dynamic_cast<Sequence*>(o) : nullptr;
            if (!sq) continue;
            objects::SeqNode* r = sq->root();
            if (!r || !r->isPaused()) continue;
            if (holds(sq->name())) r->resume();
        }
        return {};
    }
    // isPaused 0x10005c63: the runner's +0x18
    if (m == "ISPAUSED") return Value::ofBool(eng_.scenePaused());
    if (m == "SETMINHSPRIORITY" || m == "SETMAXHSPRIORITY") {
        // setMinPriority 0x10002ca2 / setMaxPriority 0x1000307b: CHotSpot statics
        bool mn = m == "SETMINHSPRIORITY";
        if (missingArg(a, 1, mn ? "CMC_Scene_Runner::setMinPriority 0x10085ae0" : "CMC_Scene_Runner::setMaxPriority 0x10085b10"))
            return {};
        (mn ? eng_.input().minPriority : eng_.input().maxPriority) = a[0].toInt();
        return {};
    }
    // getMinPriority 0x10005524 / getMaxPriority 0x10005bd2
    if (m == "GETMINHSPRIORITY") return Value::ofInt(eng_.input().minPriority);
    if (m == "GETMAXHSPRIORITY") return Value::ofInt(eng_.input().maxPriority);
    // getElementsNo 0x10004bc4: the size of the scene's name table
    if (m == "GETELEMENTSNO") return Value::ofInt(tableSize());
    if (m == "TOTIME") {
        // toTime 0x10003eae: seconds as m/10, m%10, s/10, s%10 with m = v/60, s = v%60
        if (missingArg(a, 1, "CMC_Scene_Runner::toTime 0x10085bd0")) return {};
        int v = a[0].toInt(), mi = v / 60, se = v % 60;
        return Value::ofStr(std::to_string(mi / 10) + std::to_string(mi % 10) + std::to_string(se / 10) +
                            std::to_string(se % 10));
    }
    if (m == "GETPLAYINGANIMO" || m == "GETRUNNINGTIMER" || m == "GETOBJECTS") {
        // getPlayingAnimo 0x10004b2e -> 0x1000231f: playing ANIMOs; getRunningTimers 0x10003882 ->
        // 0x10006889: TIMERs with +0x50 set; getObjects 0x100074e1 -> CMC_ObjectsContainer::
        // getObjects 0x10003e72 (type name, group): objects of that type. the group is emptied
        // first and gets this scene's own objects in name table order (getElements 0x10002efa);
        // a missing group is a null call in the dll
        bool objs = m == "GETOBJECTS";
        if (missingArg(a, objs ? 2 : 1, objs ? "CMC_Scene_Runner::getObjects 0x10085e20" : "CMC_Scene_Runner::getPlayingAnimo 0x10084730"))
            return {};
        // getObjects reads getParameterString 0 (the type name), then 1 (the group) (0x10085e54 / 0x10085e62)
        const std::string typeName = objs ? a[0].toStr() : std::string();
        auto* g = dynamic_cast<Group*>(getObject(a[objs ? 1 : 0].toStr()));
        if (!g) {
            if (strictMode()) strictCrash("CMC_Groupped::removeAll (no group)");
            return {};
        }
        int type = objs ? typeIdOf(typeName) : 0;
        g->members.clear();
        for (Object* o : elements()) {
            bool take = false;
            if (objs) take = o->type() == type;
            else if (m == "GETPLAYINGANIMO") take = o->type() == TAnimo && static_cast<Animo*>(o)->player()->isPlaying();
            else if (auto* t = o->type() == TTimer ? dynamic_cast<Timer*>(o) : nullptr) take = t->enabled;
            if (take) g->add(o, this);  // CMC_Groupped::add 0x1000306c
        }
        return {};
    }
    Ctx c2 = ctx;
    c2.cont = this;
    return Container::call(c2, m, a);
}

// ---- scene / episode / application -----------------------------------------

Scene::Scene(Engine& eng, const script::CnvElement* e) : SceneBase(eng, e ? e->name : "", TScene, e) {}

Scene::Scene(Engine& eng, int type) : SceneBase(eng, "", type, nullptr) { binary = true; }

Episode::Episode(Engine& eng) : SceneBase(eng, "", TEpisode, nullptr) { binary = true; }

Episode::Episode(Engine& eng, const script::CnvElement* e) : SceneBase(eng, e ? e->name : "", TEpisode, e) {
    if (e) subNames = e->getList("SCENES");
}

// CMC_Episode::initialize 0x10005542: loadCnv, onInit (the "__INIT__" name is built and dropped,
// nothing runs, no ONINIT), then _goto(STARTWITH, null)
bool Episode::initialize(SceneBase*) {
    noteInitStart();
    if (auto f = game().episodeInit) return f(*this);
    // CMC_Episode::initialize 0x10058b40: DLLS loads its modules before the cnv too
    if (!dlls.empty()) modulesLoaded = true;
    loadCnv();
    onInit();
    // +0x138, resolved by the ctor
    if (SceneBase* s = start) {
        switchTo(s);
        return true;
    }
    current = nullptr;
    return false;
}

// CMC_Episode::unload 0x10004a7a: ONDONE when flagged, the scene's unload, its name kept
void Episode::unload(SceneBase* next) {
    if (current) {
        // risp's 0x10030ba0: onSignal("onDone") with no flag, then the scene's unload (vt 0x58)
        if (game().sceneSignalsUnflagged || signalFlag("ONDONE")) onSignal("ONDONE");
        current->unload(next);
        latestScene = current->name();
    }
    current = nullptr;
}

// CMC_Episode_Runner::run 0x100057f4: no scene methods, the rest go to CMC_Runner
Value Episode::call(Ctx& ctx, const std::string& m, script::Args& a) {
    if (m == "NEXT" || m == "PREV") {
        // CMC_Episode::next 0x10001109 / prev 0x10007081 by getSubId 0x1000173a (-1 if none). riu's next
        // 0x1004bd20 / prev 0x1004bd60 ask CMC_Scene::getId 0x10066f50 (vt 0x90), 0 when the scene is not a sub
        int id = game().sceneIdMissingZero ? 0 : -1;
        for (size_t i = 0; i < subs.size(); i++)
            if (subs[i] == current) {
                id = (int)i;
                break;
            }
        if (m == "NEXT" && id < (int)subs.size() - 1) pending = subs[id + 1];
        if (m == "PREV" && id > 0) pending = subs[id - 1];
        return {};
    }
    if (m == "BACK") {
        // CMC_Episode::back 0x10005f47: the scene before the last becomes pending, the last
        // leaves the history (the goto adds the target again)
        if (history.size() > 1) {
            pending = history[history.size() - 2];
            history.pop_back();
        }
        return {};
    }
    if (m == "RESTART") {
        // case 4: vcall +0xf4 CMC_Scene::restart
        restart();
        return {};
    }
    if (m == "GOTO") {
        // _goto 0x1000612c: vcall +0x104 CMC_Scene::_goto(CXString) 0x100017ad, pending = find
        if (missingArg(a, 1, "CMC_Episode_Runner::_goto 0x10059370")) return {};
        pending = find(a[0].toStr());
        return {};
    }
    // getLatestScene 0x10006bb3: +0x13c
    if (m == "GETLATESTSCENE") return Value::ofStr(latestScene);
    if (m == "GETCURRENTSCENE") {
        // getCurrentScene 0x100046f1: getName of +0xfc, a null call without one
        if (!current) {
            if (strictMode()) strictCrash("CMC_Episode_Runner::getCurrentScene 0x10059430 (no scene)");
            return Value::ofStr("");
        }
        return Value::ofStr(current->name());
    }
    return Container::call(ctx, m, a);
}

Application::Application(Engine& eng, const script::CnvElement* e, std::string name)
    : SceneBase(eng, std::move(name), TApplication, e) {
    // CSoundCodec_ADPCM::initialize N 0x100ee790 / W 0x100ee810 (called at N 0x10036e18 / W
    // 0x10037268): sndDLL.dll from the dll's folder, the game root here, through the stand-in
    // loader. no effect the game sees: the exports are only called by decode (format tag 2)
    // riwc's WC 0x100d9c10 (exePath, its own loader)
    if (auto f = game().adpcmInitialize) f();
    else adpcmGlue().initializeDllPath("", sndDllStandIn());
    if (e) subNames = e->getList("EPISODES");
    // riwc's ctor 0x10043c80 makes no CXVersion (no BLOOMOO_VERSION read)
    if (!game().applicationEpisodesOnly)
        platformVersion = std::make_unique<XVersion>(e ? e->get("BLOOMOO_VERSION") : std::string());
    // CLanguageOSVer ctor 0x100043bd: 9, then the system LANGID upper cased through the table
    language = languageFor(script::upper(platform::systemLanguageId()), 9);
    // nemo.exe / Rex5.exe pass this CLanguageOSVer to the CWindow ctor (+0x14), and the CKeyboard
    // that CWindow's init 0x101026c0 makes picks its local table from it (initLanguage 0x100d5fb0).
    // setLanguageFolder 0x100f9410 calls initLanguage again only through CLanguageOSVer+0x14,
    // which the ctor 0x100f9760 clears and only setWindowIfc 0x10037f00 sets: neither exe imports
    // it, so SETLANGUAGE leaves the keyboard's table as it is
    eng.input().language = language;
    setFileLanguage();
}

Application::Application(Engine& eng) : SceneBase(eng, "", TApplication, nullptr) {
    binary = true;
    // the language as the def ctor's port sets it: the exes hand the CWindow their CLanguageOSVer
    language = languageFor(script::upper(platform::systemLanguageId()), 9);
    eng.input().language = language;
    setFileLanguage();
}

std::unique_ptr<Application> loadApplicationBinary(Engine& eng, const std::string& binPath) {
    if (!cfileExists(binPath, "")) return nullptr;
    auto app = std::make_unique<Application>(eng);
    XArchive ar;
    ar.storing = false;
    if (auto d = platform::vfs().read(binPath)) ar.data = *d;
    app->archive(ar);
    return app;
}

// CLanguageOSVer+4: getSubFolder of the id, what getLocalFileName puts in every CFile::Open's name
void Application::setFileLanguage() const {
    const GameProfile& g = game();
    engine::languageFolder() = language >= 1 && language < g.languageFolderCount ? g.languageFolders[language] : "";
}

// the code table of CLanguageOSVer ctor 0x100043bd and setLanguageFolder 0x100027e3 (operator==;
// an empty or unknown code keeps the id)
int Application::languageFor(const std::string& code, int current) {
    const GameProfile& g = game();
    for (int i = 0; i < g.languageCount; i++)
        if (code == g.languages[i].code) return g.languages[i].id;
    return current;
}

// CMC_Application::getBehavioursList 0x10004700
std::vector<std::string> Application::signalNames() const {
    auto v = SceneBase::signalNames();
    // riwc's and ric's CMC_Application have no getBehavioursList: slot 0x5c is CMC_Scene's
    if (game().sceneOnUpgraded || game().sceneSignals) return v;
    v.push_back("ONUPGRADE");
    return v;
}

// CMC_Application::initialize 0x100044a8: RANDOM, SYSTEM, CNVLOADER (0x10006d84),
// onInit, __INIT__ run(app, null, true), then _goto(STARTWITH, null)
bool Application::initialize(SceneBase*) {
    noteInitStart();
    if (auto f = game().applicationInit) return f(*this);
    // the cnv is loaded at the end of the CMC_Application ctor 0x100044e4 (CMC_Scene::loadCnv);
    // initialize 0x100044a8 only adds RANDOM, SYSTEM and CNVLOADER after
    // its objects (+0xa4 each), then onInit (+0x12c), __INIT__ and the episode (+0x100)
    loadCnv();
    adopt(std::make_unique<RandomObj>(this));
    adopt(std::make_unique<SystemObj>(this));
    adopt(std::make_unique<CnvLoader>(this, nullptr));
    onInit();
    runInitBehaviour();
    // +0x13c, resolved by the ctor
    if (SceneBase* ep = start) {
        switchTo(ep);
        return true;
    }
    return false;
}

// CMC_Application::unload 0x10006b77: ONDONE without a flag check, then the episode's unload
void Application::unload(SceneBase* next) {
    if (current) {
        onSignal("ONDONE");
        current->unload(next);
    }
    current = nullptr;
}

// CMC_Application::restart 0x100373a0: another episode than STARTWITH is unloaded (with itself as
// the next scene) and STARTWITH initialised with itself as previous; else the episode's restart
void Application::restart() {
    if (current != start) {
        if (current) current->unload(current);
        current = start;
        if (start) start->initialize(start);
        return;
    }
    if (!current) {
        if (strictMode()) strictCrash("CMC_Application::restart 0x100373a0 (no episode)");
        return;
    }
    current->restart();
}

static Container* findEnv(Application& app, const std::string& name) {
    // runEnv 0x100389a0 / existsEnv 0x10038b00: getObject on the application, whose table holds
    // itself and the scenes; its +0x58 is 0, so an episode's name finds nothing
    return dynamic_cast<Container*>(app.getObject(name));
}

// CMC_Application_Runner::run 0x100049d5
Value Application::call(Ctx& ctx, const std::string& m, script::Args& a) {
    if (auto over = game().runnerOverride)
        if (Value r; over(*this, ctx, m, a, r)) return r;
    if (m == "EXIT") {
        // CMC_Application::exit 0x10003733 (run case 1, vcall +0x130): CWindow::quit sets the
        // quit flag, then ONEXIT. not in getBehavioursList, so only an ADDBEHAVIOUR handler hears it
        exitRequested = true;
        onSignal("ONEXIT");
        return {};
    }
    if (m == "RESTART") {
        // case 2: vcall +0xf4
        restart();
        return {};
    }
    if (m == "GOTO") {
        // _goto 0x10002d79: vcall +0x104, pending = find among the episodes
        if (missingArg(a, 1, "CMC_Application_Runner::_goto 0x10038060")) return {};
        pending = find(a[0].toStr());
        return {};
    }
    if (m == "SETLANGUAGE") {
        // setLanguage 0x10007b3f -> CLanguageOSVer::setLanguageFolder 0x100027e3: a known code
        // picks the language, anything else keeps it
        if (missingArg(a, 1, "CMC_Application_Runner::setLanguage 0x100380c0")) return {};
        language = Application::languageFor(a[0].toStr(), language);
        setFileLanguage();
        return {};
    }
    if (m == "GETLANGUAGE") {
        // getLanguage 0x10001235 -> getLanguageFolder: getSubFolder 0x100044d5 of the id
        const GameProfile& g = game();
        return Value::ofStr(language >= 1 && language < g.languageFolderCount ? g.languageFolders[language] : "");
    }
    if (m == "PRINT") {
        // print 0x10003b16 (N 0x10038160 / W the same code): the rect is 0, 0 and the size of
        // CWindow+0x6c (the CSurface, +0x10 / +0x14: the screen's); one argument names a
        // graphics object whose GetBoundingBox (vtable 0xe8) it takes (a vcall on null if
        // none), four give x0 y0 x1 y1. then a CPrinter(window, rect), which opens the print
        // dialog and prints the rect landscape (engine/printer.cpp: no dialog here, a cancel),
        // and is deleted; then the window is invalidated and redrawn, nothing to do with a full
        // redraw every frame
        gfx::Rect r{0, 0, eng_.canvas().width, eng_.canvas().height};
        if (a.size() == 1) {
            gfx::Drawable* g = graphicsObject(ctx.cont, a[0].toStr());
            if (!g) {
                if (strictMode()) strictCrash("CMC_Application_Runner::print 0x10038160 (no graphics object)");
                return {};
            }
            r = g->boundingBox();
        } else if (a.size() == 4) {
            r = gfx::Rect{a[0].toInt(), a[1].toInt(), a[2].toInt(), a[3].toInt()};
        }
        // CWindow+0x10 the HWND: none here. the redraw GetImageBitmap makes is the same full
        // redraw
        Printer pr(*printDevice(), 0, [] {}, r);
        return {};
    }
    if (m == "ENABLEMUSIC" || m == "DISABLEMUSIC") {
        // cases 7 / 8: CWindow::MusicOn 0x10003922 sets +0x79, which CWindow::StartMusic needs;
        // playing music goes on
        musicOn = m == "ENABLEMUSIC";
        return {};
    }
    if (m == "RUN") return runMethod(ctx, ctx.cont, this, a, true, "CMC_Application_Runner::run 0x10038430");
    if (m == "STOREBINARY") {
        // case 10: vcall +0x134 storeBinary 0x10002351 (N 0x100376b0) serializes the tree to
        // application.bin, null. unreachable in RiKN/RiKwA: no ^STOREBINARY( in either game
        storeBinary();
        return {};
    }
    if (m == "RUNENV") {
        // runEnv 0x1000664a: the scene is looked up from the application (its parent is the
        // structure parser, which holds every def element, 0x1000109b); the behaviour from
        // that scene; it runs with the scene as its container (setScene, run(scene, 0, true),
        // setScene back)
        if (a.size() < 2) return {};
        Container* sc = findEnv(*this, a[0].toStr());
        if (!sc) {
            // ric 0x100409d0: the second getObject on the scene it did not find, through null
            if (game().runEnvNoSceneCheck && strictMode())
                strictCrash("CMC_Application_Runner::runEnv 0x100409d0 (getObject on a null scene)");
            return {};
        }
        if (auto* b = dynamic_cast<Behaviour*>(sc->getObject(a[1].toStr()))) {
            Container* old = b->container();
            b->setContainer(sc);
            b->run(sc, nullptr, true);
            b->setContainer(old);
        }
        return {};
    }
    if (m == "EXISTSENV") {
        // existsEnv 0x100066a9: (scene, object), both found the way RUNENV finds them
        if (missingArg(a, 2, "CMC_Application_Runner::existsEnv 0x10038b00")) return Value::ofBool(false);
        Container* sc = findEnv(*this, a[0].toStr());
        return Value::ofBool(sc && sc->getObject(a[1].toStr()));
    }
    if (m == "STARTDRAGGINGWINDOW") {
        // startDraggingWindow 0x10003715: CWindow +0xbc = arg 0, +0xc0 = arg 1, +0xb8 = 1. the
        // window is not dragged here
        if (missingArg(a, 2, "CMC_Application_Runner::startDraggingWindow 0x10038c40")) return {};
        dragX = a[0].toInt();
        dragY = a[1].toInt();
        dragging = true;
        return {};
    }
    if (m == "STOPDRAGGINGWINDOW") {
        // case 0x10: CWindow +0xb8 = 0
        dragging = false;
        return {};
    }
    if (m == "RELOAD") {
        // reload 0x10002590: vcall +0x13c setNextGame 0x1000178a; domodal 0x100049bc then returns
        // true, which ends the window loop for the next game (not done by this runtime)
        if (missingArg(a, 1, "CMC_Application_Runner::reload 0x10038cd0")) return {};
        nextGame = a[0].toStr();
        return {};
    }
    // getPlayer 0x10005209: CCommandLine6::getPlayer +0x60
    if (m == "GETPLAYER") return Value::ofStr(player);
    return Container::call(ctx, m, a);
}

// ~CMC_Application 0x10037bb0: the version, ADPCM done, doneTrash; with a current episode ONDONE
// (vt 0x94, no flag test) and its unload(null) (vt 0xf8); the container's unload; every object of
// +0xf8 deleted (vt 0, the episodes and the SCENES ones); doneDefUnit, then ~CMC_Scene
// (CMC_Scene::unload(null) on the application). the parser's other objects are never deleted
Application::~Application() {
    dllDeleted = true;
    // CSoundCodec_ADPCM::done N 0x100ee8b0 / W 0x100ee930 (N 0x10037c06 / W 0x10038056): FreeLibrary
    // when the module was loaded
    adpcmGlue().done(game().adpcmHost ? game().adpcmHost() : sndDllStandIn());
    unload(nullptr);
    unloadObjects();
    for (SceneBase* s : subs) s->dllDelete();
    SceneBase::unload(nullptr);
    for (size_t i = parsed.size(); i-- > 0;) parsed[i].reset();
}

// CMC_StructureParser::load 0x10091dd0: every SCENE element makes a scene (parent 0), then every
// EPISODE an episode, then every APPLICATION an application (an element named DEMO renamed GAME
// first), each added to +0x18; the last application is the one returned. get 0x100923a0 is the
// exact name over +0x18. CMC_Episode ctor 0x10058880: per SCENES name get, setParent(scene,
// episode), +0xf8 add, addObject(scene). CMC_Application ctor 0x10036bc0: per EPISODES name get
// (none: skipped), +0xf8 add, setParent(episode, app), addObject of each of that episode's
// scenes; per SCENES name get (none: skipped), +0xf8 add, setParent, addObject. a scene listed
// twice is the same object
std::unique_ptr<Application> loadApplication(Engine& eng, const script::CnvFile& def) {
    std::vector<std::unique_ptr<SceneBase>> made;
    auto get = [&](const std::string& n) -> SceneBase* {
        for (auto& m : made)
            if (m->name() == n) return m.get();
        return nullptr;
    };
    // the dll's +0x3c of a scene stays the scene; container() keeps the parent here
    auto adoptInto = [](SceneBase* parent, SceneBase* s) {
        s->setParent(parent);
        s->setContainer(parent);
    };
    for (auto& e : def.elements)
        if (e->type() == "SCENE") made.push_back(std::make_unique<Scene>(eng, e.get()));
    for (auto& e : def.elements) {
        if (e->type() != "EPISODE") continue;
        auto ep = std::make_unique<Episode>(eng, e.get());
        for (auto& n : ep->subNames) {
            SceneBase* s = get(n);
            if (!s) {
                if (strictMode()) strictCrash("CMC_Episode ctor 0x10058880 (setParent on a missing scene)");
                continue;
            }
            adoptInto(ep.get(), s);
            ep->subs.push_back(s);
            // riu's CMC_Episode ctor 0x1004b740: setParent and the vector's add, no addObject
            if (!game().sceneTablesAtInit) ep->addObject(s, false);
        }
        // STARTWITH through the parser (any object it made, an empty name too), else +0xf8[0]
        ep->start = get(ep->startWith);
        if (!ep->start && !ep->subs.empty()) ep->start = ep->subs[0];
        if (auto f = game().episodeParsed) f(*ep);
        made.push_back(std::move(ep));
    }
    Application* last = nullptr;
    for (auto& e : def.elements) {
        // riwc 0x100adf80: after every element of this pass, the application made so far (+0x14) gets
        // getUpdateIfc / createUpdates (engine/game_riwc.h parserAfterElementRiwc)
        if (auto after = game().parserAfterElement; after && e->type() != "APPLICATION") {
            after(last);
            continue;
        }
        if (e->type() != "APPLICATION") continue;
        // riwc's load renames no DEMO
        const bool demo = e->name == "DEMO" && !game().parserNoDemoRename;
        auto app = std::make_unique<Application>(eng, e.get(), demo ? "GAME" : e->name);
        for (auto& n : app->subNames) {
            SceneBase* ep = get(n);
            if (!ep) continue;
            app->subs.push_back(ep);
            adoptInto(app.get(), ep);
            // riu's CMC_Application ctor 0x10034910: the episode's setParent and the vector's add only
            if (!game().sceneTablesAtInit)
                for (SceneBase* s : ep->subs) app->addObject(s, false);
        }
        // riwc's ctor 0x10043c80 reads no SCENES
        for (auto& n : game().applicationEpisodesOnly ? std::vector<std::string>{} : e->getList("SCENES")) {
            SceneBase* s = get(n);
            if (!s) continue;
            app->subs.push_back(s);
            adoptInto(app.get(), s);
            app->addObject(s, false);
        }
        // STARTWITH through the parser when it is not empty; nothing found: +0xf8[0]
        if (!app->startWith.empty()) app->start = get(app->startWith);
        if (!app->start && !app->subs.empty()) app->start = app->subs[0];
        last = app.get();
        made.push_back(std::move(app));
        if (auto after = game().parserAfterElement) after(last);
    }
    if (!last) return nullptr;
    std::unique_ptr<Application> app;
    for (auto& m : made)
        if (m.get() == last) app.reset(static_cast<Application*>(m.release()));
    for (auto& m : made)
        if (m) app->parsed.push_back(std::move(m));
    return app;
}

// ---- serialize (STOREBINARY's tree) -------------------------------------------------------------
// unreachable in RiKN/RiKwA: CMC_Application_Runner::run case 10 (STOREBINARY) is storeBinary's
// only caller (vt 0x134 through the stub 0x10002351), no ^STOREBINARY( is in the 165 .cnv, .def,
// .class and .seq of either game, and the loading branches run only from preinitializeApplication
// N 0x100172c0 on an application.bin, which neither game folder has

std::string& SceneBase::serialCwd() {
    static std::string d;
    return d;
}

void SceneBase::serialChDir(const std::string& dir) {
    if (platform::vfs().dirExists(dir)) serialCwd() = platform::Vfs::normalize(dir);
}

int SceneBase::subId(const SceneBase* s) const {
    for (size_t i = 0; i < subs.size(); i++)
        if (subs[i] == s) return (int)i;
    return -1;
}

// a name the dll would write outside the start-up folder: a drive (':') or a ".." past the top.
// the port writes only into its save folder, the start-up folder's writable copy
static bool inSaveRoot(const std::string& raw) {
    if (raw.find(':') != std::string::npos) return false;
    int depth = 0;
    std::string seg;
    auto step = [&] {
        if (seg == "..") depth--;
        else if (!seg.empty() && seg != ".") depth++;
        seg.clear();
        return depth >= 0;
    };
    for (char c : raw) {
        if (c == '\\' || c == '/') {
            if (!step()) return false;
        } else {
            seg += c;
        }
    }
    return step();
}

// a CFile(window 0, name, 0x16) "w+b" with a CXArchive(file, true) on it, written as the file is
// deleted. the open fails in a folder that is not there; the first operator<< then writes through
// the null FILE (fwrite's invalid parameter): strict stops, the guard writes nothing
static bool binaryFileOpens(const std::string& raw, const char* fn) {
    if (!inSaveRoot(raw)) {
        if (strictMode()) strictCrash(fn);
        return false;
    }
    std::string n = platform::Vfs::normalize(raw);
    size_t slash = n.rfind('/');
    if (slash != std::string::npos && !platform::vfs().dirExists(n.substr(0, slash))) {
        if (strictMode()) strictCrash(fn);
        return false;
    }
    return true;
}

// the object loadCnv's binary branch makes for a type, as N 0x100818b0..0x10081f2e: the variables
// (1..4), CMC_Expression (0xc) and CMC_Groupped (0xbb8) by their (CXString "") ctor, CMC_Array
// (0xbb9) by ("temp"), CMC_Dialog (0x7dd) by (), the net peers (0x7db, 0x7dc) by (window, the
// application), the rest by (container); a type of none of them is the scene's serializeEx (vt
// 0xbc, N 0x10083a10 / W 0x10083ea0: each DLLS module's vt 0xc, the first object one makes, else
// null). each (container) form is the port's null element form (their rows give how far they are
// the dll's). the plain ctors: CMC_Expression (0xc) by (container, "") N 0x1005a420, CMC_Filter
// (0x7de) N 0x1005d160 and CMC_StaticFilter (0x7df) N 0x1008c1f0 ("temp", no filter), CMC_Vector
// (0x7e0) N 0x1009f350 with no source ("clone", no container: setScene gives it), CMC_Path (0x7e1)
// N 0x1007bc00 (no argument), and for a FIFO (0x7e2) the plain CMC_Lifo N 0x1007cdb0 (type 0x7e3),
// for a LIFO (0x7e3) the plain CMC_Fifo N 0x1007cc30 (type 0x7e2), both over a CXFifoQuene (W the
// same cases: 0x1005a8a0, 0x1005d5e0, 0x1008c680, 0x1009fb10, 0x1007c090, 0x1007d240, 0x1007d0c0).
// `ported` stays for a type a later game's dll may add
static std::unique_ptr<Object> binaryObject(Container* c, Engine& eng, int type, bool& ported) {
    ported = true;
    switch (type) {
    case 1: return makeVariable(c, "", VType::Int, nullptr);
    case 2: return makeVariable(c, "", VType::Str, nullptr);
    case 3: return makeVariable(c, "", VType::Bool, nullptr);
    case 4: return makeVariable(c, "", VType::Dbl, nullptr);
    case 0xa: return std::make_unique<Condition>(c, nullptr);
    case 0xb: return std::make_unique<ComplexCondition>(c, nullptr);
    case 0xd: return std::make_unique<Behaviour>(c, "", "");
    case 0x64: return std::make_unique<Mouse>(c, nullptr);
    case 0x65: return std::make_unique<Keyboard>(c, nullptr);
    // CMC_CanvasObserver(container) N 0x1004bdd0: "tempCANVAS"
    case 0x67: return std::make_unique<CanvasObserver>(c, "tempCANVAS");
    case 0x7d0: return std::make_unique<Animo>(c, nullptr);
    case 0x7d1: return std::make_unique<Button>(c, Button::Bare{});
    case 0x7d2: return std::make_unique<Font>(c, nullptr);
    case 0x7d4: return std::make_unique<Sequence>(c, nullptr);
    case 0x7d5: return std::make_unique<Sound>(c, nullptr);
    case 0x7d6: return std::make_unique<Text>(c, nullptr);
    case 0x7d7: return std::make_unique<Timer>(c, "", eng, nullptr);
    case 0x7d8: return std::make_unique<Image>(c, nullptr);
    case 0x7d9: return std::make_unique<EditBox>(c, nullptr);
    case 0x7db: return std::make_unique<NetServer>(c);
    case 0x7dc: return std::make_unique<NetClient>(c);
    case 0x7dd: return std::make_unique<Dialog>(c, nullptr);
    case 0x7e4: return std::make_unique<CanvasObject>(c, nullptr);
    case 0x7e5: return std::make_unique<PatternObject>(c, nullptr);
    case 0x7e6: return std::make_unique<ScrollObject>(c, nullptr);
    case 0xbb8: return std::make_unique<Group>(c, "");
    case 0xbb9: {
        auto a = std::make_unique<Array>(c, nullptr);
        a->setName("temp");
        return a;
    }
    case 0xc: return ExpressionObject::plain(c);
    case 0x7de: return std::make_unique<Filter>(c, nullptr);
    case 0x7df: return std::make_unique<StaticFilter>(c, nullptr);
    case 0x7e0: {
        auto v = std::make_unique<Vector>(c, nullptr);
        v->setName("clone");
        return v;
    }
    case 0x7e1: return std::make_unique<Path>(c, nullptr);
    case 0x7e2: return std::make_unique<Queue>(c, nullptr, true);
    case 0x7e3: return std::make_unique<Queue>(c, nullptr, false);
    }
    // serializeEx: the port loads no DLLS module
    return nullptr;
}

// CMC_Scene::loadCnv N 0x10081720 / W 0x10081bb0, isBinary (vt 0xc4, +0x131): the file NAME +
// ".bin"; a CXArchive(null, true) made and leaked; chDir(rootPath + "" + PATH) (as serialize:
// only an empty PATH or one starting with "\" names a folder, nothing goes back after); new
// CFile(name, 0x11) "rb" in that folder and a loading CXArchive on it (both leaked); >> DLLS
// (+0x60), BACKGROUND (+0xd0), MUSIC (+0xe0), the count; per object >> its type, the object for
// it (binaryObject), then vt 0x34 setScene(this), vt 0x98 serialize from the archive, vt 0xa4
// addObject; then initializeBehaviours(this, null) (vt 0x5c) and the same on every object of the
// scene (+0x4c, the ones it had before too). true. a file that does not open leaves the CFile's
// FILE null: the first operator>> freads through it (the invalid parameter: strict stops, the
// guard loads nothing). unreachable in RiKN/RiKwA: only a binary scene takes this branch, and
// only the episode's loading serialize under an application.bin makes one (neither game has it)
bool SceneBase::loadCnvBinary() {
    std::string file = name() + ".bin";
    if (path.empty() || path[0] == '\\' || path[0] == '/') serialChDir(path);
    std::string full = serialCwd().empty() ? file : serialCwd() + "/" + file;
    // CFile(window 0, name, 0x11) 0x10007234: no window, no language folder. CFile::Open W 0x100f68f0
    // with no language object tries getNetPath(full) first, then getLocalPath(full) and no fopen(full)
    // (N 0x100f6600: getLocalPath(full), then full); on the port's root both are the one file
    netOpen(full, "CFile::Open W 0x100f68f0 (no language object, isNet: getNetPath's name, the ROOTPATH folder)");
    auto d = platform::vfs().readPlain(full);
    if (!d) {
        if (strictMode()) strictCrash("CMC_Scene::loadCnv 0x10081720 (the .bin did not open: fread on a null FILE)");
        return false;
    }
    XArchive ar;
    ar.storing = false;
    ar.data = *d;
    ar.getString(dlls);
    ar.getString(background);
    ar.getString(music);
    int32_t n = 0;
    ar.getInt(n);
    for (int32_t i = 0; i < n; i++) {
        int32_t type = 0;
        ar.getInt(type);
        bool ported = true;
        std::unique_ptr<Object> o = binaryObject(this, eng_, type, ported);
        if (!ported) {
            // no port class: what follows in the archive is that class's serialize
            if (strictMode()) strictCrash("CMC_Scene::loadCnv 0x10081720 (an object of a type the port has no class for)");
            break;
        }
        if (!o) continue;
        o->archive(ar);
        adopt(std::move(o));
    }
    initHandlers(this, nullptr);
    for (Object* o : objects()) o->initHandlers(this, nullptr);
    loaded = true;
    return true;
}

// CMC_Scene::serialize N 0x10083ac0 / W 0x10083f50: a CPath(window) (leaked) keeps the current
// folder; CMC_Object::serialize; << or >> PATH (+0xc0). storing goes on: the file name is
// getFullPath(current folder, PATH, NAME + ".bin") (0x100faa70: the folder, "\", PATH and "\" when
// PATH is not empty, then the name); chDir(rootPath + "" + PATH) (no separator: only an empty PATH
// or one that starts with "\" names a folder there, else it fails and nothing moves); that file
// opened "w+b": << DLLS (+0x60), BACKGROUND (+0xd0), MUSIC (+0xe0), the +0x4c count, then each
// object whose type is none of 1000, 0x3e9, 0x3ea, 0x66, 11000, 12000: << its type and its vt 0x98
// into that file. the archive and the file deleted, chDir back to the kept folder
void SceneBase::archive(XArchive& ar) {
    const std::string kept = serialCwd();
    serializeBase(ar);
    if (!ar.storing) {
        ar.getString(path);
        return;
    }
    ar.putString(path);
    std::string file = kept;
    file += '\\';
    if (!path.empty()) file += path + "\\";
    file += name() + ".bin";
    if (path.empty() || path[0] == '\\' || path[0] == '/') serialChDir(path);
    if (binaryFileOpens(file, "CMC_Scene::serialize 0x10083ac0 (the .bin did not open)")) {
        XArchive out;
        out.storing = true;
        out.putString(dlls);
        out.putString(background);
        out.putString(music);
        const std::vector<Object*> list = objects();
        out.putInt((int32_t)list.size());
        for (Object* o : list) {
            int t = o->type();
            if (t == TApplication || t == TEpisode || t == TScene || t == TRandom || t == TSystem || t == TCnvLoader)
                continue;
            out.putInt(t);
            o->archive(out);
        }
        platform::vfs().writePlain(file, out.data);
    }
    serialCwd() = kept;
}

// CMC_Episode::serialize N 0x10058ec0 / W 0x10059340: CMC_Scene::serialize first. storing: << the
// +0xf8 count and getSubId(+0x138); per scene: chDir(getCDPath() + ""), chDir(its getPath, vt
// 0x124), setParent(this), setUnit(the default unit), loadCnv (vt 0xec) in that folder, chDir(the
// cd path), its vt 0x98 into this archive, done(false) (vt 0x30, CMC_Object's 0x100066cc: ONDONE on
// its flag). nothing goes back to the folder of before. loading: >> n (an uninitialised local),
// a new CXVector(n, 0.75) at +0xf8 (the old leaked), >> the index (-1 first); n times a new
// CMC_Scene(window, 0x3ea), setUnit, its vt 0x98 from this archive, setParent(this), added to +0xf8
// and addObject (vt 0xa4); +0x138 = +0xf8[index], unchecked. the unit is the port's one default
// unit, setUnit is not modelled
void Episode::archive(XArchive& ar) {
    SceneBase::archive(ar);
    if (ar.storing) {
        ar.putInt((int32_t)subs.size());
        ar.putInt(subId(start));
        for (SceneBase* s : std::vector<SceneBase*>(subs)) {
            serialChDir(cdPath());
            serialChDir(serialCwd() + "/" + s->path);
            s->setParent(this);
            // loadCnv (vt 0xec): a binary scene reads its NAME.bin
            if (s->binary) s->loadCnvBinary();
            else s->loadCnvFile(serialCwd() + "/" + s->name() + ".cnv");
            serialChDir(cdPath());
            s->archive(ar);
            s->Object::done();
        }
        return;
    }
    if (ar.data.size() - std::min(ar.pos, ar.data.size()) < 4 && strictMode())
        strictCrash("CMC_Episode::serialize 0x10058ec0 (the count past the end: uninitialised)");
    int32_t n = 0, id = -1;
    ar.getInt(n);
    subs.clear();
    ar.getInt(id);
    for (int32_t i = 0; i < n; i++) {
        auto s = std::make_unique<Scene>(eng_, (int)TScene);
        s->archive(ar);
        s->setParent(this);
        subs.push_back(s.get());
        addObject(s.get(), false);
        serialMade.push_back(std::move(s));
    }
    if (id < 0 || id >= (int)subs.size()) {
        if (strictMode()) strictCrash("CMC_Episode::serialize 0x10058ec0 (+0xf8[index] out of range)");
        start = nullptr;
        return;
    }
    start = subs[id];
}

// CMC_Application::serialize N 0x100374a0 / W 0x100378f0: storing: CMC_Scene::serialize, << the
// +0xf8 count and getSubId(+0x13c), each +0xf8 entry's vt 0x98 (an episode's, or a scene's for the
// SCENES of the application: no loadCnv). loading: CMC_Scene::serialize, >> n (over the argument
// slot, the archive pointer), a new CXVector(n, 0.75), >> the index (-1 first), n times a new
// CMC_Episode(window), its vt 0x98, setParent(this), added, addObject; +0x13c = +0xf8[index]
void Application::archive(XArchive& ar) {
    SceneBase::archive(ar);
    if (ar.storing) {
        ar.putInt((int32_t)subs.size());
        ar.putInt(subId(start));
        for (SceneBase* s : std::vector<SceneBase*>(subs)) s->archive(ar);
        return;
    }
    if (ar.data.size() - std::min(ar.pos, ar.data.size()) < 4 && strictMode())
        strictCrash("CMC_Application::serialize 0x100374a0 (the count past the end: the archive pointer)");
    int32_t n = 0, id = -1;
    ar.getInt(n);
    subs.clear();
    ar.getInt(id);
    for (int32_t i = 0; i < n; i++) {
        auto e = std::make_unique<Episode>(eng_);
        e->archive(ar);
        e->setParent(this);
        subs.push_back(e.get());
        addObject(e.get(), false);
        serialMade.push_back(std::move(e));
    }
    if (id < 0 || id >= (int)subs.size()) {
        if (strictMode()) strictCrash("CMC_Application::serialize 0x100374a0 (+0xf8[index] out of range)");
        start = nullptr;
        return;
    }
    start = subs[id];
}

// storeBinary N 0x100376b0 / W 0x10037b00: a CPath(window) (leaked) keeps the current folder,
// chDir(rootPath + ""), CFile(0, "application.bin", 0x16) "w+b" in it, a storing CXArchive, vt
// 0x98 (serialize) into it, the archive and the file deleted, chDir back. the start-up folder is
// the port's root: the file goes into the save folder there
void Application::storeBinary() {
    const std::string kept = serialCwd();
    serialCwd() = "";
    XArchive ar;
    ar.storing = true;
    bool opens = binaryFileOpens("application.bin", "CMC_Application::storeBinary 0x100376b0 (no file)");
    archive(ar);
    if (opens) platform::vfs().writePlain("application.bin", ar.data);
    serialCwd() = kept;
}

}
