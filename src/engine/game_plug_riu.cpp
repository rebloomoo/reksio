// riu's values for the riu-plug fields of GameProfile (Matrix.dll); the riu core wires applyRiuPlug into the riu row.
#include "engine/game.h"

namespace bloomoo::objects {
void registerMatrixDll(engine::Engine& eng);
void loadModulesMatrixDll(engine::SceneBase& s);
}

namespace bloomoo::engine {

void applyRiuPlug(GameProfile& g) {
    // Application.def's DLLS=MATRIX.DLL (s44_511_Podkop): Matrix.dll's MATRIX type and its load
    // (objects/matrix_riu.cpp, src/matrix)
    g.registerPlugins = objects::registerMatrixDll;
    g.loadModules = objects::loadModulesMatrixDll;
    // World.dll's variant hook stays null: riu ships no World.dll
    g.worldDllVariant = nullptr;
}

}  // namespace bloomoo::engine
