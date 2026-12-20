#pragma once
// an ode world and its space as a part of a save state. ode has no ids: a body is
// its place in the world's body list, a joint its place in the world's joint list, a geom its place in the space's
// geom list, each counted from the head. those three orders, every body's joint node and geom lists, and the
// trimesh caches' entries are history (every list inserts at the head, the space moves a geom to the front when it
// turns dirty) and are stored and put back as they were. a load makes every object in an empty world and space;
// what an owner hangs on them (user data, feedback blocks, the trimesh data) it gives through the hooks and takes
// from the tables
#include "sekai/num.h"
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/state/bytes.h"
#include "ode/ode.h"

namespace bloomoo::riwc::ode::state {
BLOOMOO_NUM_BEGIN

constexpr uint32_t kWorldVersion = 1;

// every object of a world and a space under its id
struct Tables {
    std::vector<S_body250*> bodies;
    std::vector<S_geom68*> geoms;
    std::vector<S_joint38*> joints;
    // a load's: whether the saved joint had a feedback block (the owner attaches its own again)
    std::vector<uint8_t> feedback;
    // a load's: what the owner said of each trimesh geom at the save (meshOf), 0 for the others
    std::vector<uint32_t> meshRef;
    std::unordered_map<const S_body250*, int32_t> bodyId;
    std::unordered_map<const S_geom68*, int32_t> geomId;
    std::unordered_map<const S_joint38*, int32_t> jointId;
    int32_t idOf(const S_body250* b) const;
    int32_t idOf(const S_geom68* g) const;
    int32_t idOf(const S_joint38* j) const;
};

// the lists walked from their heads. false with why when the world is no save point (a collide or a step under
// way, a contact joint alive) or holds what no game makes (another joint or geom class, a geom outside the space)
bool tablesOf(S_world40* w, S_space80* s, Tables& out, std::string& why);

struct SaveHooks {
    // the owner's name of a trimesh geom's mesh (the load's mesh() gets it back)
    std::function<uint32_t(const S_geom68*)> meshOf;
};
struct LoadHooks {
    // the trimesh data of a saved trimesh geom, built by the owner from the same triangles; null refuses
    std::function<S_tridata30*(uint32_t ref)> mesh;
    // leaves the trimesh caches empty (the measurement of a cold cache against the saved warm one)
    bool coldCaches = false;
};

bool saveWorld(engine::state::Writer& w, S_world40* world, S_space80* space, const SaveHooks& hooks, std::string& why);
// world and space: new and empty. every object is made, written and linked in the saved orders
bool loadWorld(engine::state::Reader& r, S_world40* world, S_space80* space, const LoadHooks& hooks, Tables& out,
               std::string& why);

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::ode::state
