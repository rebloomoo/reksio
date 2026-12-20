#pragma once
// CXRandom: (rand() + (low dword of rdtsc >> 1)) % n read as int. rand() is the game's crt (crt.h),
// the platform's high resolution counter stands in for rdtsc (the owner's decision)
#include <cstdint>
#include <vector>

namespace bloomoo::engine {

// CXRandom::random(int) N 0x100fb4f0: [0, n) for n > 0, 0 when n == 0
int random(int n);
// CXRandom::random(int, int) N 0x100fb530: min + [0, n), the second argument is a span
int random(int min, int n);
// CXRandom::random_vector N 0x100fb560: count values of min + [0, n) in a static 10000 slot
// buffer, rerolling duplicates when unique. count 0 means n - min; more than 10000 leaves the
// buffer as it was and returns all of it
std::vector<int> randomVector(int min, int n, int count, bool unique);

class Clock;
// riu's CXRandom reads GetTickCount: the engine's clock (Engine sets it, null for none)
void randomClock(const Clock* c);
// the counter in rdtsc's place: mach_absolute_time (mac), performance.now in ns (web),
// QueryPerformanceCounter (windows), clock_gettime(CLOCK_MONOTONIC_RAW) in ns elsewhere
uint64_t hiresCounter();

// tests: srand(seed) and a fixed stand-in for the counter from then on, so that runs replay
void seedRandom(uint32_t seed);
// tests: back to the platform's counter
void platformCounter();
// tests: the counter reads this value every time
void fixCounter(uint64_t value);
// BLOOMOO_FIXEDRANDOM: no counter half and srand(0) wherever the dll seeds (trace diffs)
bool fixedRandom();
// the dll's srand points: time(0) (the variables' RANDOM) and GetTickCount (CWindow)
void srandTime();
void srandTicks(uint32_t ticks);
// the tas tools (platform/tas.h) pin every source the game's randomness has: mode 0 off; 1 fixed (BLOOMOO_FIXEDRANDOM's
// way: srand(0) at every seeding, no counter half; the wine compares'); 2 seeded: srand(GetTickCount) takes `seed`,
// srand(time(0)) the movie's time (`time`), the counter half seedRandom's stand-in from `seed` (a state keeps it)
void pinRandom(int mode, uint32_t seed, uint32_t (*time)() = nullptr);
int pinnedRandom();
// the counter stand-in's state for the state checks; 0 on the real counter, which has none
uint64_t peekRandom();

namespace state {
struct Writer;
struct Reader;
struct SaveCtx;
struct LoadCtx;
}
// a save state's RAND part (state/registry.h): the crt's seed, the counter stand-in, random_vector's buffer
void saveRandomState(state::SaveCtx& c, state::Writer& w);
void loadRandomState(state::LoadCtx& c, state::Reader& r);

}
