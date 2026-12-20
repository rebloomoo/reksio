// CMC_Scene, CMC_Episode and CMC_Application in a save state (state/registry.h). the tree itself, the cnv's
// properties and the objects are the start's; here is what the scripts and the passes changed on the scene itself
#include "engine/game.h"
#include "engine/scene.h"
#include "objects/object_state.h"

namespace bloomoo::engine::state {

template <>
struct StateIo<SceneBase> {
    // version 1 (of SCENE, EPISODE and APPLICATION alike)
    static void save(SaveCtx& c, Writer& w, const SceneBase& s) {
        w.str(s.music);
        w.str(s.background);
        w.flag(s.musicToStart);
        w.u32(s.statsStart);
        w.flag(s.initialUpdate);
        w.i32(s.tempsAtInit);
        w.str(c.pathOf(s.pending));
        w.u32((uint32_t)s.history.size());
        for (SceneBase* h : s.history) w.str(c.pathOf(h));
        w.str(c.pathOf(s.scene3c));
        // what the start decides again: told apart, not put back
        w.str(c.pathOf(s.current));
        w.flag(s.loaded);
        w.flag(s.modulesLoaded);
        w.flag(s.dllDeleted);
        // a scene that was loaded and left: its unload emptied the vector and the table (+0x4c, +0x54), also of the
        // entries the parser put there (itself, its episode). one never entered still has those
        w.flag(!s.loaded && s.objects().empty() && s.elements().empty());
        if (s.updateIfc) c.notSerialized("riwc's scene update (CMC_SceneUpdate of " + s.name() + ")");
        if (!s.serialMade.empty()) c.notSerialized("scenes made by a binary load (" + s.name() + ")");
    }

    static void load(LoadCtx& c, Reader& r, SceneBase& s) {
        std::string music = r.str(), background = r.str();
        bool musicToStart = r.flag();
        uint32_t statsStart = r.u32();
        bool initialUpdate = r.flag();
        int32_t temps = r.i32();
        std::string pending = r.str();
        std::vector<std::string> history;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) history.push_back(r.str());
        std::string scene3c = r.str(), current = r.str();
        bool loaded = r.flag(), modules = r.flag(), deleted = r.flag();
        bool emptied = r.flag();
        if (r.bad) return;
        // the same emptying, when all the start put there is the scene tree's own entries (nothing owned)
        if (emptied && !s.loaded && s.ownedCount() == 0) s.dropEntries();
        std::string path = c.pathOf(&s);
        c.sameAsStart("the current scene of " + path, current, c.pathOf(s.current));
        // riu and risp never unload a scene's DLLS modules (the dtor of CMC_DLLExModuleInterface is unreachable): a
        // scene that was entered and left still has them, one the start did not enter gets them as its entry did
        if (modules && !s.modulesLoaded && !loaded && !s.loaded && !s.dlls.empty()) {
            s.modulesLoaded = true;
            if (game().loadModules) game().loadModules(s);
        }
        c.sameAsStart("the loaded state of " + path, std::to_string(loaded) + std::to_string(modules) + std::to_string(deleted),
                      std::to_string(s.loaded) + std::to_string(s.modulesLoaded) + std::to_string(s.dllDeleted));
        // a BACKGROUND a script changed is drawn by the canvas, which has no form yet
        c.sameAsStart("the background of " + path, background, s.background);
        if (s.updateIfc) c.notSerialized("riwc's scene update (CMC_SceneUpdate of " + s.name() + ")");
        s.music = music;
        s.musicToStart = musicToStart;
        s.statsStart = statsStart;
        s.initialUpdate = initialUpdate;
        s.tempsAtInit = temps;
        s.pending = dynamic_cast<SceneBase*>(c.object(pending));
        s.history.clear();
        for (auto& h : history)
            if (auto* x = dynamic_cast<SceneBase*>(c.object(h))) s.history.push_back(x);
        if (auto* x = dynamic_cast<objects::Container*>(c.object(scene3c))) s.scene3c = x;
    }
};

template <>
struct StateIo<Scene> {
    static void save(SaveCtx& c, Writer& w, const Scene& s) { StateIo<SceneBase>::save(c, w, s); }
    static void load(LoadCtx& c, Reader& r, Scene& s) { StateIo<SceneBase>::load(c, r, s); }
};

template <>
struct StateIo<Episode> {
    // version 1: the scene's fields, then +0x13c
    static void save(SaveCtx& c, Writer& w, const Episode& s) {
        StateIo<SceneBase>::save(c, w, s);
        w.str(s.latestScene);
    }
    static void load(LoadCtx& c, Reader& r, Episode& s) {
        StateIo<SceneBase>::load(c, r, s);
        s.latestScene = r.str();
    }
};

template <>
struct StateIo<Application> {
    // version 1: the scene's fields, then the application's and the window's the runner writes
    static void save(SaveCtx& c, Writer& w, const Application& s) {
        StateIo<SceneBase>::save(c, w, s);
        w.flag(s.exitRequested);
        w.flag(s.musicOn);
        w.flag(s.soundOn);
        w.i32(s.language);
        w.flag(s.dragging);
        w.i32(s.dragX), w.i32(s.dragY);
        w.str(s.nextGame);
        w.str(s.player);
    }
    static void load(LoadCtx& c, Reader& r, Application& s) {
        StateIo<SceneBase>::load(c, r, s);
        s.exitRequested = r.flag();
        s.musicOn = r.flag();
        s.soundOn = r.flag();
        // the language is the machine's (CLanguageOSVer, the LANGID): the start read its files by it
        if (int32_t language = r.i32(); language != s.language)
            c.why.set(Refusal::GameChanged, "this state was saved under another language (" + std::to_string(language) + ", this run has " +
                                                std::to_string(s.language) + ")");
        s.dragging = r.flag();
        s.dragX = r.i32(), s.dragY = r.i32();
        s.nextGame = r.str();
        s.player = r.str();
    }
};

void registerSceneState(Registry& reg) {
    reg.type<Scene>("SCENE", 1, kObjs);
    reg.type<Episode>("EPISODE", 1, kObjs);
    reg.type<Application>("APPLICATION", 1, kObjs);
}

}
