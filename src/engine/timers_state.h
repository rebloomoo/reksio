#pragma once
// TIMR of a save state: names for the timer entries whose owner is no script object
#include "engine/state/registry.h"

namespace bloomoo::engine::state {

// an owner that keeps an entry in the timer list under an id of its own (a FILTER's CGraphDynamicFilterIfc) names
// it: "" for an id that is not its own. the entry is then matched by that name, not by its place among the unnamed
void timerOwnerNames(std::function<std::string(Ctx&, const void* id)> name);

}
