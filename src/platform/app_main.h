#pragma once

namespace bloomoo::platform {

// what a run ends with when a save state was refused (--state-save, --state-load): something alive has no
// serializer yet, or any other refusal
constexpr int kStateExitNotSerialized = 3;
constexpr int kStateExitRefused = 4;


// parses the command line, creates the window and runs the game loop
int runMain(int argc, char** argv);

}
