#pragma once
// the sound's part of a save state (section "audio"): what plays and where,
// to the frame, in a versioned byte form that holds no sound data, only the files' names:
//   - the mixer: every voice by its id (the SOUND objects, sequences, talks and animation frame sounds hold these
//     ids, and their finish signals come from the voice's end, so a voice put back under its id finishes and
//     signals as it would have), its file, place, step, loop, pause, wraps, volume, pan, its place sped up, the next
//     id and the grain phase
//   - the music: the unit's name (CUnit6 +0x98, risp's +0xe4: Engine::lastMusic), CMusic's file (+0x18), and the
//     stream (MusicStream::State: the ring's counters and flags, the 50 ms timer's start and next tick on the game
//     clock, volume, pan and rate, its voice, the ring's file frames as runs)
// restore stops everything first, then makes the stream again from its file (no call into the game), fills its
// ring from the frames saved, and puts every voice back under its id, so what is heard goes on from the saved frame.
// the game clock, the objects and the timers are other parts of the state; restore goes after them
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::engine {

class Engine;

struct AudioState {
    // 1: the first form
    static constexpr uint32_t kVersion = 1;
    static std::vector<uint8_t> save(Engine& e);
    // false (and why) for a state it cannot put back: another form, a file the game data lacks or whose length,
    // rate or channels differ, a ring that does not fit the file. nothing is changed then. changedData (the game
    // data is not the state's: such a state loads, no warning): a voice of a sound the data lacks or
    // has otherwise now is left out, the music too when its file is gone or does not fit (with its ring's voices)
    static bool restore(Engine& e, const std::vector<uint8_t>& bytes, std::string* why = nullptr, bool changedData = false);
};

}
