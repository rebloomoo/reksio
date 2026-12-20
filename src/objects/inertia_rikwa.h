#pragma once
// TYPE=INERTIA, RiKWA's Inertia.dll over Newton.dll, for the RTYPE scene
#include <cstdint>
#include <memory>
#include <typeinfo>
#include <vector>

namespace bloomoo::gfx {
class Drawable;
}
namespace bloomoo::engine {
class Engine;
}
namespace bloomoo::objects {
namespace newton {
struct Body;
class World;
}
void registerInertiaRikwa(engine::Engine& eng);
// for the debug overlay, read only: an INERTIA object's walls as point lists in game pixels and its
// bodies' graphics. false when the object is no inertia
struct InertiaShapes {
    std::vector<std::vector<float>> walls;  // x, y, x, y, ...
    std::vector<const gfx::Drawable*> bodies;
};
class Object;
bool inertiaShapes(const Object* o, InertiaShapes& out);

// Inertia's CBody
struct InertiaBody {
    int id = -1;           // +8
    gfx::Drawable* gfx = nullptr;  // +0xc
    Object* obj = nullptr;         // +0x10
    int linkFlags = 0;     // +0x14: 1 moves the graphics, 2 raises the signals
    float posX = 0, posY = 0;      // +0x18, +0x1c, the transform callback's copy
    newton::Body* n = nullptr;  // +0x30
};
// an INERTIA object's fields for a save state (inertia_state_rikwa.cpp). false when the object is no inertia
struct InertiaParts {
    std::vector<std::unique_ptr<InertiaBody>>* bodies;
    std::vector<InertiaBody*>* table;
    uint32_t* last;
    float* elapsed;
    float* remainder;
    newton::World* world;
    std::vector<std::vector<float>>* walls;
};
bool inertiaParts(Object* o, InertiaParts& out);
// DAT_1002877c
bool& inertiaStepped();
const std::type_info& inertiaClass();
}
