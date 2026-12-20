#pragma once
// a fingerprint of where the game is, for checks that two runs (or a run and a loaded state)
// are at the same point: nothing in it depends on where things sit in memory
#include <cstdint>
#include <string>

namespace bloomoo::gfx {
struct Surface;
}

namespace bloomoo::engine {

class Runtime;

// clock, passes, scenes, every object's name, type and value, the canvas list, the animation
// entries, the input state, the msvcrt seed and the mixer's voices
// withMixer false: the game alone, not the voices (the tas tools: the same with a sound device or none)
uint64_t stateHash(Runtime& rt, bool withMixer = true);
// what it hashes, readable (a failed check diffs two of these)
std::string stateText(Runtime& rt, bool withMixer = true);
// the composed picture
uint64_t screenHash(const gfx::Surface& s);

}
