#pragma once
// the animo group's part of risp's GameProfile (game_animo_risp.cpp; applyRispAnimo is declared in engine/game.h)
#include <string>

namespace bloomoo::engine {

// the ANIMO method names CMC_Animo_Runner::run 0x100266e0 of risp does not compare: they fall through to
// CMC_Runner::run 0x10037f60 (send / addToGroup / addToArray only). for risp's runnerLacks (risp-scene's)
bool animoLacksRisp(const std::string& m);

}
