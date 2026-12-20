#pragma once
// riwc's WORLD script object (world_riwc.cpp), for the debug overlay's read only look at its physics
namespace bloomoo::riwc::world {
class CMC_World;
}
namespace bloomoo::platform {
struct SekaiState;
}
namespace bloomoo::riwc::world {
struct GraphicsObject;
struct SignalTarget;
}
namespace bloomoo::gfx {
class Drawable;
}
namespace bloomoo::objects {
class Object;
// save states (world_state_riwc_ric.cpp; the definitions are world_riwc_ric.cpp's): the Drawable and the object a
// LINK record's wrappers stand for (gone: the object died or its wrapper was replaced), the wrappers for a
// Drawable and an object (null: the wrapper of a target that is gone), whether a WORLD is being made, and
// BLOOMOO_TRACEPHYS's line
gfx::Drawable* linkedDrawable(const riwc::world::GraphicsObject* g);
Object* linkedObject(const riwc::world::SignalTarget* t, bool* gone);
riwc::world::GraphicsObject* linkGraphics(gfx::Drawable* d);
riwc::world::SignalTarget* linkTarget(Object* o);
bool worldBeingMade();
void tracePhysWorld();
// the World.dll object behind a WORLD, nullptr for anything else
const riwc::world::CMC_World* worldOf(const Object* o);
// a WORLD's Sekai as the overlay's Sekai layer reads it (platform/overlay_sekai.h, sekaistate_riwc.cpp). false for
// anything but a WORLD on the real Sekai; out may be null to only ask that
bool sekaiStateRiwc(const Object* o, platform::SekaiState* out);
}
