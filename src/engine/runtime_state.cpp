// the engine's own parts of a save state (state/registry.h):
//   ENGN  the runtime's and the window's fields: the pass count, the flags, the scenes' music owner
//   CLOK  the game clock and what the main loop paces passes with
//   CALL  what is in flight at the end of a pass: the script statics; a queue that still holds something refuses
//   GFX   the canvas (gfx/canvas_state.cpp)
//   TREE  every container's order of objects, told apart from the start's
//   ANIM  the animation manager and the unit's PLAYRAND list (engine/anim_state.cpp)
//   SNDP, COLL  the managers no serializer covers yet: a save with something in them refuses
//   AUDI  the mixer and the music (engine/audiostate.h)
#include "engine/audiostate.h"
#include "engine/runtime.h"
#include "engine/state/registry.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/sequence.h"
#include "script/interp.h"

#include <cstdio>
#include <cstdlib>

namespace bloomoo::engine::state {

// g2 graphics: engine/anim_state.cpp, gfx/canvas_state.cpp
void registerAnimState(Registry& r);
void registerCanvasState(Registry& r);
// g3 sound
void registerUnitState(Registry& r);
void registerSoundPlayerState(Registry& r);

template <>
struct StateIo<Runtime> {
    static void saveEngine(SaveCtx& c, Writer& w) {
        Runtime& rt = c.rt;
        w.u64(rt.passCount);
        w.flag(rt.firstDomodal_);
        w.flag(rt.paused_);
        w.flag(rt.quitPosted);
        w.flag(rt.appActive);
        w.str(c.pathOf(rt.musicScene_));
        if (rt.defaultFont_) c.notSerialized("the default font (CApplication +0x28)");
        // a pass that waits for files is not a place to save at (savestate.cpp asks held() first)
        if (rt.sceneHold_ || rt.holding_) c.why.set(Refusal::Busy, "the game is loading");
        if (rt.secondary) c.notSerialized("the second display (CSecondaryDisplay)");
    }

    static void loadEngine(LoadCtx& c, Reader& r) {
        Runtime& rt = c.rt;
        rt.passCount = r.u64();
        setTracePass(rt.passCount);
        rt.firstDomodal_ = r.flag();
        rt.paused_ = r.flag();
        rt.quitPosted = r.flag();
        rt.appActive = r.flag();
        rt.musicScene_ = dynamic_cast<objects::Container*>(c.object(r.str()));
        rt.sceneHold_ = rt.holding_ = false;
        rt.heldSkip_ = 0;
        if (rt.secondary) c.notSerialized("the second display (CSecondaryDisplay)");
    }

    static void saveClock(SaveCtx& c, Writer& w) {
        const HostLoop& h = c.host;
        w.u32(c.rt.clock().now());
        w.u32(c.rt.gameClock_.ahead);
        w.flag(h.headless);
        w.i32(h.frame);
        w.u32(h.fixedClock), w.u32(h.gameClock);
        w.f64(h.pacerOwed), w.f64(h.owed);
        w.u32(h.vblankGap), w.u32(h.vblankFlipDone);
    }

    // the host takes its clock back from c.host (platform/app_main.cpp, HostLoop::loopClock): the engine's own part is
    // what fast forward skipped ahead. now() then answers the saved time at the first pass
    static void loadClock(LoadCtx& c, Reader& r) {
        HostLoop& h = c.host;
        h.now = r.u32();
        c.rt.gameClock_.ahead = r.u32();
        h.headless = r.flag();
        h.frame = r.i32();
        h.fixedClock = r.u32(), h.gameClock = r.u32();
        h.pacerOwed = r.f64(), h.owed = r.f64();
        h.vblankGap = r.u32(), h.vblankFlipDone = r.u32();
    }

    static void saveCall(SaveCtx& c, Writer& w) {
        Runtime& rt = c.rt;
        w.i32(script::tempIds());
        // (the save emptied it, as the next pass does first thing: savestate.cpp. the public trash is TRSH)
        if (!rt.graveyard.empty()) c.notSerialized("objects deleted in this pass (Engine::graveyard, " + std::to_string(rt.graveyard.size()) + ")");
    }

    static void loadCall(LoadCtx& c, Reader& r) {
        script::setTempIds(r.i32());
    }

    // every container's object vector (+0x4c) and name table (+0x54) as the names in their order: both are the
    // history of what was added and removed
    static std::string treeText(Ctx& c) {
        std::string t;
        for (auto& [path, o] : c.index.list)
            if (auto* box = dynamic_cast<objects::Container*>(o)) {
                t += path + ":";
                for (objects::Object* x : box->objects()) t += " " + (x ? x->name() : std::string("-"));
                t += " |";
                for (objects::Object* x : box->elements()) t += " " + (x ? x->name() : std::string("-"));
                t += "\n";
            }
        return t;
    }
    static void saveTree(SaveCtx& c, Writer& w) { w.str(treeText(c)); }
    static void loadTree(LoadCtx& c, Reader& r) {
        std::string saved = r.str(), fresh = treeText(c);
        if (saved == fresh) return;
        size_t i = 0;
        while (i < saved.size() && i < fresh.size() && saved[i] == fresh[i]) i++;
        size_t a = saved.rfind('\n', i ? i - 1 : 0);
        a = a == std::string::npos ? 0 : a + 1;
        c.notSerialized("the objects of a container as scripts changed them (made, removed or put in another order: " +
                        saved.substr(a, saved.find(':', a) - a) + ")");
        if (std::getenv("BLOOMOO_TRACE")) std::fprintf(stderr, "state: tree saved:\n%sstate: tree after the start:\n%s", saved.c_str(), fresh.c_str());
    }
};

namespace {
SectionIo section(uint32_t tag, void (*save)(SaveCtx&, Writer&), void (*load)(LoadCtx&, Reader&)) {
    SectionIo s;
    s.tag = tag;
    s.version = 1;
    s.save = save;
    s.load = load;
    return s;
}

// a manager with no serializer yet: nothing in it is the only state it can be saved in. what the start puts there
// (a count) is told apart on the load
SectionIo stub(uint32_t tag, const char* what, size_t (*count)(Runtime&), bool emptyOnly) {
    SectionIo s;
    s.tag = tag;
    s.version = 1;
    std::string name = what;
    s.save = [name, count, emptyOnly](SaveCtx& c, Writer& w) {
        size_t n = count(c.rt);
        w.u32((uint32_t)n);
        if (emptyOnly && n) c.notSerialized(name + " (" + std::to_string(n) + ")");
    };
    s.load = [name, count](LoadCtx& c, Reader& r) {
        uint32_t n = r.u32();
        if (n != count(c.rt)) c.notSerialized(name + " (" + std::to_string(n) + " saved, " + std::to_string(count(c.rt)) + " after the start)");
    };
    return s;
}
}

void registerCollisionState(Registry& reg);

// in load order (state/all.cpp calls the two halves around the objects' sections)
void registerEngineStateFirst(Registry& reg) { reg.section(section(tagOf("ENGN"), StateIo<Runtime>::saveEngine, StateIo<Runtime>::loadEngine)); }

void registerEngineStateLast(Registry& reg) {
    reg.section(section(tagOf("TREE"), StateIo<Runtime>::saveTree, StateIo<Runtime>::loadTree));
    // g3 sound: UNIT (objects/sequence_state.cpp) and SNDP (engine/sound_state.cpp)
    registerUnitState(reg);
    registerSoundPlayerState(reg);
    registerAnimState(reg);  // ANIM: the manager's whole order, the sequences' groups by their node names (g2 graphics)
    registerCollisionState(reg);  // COLL (collision_state.cpp)
    reg.section(section(kCall, StateIo<Runtime>::saveCall, StateIo<Runtime>::loadCall));
    registerCanvasState(reg);  // GFX (g2 graphics)
}

void registerClockState(Registry& reg) { reg.section(section(kClok, StateIo<Runtime>::saveClock, StateIo<Runtime>::loadClock)); }

void registerAudioState(Registry& reg) {
    SectionIo s;
    s.tag = kAudi;
    s.version = AudioState::kVersion;
    s.save = [](SaveCtx& c, Writer& w) {
        std::vector<uint8_t> b = AudioState::save(c.rt);
        w.raw(b.data(), b.size());
    };
    s.load = [](LoadCtx& c, Reader& r) {
        std::vector<uint8_t> b(r.p + r.at, r.p + r.size);
        r.at = r.size;
        std::string why;
        // a sound file that changed (a wav is in no CNVS: any file may have) leaves its voice out (a
        // state loads on changed game data, no warning); what is left refuses (another form, a cut part)
        if (!AudioState::restore(c.rt, b, &why, true)) c.why.set(Refusal::DataChanged, why);
    };
    reg.section(std::move(s));
}

}
