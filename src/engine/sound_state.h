#pragma once
// the sound players (CSound4) in a save state (engine/state/registry.h): the SNDP section, and how the other parts
// point at a player or are pointed at by one.
//
// a player has no script name, so it is named by who holds it, the same way at a save and after a start:
//   R:FILE      the unit's resources hold it under that name (a scene SOUND's, a tree's wav)
//   Q:PATH:T:I  the tree T of the SEQUENCE PATH holds it (its I-th resource), and the resources do not
//   O:PATH      the SOUND object of that path holds it and nobody above does
//   NAME/K      the K-th CSound4 of the CRandomizedSound NAME
// anything else that makes players (an ANIMO's frame sounds, its stream, a unit's own) adds a namer for them. the
// first name a player gets is its name. SNDP lists the manager's players in the manager's order, then the named ones
// outside it; a player's place in that list is its id, and the name is what other parts write (playerName), since
// they load before SNDP does
#include "engine/sound.h"
#include "engine/state/registry.h"

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace bloomoo::engine::state {

struct PlayerNames {
    std::vector<std::pair<std::string, SoundPlayer*>> list;  // in the order named
    std::unordered_map<const SoundPlayer*, std::string> names;
    std::unordered_map<std::string, SoundPlayer*> byName;
    // nothing for a player that has a name; a name another player has gets "#2", "#3"
    void add(SoundPlayer* p, const std::string& name);
};
// called for every save and load, in the order added
void addPlayerNamer(std::function<void(Ctx&, PlayerNames&)> namer);

// "" for null; a player nobody names, or one that is gone, is not yet serialized
std::string playerName(Ctx& c, const SoundPlayer* p);
// "" is null. a name the started game has no player for is tried once more after the names are made again (a
// part that makes players in its load); still none: not yet serialized
SoundPlayer* playerNamed(LoadCtx& c, const std::string& name);
// the names are made again at the next question (after a part made or dropped players)
void forgetPlayerNames(Ctx& c);

// who listens to a player (CPlayable's notifier list): each kind of owner says its key's name, and for a name its
// key and the function it gives the player. SNDP stores the list as names in order and puts it back in that order,
// with the started game's own function where the owner listened then
struct NotifierKind {
    // "" when the key is not of this kind
    std::function<std::string(Ctx&, const void* key)> nameOf;
    // false when the name is not of this kind
    std::function<bool(LoadCtx&, const std::string& name, SoundPlayer& p, const void*& key, std::function<void(int)>& fn)> resolve;
};
void addNotifierKind(NotifierKind k);

}
