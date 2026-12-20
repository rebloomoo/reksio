// risp's CMC_Scene and CMC_Application steps (RiSP-piklib61/PIKLib61.dll, read with rea ghidra on the p6 server).
// PIKLib61 keeps riu's model of the name tables (a scene's
// CHashtable +0x15c and object vector +0x158 made by its initialize and deleted by its unload), but the scene's cnv is
// read by the unit (CUnit6::initialize 0x1005d360 -> loadDynamicCnv 0x1005dbe0), there are no signal flags, no
// __INIT__, no setScene, no wait cursor, and the unload deletes the objects in the table's slot order
#include "engine/scene_risp.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/perf.h"
#include "engine/scene.h"
#include "objects/animo.h"
#include "objects/misc.h"
#include "objects/rand.h"
#include "objects/sequence.h"
#include "objects/system.h"

#include <cstdio>
#include <cstdlib>
#include <unordered_set>

namespace bloomoo::engine {

struct RispScene {
    // CMC_Scene::initialize 0x10038d70 (vt 0x40): the unit of the scene's name or "Default" (CUnitContainer6::find,
    // core's), the chdir to the sound path and then to PATH (+0xec); with a unit: setCurrentUnit, the unit's name kept
    // in +0x194 and set to the scene's, BACKGROUND (+0x10c) when not empty, then a new CHashtable(0x2711) at +0x15c and
    // CXVector(0x3e9) at +0x158, and addObject 0x10038bc0 (the name Upper'd as the key, then the vector) of RANDOM (a
    // plain CMC_Object("Random") with a CMC_Rand_Runner), SYSTEM (CMC_System(+0x40)), CNVLOADER (CMC_CNVLoader(window,
    // +0x40)), the scene, its parent and the parent's parent (+0x160, each when set). a scene's +0x40 is the null its
    // ctor 0x10038230 hands CMC_Object. then CUnit6::initialize (unit vt 0x20: the CRandomPlayable, loadDynamicCnv:
    // NAME.cnv read, CMC_Scene::resolveObjects 0x10039d60 and the unit's resolveObjects on what is left, no
    // initializeBehaviours of the scene's own element; loadDefaultPlaylist, setBackground vt 0x7c, the listeners);
    // onInit (vt 0x78: init of every object of the vector, the scene, its episode and the application among them, so
    // each gets onInit), then onSignal("onInit") on the scene again. true, also without a unit
    static bool sceneInit(SceneBase& s, SceneBase* prev) {
        Engine& eng = s.eng_;
        if (objects::dllTraceOn()) objects::dllTrace("scene", s.name());
        eng.onSceneInitializing(&s);
        if (std::getenv("BLOOMOO_TRACE")) std::fprintf(stderr, "scene %s\n", s.name().c_str());
        s.dropEntries();
        s.adopt(std::make_unique<objects::RandomObj>(&s));
        s.adopt(std::make_unique<objects::SystemObj>(&s));
        s.adopt(std::make_unique<objects::CnvLoader>(&s, nullptr));
        s.addObject(&s, false);
        if (objects::Container* p = s.parent()) {
            s.addObject(p, false);
            if (p->parent()) s.addObject(p->parent(), false);
        }
        s.loaded = true;
        // CUnit6::initialize 0x1005d360: the CRandomPlayable first, then loadDynamicCnv 0x1005dbe0 (the unit's name,
        // the scene's here, + ".cnv" 0x100a2068 in the folder PATH set)
        objects::startRandomPlayable(eng);
        s.loadCnvFile(s.cnvPath(), false);
        // the unit's side of the cnv read (0x100390b2): its name, the given unit (prev's when +0x168 is set), the
        // dynamic cnv and the default playlist (core's CUnit6, input_risp.cpp)
        if (auto f = game().unitSceneInit) f(eng, s, s.pending ? prev : nullptr);
        // loadDefaultPlaylist 0x1005dd60 (core's row), setBackground (vt 0x7c, CUnit6 0x1005ea20), the key and mouse
        // listeners
        s.applyBackground();
        eng.input().unitInitialize();
        s.onInit();
        s.onSignal("ONINIT");
        // no +0xe0 in PIKLib61's scene: CUnit6::onInitialUpdate 0x1005d510 starts the music (vt 0x6c) on the first
        // update of every scene
        s.musicToStart = true;
        s.initialUpdate = true;
        eng.setMusicScene(&s);
        eng.onSceneInitialized(&s);
        return true;
    }

    // CMC_Scene::unload 0x10039170 (vt 0x58), with the table made: the scene, its parent and the parent's parent
    // leave it (CHashtable::remove 0x100227a0 empties every slot of that value); with a count (+0x1c, which no remove
    // lowers) above 0, CHashtable::getElements 0x100228a0 gives the values in slot order and each is deleted (vt 0,
    // 1): the type's destructor, then ~CMC_Object 0x10036df0, whose CMC_Object::done 0x10036f00 sends onDone; then
    // the table and the vector deleted (+0x15c / +0x158 = 0) and onSignal("onDone") on the scene. with a unit (+0x150):
    // CUnit6::done (vt 0x34) with the argument's unit (getUnit 0x10038b80 of the argument, null without one): canvas
    // flushed, StopMusic only when that unit is null, background dropped, the CRandomPlayable deleted, the listeners
    // removed, the resources flushed; then the unit's old name (+0x194) back. the episode passes the scene itself
    // (_goto 0x1003ac00 -> CMC_Episode::unload 0x10030ba0), so a scene change never stops the music; an
    // APPLICATION^RESTART passes the episode, which has no unit. no onSubSceneDone, no saveStats, no mouse reset.
    // the dll frees each object right after its done, so an onDone behaviour that reaches one deleted before reads
    // freed memory; here they all stay alive until the loop ends (no RiSP script has an ONDONE handler)
    static void sceneUnload(SceneBase& s, SceneBase* arg) {
        Engine& eng = s.eng_;
        PerfScope ps(PerfUnload);
        if (!s.loaded) return;
        const bool argUnit = arg && arg->type() == objects::TScene && arg->loaded;
        eng.onSceneUnloading(&s);
        objects::Container* p = s.parent();
        s.removeObject(&s).release();
        if (p) {
            s.removeObject(p).release();
            if (p->parent()) s.removeObject(p->parent()).release();
        }
        // the slots in order; a value put under two keys sits in two slots and is deleted twice in the dll
        std::vector<objects::Object*> list;
        std::unordered_set<objects::Object*> seen;
        for (objects::Object* o : s.riu_.slotOrder()) {
            if (!seen.insert(o).second) {
                if (objects::strictMode()) objects::strictCrash("CMC_Scene::unload 0x10039170 (an object deleted twice)");
                continue;
            }
            list.push_back(o);
        }
        for (objects::Object* o : list) o->objects::Object::done();
        std::vector<std::unique_ptr<objects::Object>> dying;
        for (objects::Object* o : list) {
            auto it = s.owned_.find(o);
            if (it == s.owned_.end()) continue;
            dying.push_back(std::move(it->second));
            s.owned_.erase(it);
        }
        s.dropEntries();
        for (auto& d : dying) d.reset();
        s.onSignal("ONDONE");
        // CUnit6::done 0x1005d5c0: StopMusic only when the argument has no unit (core's unitSceneDone), then the
        // background, the CRandomPlayable, the listeners and the resources
        if (auto f = game().unitSceneDone) f(eng, s, argUnit ? arg : nullptr);
        eng.canvas().clearBackground();
        objects::stopRandomPlayable(eng);
        eng.input().unitDone();
        objects::flushUnitResources(eng);
        eng.forgetScene(&s);
        s.created.clear();
        s.loaded = false;
    }

    // CMC_Application::initialize 0x10028f40 (vt 0x40): onInit (vt 0x78), then _goto(+0x1b8, null) (vt 0x64) and true
    // with STARTWITH, else false. no NETSERVER / NETCLIENT, RANDOM, SYSTEM or CNVLOADER. the cnv was read at the end
    // of the ctor 0x10028ba0 (CMC_Scene::loadCnv 0x10038940 called directly), which loading it first stands for
    static bool applicationInit(Application& app) {
        app.loadCnv();
        app.onInit();
        if (SceneBase* ep = app.start) {
            app.switchTo(ep);
            return true;
        }
        return false;
    }
};

bool sceneInitRisp(SceneBase& s, SceneBase* prev) { return RispScene::sceneInit(s, prev); }
void sceneUnloadRisp(SceneBase& s, SceneBase* next) { RispScene::sceneUnload(s, next); }
bool applicationInitRisp(Application& app) { return RispScene::applicationInit(app); }

}
