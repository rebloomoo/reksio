// riu's CMC_Scene, CMC_Episode and CMC_Application steps (RiU-piklib71/PIKLIB71.dll, read with rea ghidra, the u7 job
// server). PIKLIB71 keeps the name tables apart from the later dlls: a scene's CHashtable (+0xac) and object vector
// (+0xa8) are made by its own initialize and deleted by its unload, and hold RANDOM, SYSTEM, CNVLOADER, the scene, its
// episode and the application besides the cnv's objects. the shared steps are in scene.cpp
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_scene_riu.h"
#include "engine/perf.h"
#include "engine/scene.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/misc.h"
#include "objects/net.h"
#include "objects/rand.h"
#include "objects/sequence.h"
#include "objects/system.h"

#include <cstdio>
#include <cstdlib>
#include <unordered_set>

namespace bloomoo::engine {

struct RiuScene {
    // CMC_Scene::initialize 0x10064710 (vt 0x70): BeginWaitCursor, the unit of the scene's name or "Default"
    // (CUnitContainer6::find, riu-core's unit) and the chdir to its PATH; then, with a unit, its name and BACKGROUND,
    // a new CHashtable(0x2711) at +0xac and CXVector(0x3e9) at +0xa8, addObject (0x10064410) of RANDOM (a plain
    // CMC_Object("RANDOM", 0x66)), SYSTEM (CMC_System(this) 0x10070070), CNVLOADER (CMC_CNVLoader(window, this)
    // 0x100459a0), the scene itself, its parent and the parent's parent (+0xb0, each when set); loadCnv (vt 0x60);
    // CUnit6::initialize (unit vt 0x20); setScene(this) (vt 0x28) on the parent and the parent's parent with no
    // null test; onInit (vt 0xb0); getObject("__INIT__") vt 0x60 (scene, null, true); ONINIT (vt 0x5c) when flag 0
    // is set; +0xe0 = 1, 0 when the previous scene's getMusicFilename (vt 0x80) equals this one's; EndActiveCursor;
    // true. no saveStats start (no +0x134 in PIKLIB71's CMC_Scene, 0xe4 bytes). the scene is in its own vector, so
    // onInit inits it (and its episode and application) as well
    static bool sceneInit(SceneBase& s, SceneBase* prev) {
        Engine& eng = s.eng_;
        if (objects::dllTraceOn()) objects::dllTrace("scene", s.name());
        eng.input().beginWaitCursor();
        eng.onSceneInitializing(&s);
        if (std::getenv("BLOOMOO_TRACE")) std::fprintf(stderr, "scene %s\n", s.name().c_str());
        // the dll makes the table anew; after an unload there is none, so nothing is lost
        s.dropEntries();
        s.adopt(std::make_unique<objects::RandomObj>(&s));
        s.adopt(std::make_unique<objects::SystemObj>(&s));
        s.adopt(std::make_unique<objects::CnvLoader>(&s, nullptr));
        s.addObject(&s, false);
        objects::Container* p = s.parent();
        if (p) {
            s.addObject(p, false);
            if (p->parent()) s.addObject(p->parent(), false);
        }
        // the ctor 0x100630a0 calls resolveDLLs (vt 0x64) when DLLS is set: the modules are there before the cnv
        if (!s.dlls.empty()) s.modulesLoaded = true;
        if (!s.dlls.empty() && game().loadModules) game().loadModules(s);
        s.loadCnv();
        // CUnit6::initialize: the CRandomPlayable, the background, the unit's listeners
        objects::startRandomPlayable(eng);
        s.applyBackground();
        eng.input().unitInitialize();
        if (!p || !p->parent()) {
            if (objects::strictMode()) objects::strictCrash("CMC_Scene::initialize 0x10064710 (setScene on a null parent)");
        }
        if (auto* ps = dynamic_cast<SceneBase*>(p)) {
            ps->scene3c = &s;
            if (auto* g = dynamic_cast<SceneBase*>(ps->parent())) g->scene3c = &s;
        }
        s.onInit();
        s.runInitBehaviour();
        if (s.signalFlag("ONINIT")) s.onSignal("ONINIT");
        s.musicToStart = true;
        s.initialUpdate = true;
        if (prev && prev->musicFilename() == s.musicFilename()) s.musicToStart = false;
        eng.input().endWaitCursor();
        eng.setMusicScene(&s);
        eng.onSceneInitialized(&s);
        return true;
    }

    // CMC_Scene::unload 0x10064d90 (vt 0x8c): flushBehList (the signal flags deleted, so the ONDONE test below never
    // passes); the scene, its parent and the parent's parent leave the table (CHashtable::remove 0x10027450, which
    // takes them out of the table's element vector too); then every object of that vector is deleted (vt 0, so
    // ~CMC_Object 0x1005e430's done: ONDONE by the flag, one object after the other in put order), the table and
    // the vector deleted (+0xac / +0xa8 = 0); no type's done (CMC_Animo's, CMC_Image's ...) is called; the unit's done (vt 0x34) and its old name back; stopMusic (vt 0x7c)
    // with no next scene or when the next one's getMusicFilename differs. no onSubSceneDone, no saveStats, no
    // CMC_Mouse::reset, no doneDLLs. the dll frees each object right after its done, so an ONDONE handler that
    // reaches an object deleted before it reads freed memory; here they all stay alive until the loop ends
    static void sceneUnload(SceneBase& s, SceneBase* next) {
        Engine& eng = s.eng_;
        PerfScope ps(PerfUnload);
        eng.onSceneUnloading(&s);
        s.clearSignalFlags();
        objects::Container* p = s.parent();
        s.removeObject(&s).release();
        if (p) {
            s.removeObject(p).release();
            if (p->parent()) s.removeObject(p->parent()).release();
        }
        // the delete is the type's own destructor first, then ~CMC_Object 0x1005e430, whose done() is CMC_Object's
        // (0x1005e5c0, called directly: ONDONE by flag 1); no type's done override runs (riu-btn's reading too)
        std::vector<objects::Object*> list = s.order_;
        for (objects::Object* o : list) o->objects::Object::done();
        std::vector<std::unique_ptr<objects::Object>> dying;
        std::unordered_set<objects::Object*> seen;
        for (objects::Object* o : list) {
            int t = o->type();
            if (t == objects::TScene || t == objects::TEpisode || t == objects::TApplication) continue;
            if (!seen.insert(o).second) continue;
            auto it = s.owned_.find(o);
            if (it == s.owned_.end()) continue;
            dying.push_back(std::move(it->second));
            s.owned_.erase(it);
        }
        s.dropEntries();
        for (auto& d : dying) d.reset();
        // CUnit6::done (unit vt 0x34): canvas flushed, background dropped, the CRandomPlayable deleted, the
        // listeners removed, the resources flushed
        eng.canvas().clearBackground();
        objects::stopRandomPlayable(eng);
        eng.input().unitDone();
        objects::flushUnitResources(eng);
        eng.forgetScene(&s);
        s.created.clear();
        s.loaded = false;
        if (!next || next->musicFilename() != s.musicFilename()) s.stopMusic();
    }

    // CMC_Episode::initialize 0x1004bcd0 (vt 0x70): addObject of the parent (the application, +0xb0; put again on
    // each initialize), onInit (vt 0xb0), then _goto(STARTWITH, null) (vt 0x98) and true when +0xe4 is set, else
    // +0xb4 = 0 and false. the cnv was loaded by the ctor 0x1004b740 (episodeParsed)
    static bool episodeInit(Episode& ep) {
        if (objects::Container* p = ep.parent()) ep.addObject(p, false);
        else if (objects::strictMode()) objects::strictCrash("CMC_Episode::initialize 0x1004bcd0 (addObject of no parent)");
        ep.onInit();
        if (SceneBase* s = ep.start) {
            ep.switchTo(s);
            return true;
        }
        ep.current = nullptr;
        return false;
    }

    // CMC_Application::initialize 0x10034e50 (vt 0x70): onInit (vt 0xb0); with STARTWITH (+0xe8) set, NETSERVER
    // (CMC_NetServer(window, app), 0x50 bytes) and NETCLIENT (CMC_NetClient(window, app), 0x44) addObject, then
    // _goto(+0xe8, null) and true; else false. no RANDOM, SYSTEM, CNVLOADER or __INIT__ here (every scene makes its
    // own). the cnv is loaded at the end of the ctor 0x10034910, which loading it first stands for
    static bool applicationInit(Application& app) {
        app.loadCnv();
        app.onInit();
        if (SceneBase* ep = app.start) {
            app.adopt(std::make_unique<objects::NetServer>(&app));
            app.adopt(std::make_unique<objects::NetClient>(&app));
            app.switchTo(ep);
            return true;
        }
        return false;
    }
};

bool sceneInitRiu(SceneBase& s, SceneBase* prev) { return RiuScene::sceneInit(s, prev); }
void sceneUnloadRiu(SceneBase& s, SceneBase* next) { RiuScene::sceneUnload(s, next); }
bool episodeInitRiu(Episode& ep) { return RiuScene::episodeInit(ep); }
bool applicationInitRiu(Application& app) { return RiuScene::applicationInit(app); }
// CMC_Application::domodal 0x100350f0: CMC_Behaviour::flushTrash 0x10040040, then CMC_Scene::domodal; void, so
// CApplication::domodal has no RELOAD block (PIKLIB71 has no RELOAD)
void applicationDomodalRiu(Application& app) { app.domodal(); }

}
