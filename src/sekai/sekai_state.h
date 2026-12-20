#pragma once
// Sekai's part of a save state: the simulation's globals and its object list, and
// each world's own fields (the timer, the dt average, which .sek it loaded, the waypoint nodes' switches). an
// entity is its place in the object list: ids repeat. the ode objects an entity holds are ode's ids
// (ode/ode_state.h); the ode world itself is the ODEW section's
#include "sekai/num.h"
#include <string>
#include <vector>

#include "engine/state/bytes.h"
#include "engine/state/container.h"
#include "ode/ode_state.h"
#include "sekai/sekai.h"

namespace bloomoo::riwc::sekai::state {
BLOOMOO_NUM_BEGIN

constexpr uint32_t kVersion = 1;

// ode's structs behind the wrapper's handles
ode::S_world40* odeWorld();
ode::S_space80* odeSpace();
// "" at a save point of the simulation, else why not (a collide or a step under way)
std::string busy();

// one world (an ISekai's)
bool saveWorldPart(engine::state::Writer& w, const World& world, engine::state::Refusal& why);
// loads the saved .sek again when the started world has another one (or none)
bool loadWorldPart(engine::state::Reader& r, World& world, engine::state::Refusal& why);
// whether the saved world (the reader at its part) made the simulation: those are loaded last
bool worldPartOwnsSim(engine::state::Reader r);

// the simulation's entities between their load and the ode world's
struct Pending {
    struct Handles {
        int32_t body = -1, geom = -1, joint = -1;
        int32_t wheelBody[4] = {-1, -1, -1, -1}, wheelGeom[4] = {-1, -1, -1, -1}, wheelJoint[4] = {-1, -1, -1, -1};
    };
    std::vector<Handles> handles;  // per entity of the object list
    bool sim = false;              // the state has a simulation
};
bool saveSim(engine::state::Writer& w, engine::state::Refusal& why);
// the started simulation's entities go (the trimeshes of the .sek stay, without their geoms), the saved ones are
// made with no ode object yet: the ode world is empty afterwards
bool loadSim(engine::state::Reader& r, Pending& p, engine::state::Refusal& why);
// the ode world's hooks: a trimesh geom's mesh is its entity's place in the object list
ode::state::SaveHooks odeSaveHooks();
ode::state::LoadHooks odeLoadHooks();
// after the ode world's load: every entity gets its bodies, geoms and joints, the bodies their user data, the
// joints their feedback blocks
bool linkSim(const Pending& p, const ode::state::Tables& t, engine::state::Refusal& why);

// BLOOMOO_TRACEPHYS for riwc and ric: the simulation after a MOVEOBJECTS as one line (every body's bits hashed, the
// entities' collision lists); full: a line's worth per entity
std::string traceLine(bool full);

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::sekai::state
