// ric's values for the ric-plug fields of GameProfile (the plugin dlls and the sound family); riccore wires
// applyRicPlug into the ric row.
#include "engine/game.h"
#include "sekai/sekai_ric.h"
#include "world/world_ric.h"

namespace bloomoo::objects {
void registerWorldDll(engine::Engine& eng);
void loadModulesWorldDll(engine::SceneBase& s);
}

namespace bloomoo::engine {

void soundPauseRikn(SoundPlayer& p);

namespace {

// RiC-Patched's World.dll / Sekai.dll: their runner, tick, hinge Join and entity (world_ric.h, sekai_ric.h)
void worldDllVariantRic() {
    riwc::sekai::variant() = &riwc::sekai::variantRic();
    riwc::world::variant() = &riwc::world::variantRic();
}

}  // namespace

void applyRicPlug(GameProfile& g) {
    // Application.def's DLLS=WORLD (Arcade, Barandalf, Cat, Miotly, Dragon): World.dll's WORLD type and its load
    g.registerPlugins = objects::registerWorldDll;
    g.loadModules = objects::loadModulesWorldDll;
    g.worldDllVariant = worldDllVariantRic;
    // CSound4::pause 0x100d0890: state 1 only, GetCurrentPosition into +0xac without a buffer check, Stop, state 2:
    // RiKN's (and riwc's) 0x100edb70 with the field moved
    g.soundPause = soundPauseRikn;
    // CSound4::play 0x100d0860 keeps the position; SETPAN's divisor 400 (run 0x1009ebd0 case 9); LOAD gives nothing
    g.soundPlayKeepsPosition = true;
    g.soundPanDivisor = 400;
    g.soundLoadNoResult = true;
}

}  // namespace bloomoo::engine
