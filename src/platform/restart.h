#pragma once
// a game that starts again in the same process (the game options box's load of saves, gamebox.h): the original is a
// new process then, every global of its exe and dlls as the loader leaves them. what of ours outlives a game run is set
// back here, in one place, so the run after it is a fresh start (tests/shell/restart_same_test.sh compares the two
// traces). each line names what it resets and why it lives on
namespace bloomoo::platform {

void resetForRestart();

}
