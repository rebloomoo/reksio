#pragma once
// a newton::World in a save state (newton_state_rikwa.cpp has the layout). the world is made from the bytes, not
// stepped to them: bodies in their slots, joints on their rings, contact points, the grid's chunks, in stored order
#include "engine/state/bytes.h"
#include "objects/newton_rikwa.h"

#include <functional>
#include <string>

namespace bloomoo::objects::newton {

inline constexpr uint32_t kWorldStateVersion = 1;

// "" at a place a world can be saved at, else why not: a step under way, joints or bodies waiting for their end,
// a body its owner let go of
std::string worldBusy(const World& w);
// userIndex: a body's user as a number (-1 for null); "" or what the world holds that has no form
std::string saveWorld(engine::state::Writer& w, const World& world, const std::function<int32_t(const void*)>& userIndex);
// over a world as its constructor left it (what it holds is dropped first). "" or why the bytes are not this
// build's world
std::string loadWorld(engine::state::Reader& r, World& world, const std::function<void*(int32_t)>& userOf);
// the body of a slot, null for a free one
Body* bodyAtSlot(World& w, int slot);
int slotCount(const World& w);

}
