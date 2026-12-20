#pragma once
// what a SEQUENCE's tree has that other parts of a save state point at (engine/state/registry.h): its nodes, which
// have no script name, and the animations they play.
//
// a node is "Q:PATH:T:I": the SEQUENCE object's path, its tree (0 the one it holds, 1.. the ones an init loaded over,
// Sequence::leaked_) and the node's place in that tree's pool (the order of the .seq's TYPE lines; node names
// repeat). a node is an observer of an animation (a SPEAKING or SIMPLE node while it plays), a key of a scene
// ANIMO's addSeq list, a listener of a sound, and a group is a playable of the animation manager: each of those
// lists is its owner's state and names the node with these
#include "engine/state/registry.h"
#include "objects/sequence.h"

namespace bloomoo::engine::state {

std::string seqNodeName(Ctx& c, const objects::SeqNode* n);
// "" is null; a name with no node is not yet serialized
objects::SeqNode* seqNodeNamed(LoadCtx& c, const std::string& name);
// the node a key of an observer or notifier list is, "" when it is none
std::string seqNodeNameOfKey(Ctx& c, const void* key);
// for a node name in an animation's observer list: the key and the function the node gives that animation. false
// when the name is no node that observes animations
bool seqAnimoObserver(LoadCtx& c, const std::string& name, objects::Animo& a, const void*& key, std::function<void(int)>& fn);
// a group as the animation manager's playable, "" when the playable is no group
std::string seqPlayableName(Ctx& c, const engine::Playable* p);
engine::Playable* seqPlayableNamed(LoadCtx& c, const std::string& name);

// an animation as the trees hold it: "O:PATH" a script object (a scene ANIMO, or the player of one), "L:PATH" the player
// a LOAD of the ANIMO at PATH made (objects/gfx_state.h), "R:FILE" a file animation of the unit's resources, "" null.
// a tree's node gets its animations in the LINK step: an "L:" one is made by its holder's record
std::string animoRef(Ctx& c, const objects::Animo* a);
objects::Animo* animoByRef(LoadCtx& c, const std::string& ref);

// the fields of an animation that is no script object (a tree's file animation, kept by the unit's resources): the
// ANIMO part sets how they are written; until then a state with one refuses. the UNIT section stores a block per
// such animation
struct PlainAnimoIo {
    uint32_t version = 0;
    std::function<void(SaveCtx&, Writer&, const objects::Animo&)> save;
    std::function<void(LoadCtx&, Reader&, objects::Animo&)> load;
};
void setPlainAnimoIo(PlainAnimoIo io);

}
