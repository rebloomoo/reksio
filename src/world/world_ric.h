#pragma once
// ric's World.dll (RiC-Patched/World.dll) where it differs from riwc's: runner_ric.cpp and world_ric.cpp
//
#include "world/world.h"

namespace bloomoo::riwc::world {

// ric's build: method table 0x10007710, dispatcher 0x10006fb0 (ids 1..0x49), SETACTIVE 0x1000dfb0, JOIN 0x1000e500
const Variant& variantRic();

}  // namespace bloomoo::riwc::world
