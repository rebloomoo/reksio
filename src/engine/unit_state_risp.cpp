// risp's unit in a save state (engine/state/registry.h): the GAME block "unit_risp". the unit is one for the whole
// game, renamed to each scene (engine/game_core_risp.h); its name, its dynamic cnv and its flags of the scene come
// from the scene's start
//
// version 1: i32 the return code (+0xa4), flag updated (+0x74), u32 + str the scenes that hold the unit, as paths
// (which scenes were started so far decides whether the next one keeps the music)
// a unit with objects, playables or a playlist of its own (a NAME.pls; RiSP ships none) has no form here
#include "engine/game_core_risp.h"
#include "engine/runtime.h"
#include "engine/state/registry.h"

#include <algorithm>

namespace bloomoo::engine::state {

namespace {
// (w1 types) one line: a playlist brings the unit's objects and playables with it
void refuse(Ctx& c, const UnitRisp& u) {
    if (u.pl) c.notSerialized("the playlist of risp's unit " + u.name + " (a .pls beside the scene's cnv, with the objects it plays: RiSP ships none)");
    else if (!u.objects.empty() || !u.playables.empty() || !u.toPlay.empty()) c.notSerialized("objects and playables of risp's unit (" + u.name + ")");
}

void save(SaveCtx& c, Writer& w) {
    UnitRisp& u = unitRisp();
    w.i32(u.retCode);
    w.flag(u.updated);
    std::vector<std::string> scenes;
    for (const SceneBase* s : u.scenes) scenes.push_back(c.pathOf(s));
    std::sort(scenes.begin(), scenes.end());
    w.u32((uint32_t)scenes.size());
    for (auto& s : scenes) w.str(s);
    refuse(c, u);
}

void load(LoadCtx& c, Reader& r) {
    UnitRisp& u = unitRisp();
    u.retCode = r.i32();
    u.updated = r.flag();
    uint32_t n = r.u32();
    u.scenes.clear();
    for (uint32_t i = 0; i < n && !r.bad; i++)
        if (auto* s = dynamic_cast<SceneBase*>(c.object(r.str()))) u.scenes.insert(s);
    refuse(c, u);
}
}

void registerUnitStateRisp(Registry& reg) { reg.game({"unit_risp", "risp", 1, save, load}); }

}
