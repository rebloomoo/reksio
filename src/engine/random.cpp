#include "engine/random.h"

#include "engine/anim.h"
#include "engine/game.h"
#include "engine/timers.h"
#include "engine/rvecstatics.h"
#include "engine/state/registry.h"

#include "objects/behaviour.h"
#include "objects/sequence.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#elif defined(__APPLE__)
#include <mach/mach_time.h>
#elif defined(_WIN32)
#include <windows.h>
#else
#include <time.h>
#endif

namespace bloomoo::engine {

// tests: a fixed stand-in for the counter (seedRandom), so that runs replay
static bool gTestCounter = false;
static bool gFixedCounter = false;
static uint64_t gTestState = 0;

// splitmix64 step of the test stand-in, or the fixed value fixCounter gave
static uint64_t testNext() {
    if (gFixedCounter) return gTestState;
    uint64_t z = (gTestState += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

// the owner's decision: a high resolution counter of the platform in rdtsc's place. the dll keeps
// edx:eax of rdtsc and uses eax, the low 32 bits; the callers below do the same with this
uint64_t hiresCounter() {
    if (gTestCounter) return testNext();
#if defined(__EMSCRIPTEN__)
    // performance.now(): milliseconds as a double with sub-millisecond steps, taken as nanoseconds
    return (uint64_t)(emscripten_get_now() * 1000000.0);
#elif defined(__APPLE__)
    return mach_absolute_time();
#elif defined(_WIN32)
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (uint64_t)c.QuadPart;
#else
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
#endif
}

void seedRandom(uint32_t seed) {
    gTestCounter = true;
    gFixedCounter = false;
    gTestState = seed;
    objects::seedCrtRand(seed);
}

void platformCounter() {
    gTestCounter = false;
    gTestState = 0;
    gFixedCounter = false;
}

void fixCounter(uint64_t value) {
    gTestCounter = true;
    gFixedCounter = true;
    gTestState = value;
}

static int gPinMode = 0;
static uint32_t gPinSeed = 0;
static uint32_t (*gPinTime)() = nullptr;

void pinRandom(int mode, uint32_t seed, uint32_t (*time)()) {
    gPinMode = mode;
    gPinSeed = seed;
    gPinTime = time;
    if (mode == 2) {
        gTestCounter = true;
        gFixedCounter = false;
        gTestState = seed;
    } else if (mode == 0) {
        platformCounter();
    } else {
        gTestCounter = false;
    }
}

int pinnedRandom() { return gPinMode; }

bool fixedRandom() {
    static const bool on = std::getenv("BLOOMOO_FIXEDRANDOM") != nullptr;
    return on || gPinMode == 1;
}

// srand(time(0)) of the variables' RANDOM (body 0x1009b3d0); BLOOMOO_FIXEDRANDOM: srand(0) (the
// traced original gets the same with patch_dll.py --fixed-random)
void srandTime() {
    if (gPinMode == 2) return objects::seedCrtRand(gPinTime ? gPinTime() : gPinSeed);
    objects::seedCrtRand(fixedRandom() ? 0u : (uint32_t)std::time(nullptr));
}
// srand(GetTickCount()) of the CWindow ctor (body 0x101026c0, 0x1010283d)
void srandTicks(uint32_t ticks) { objects::seedCrtRand(gPinMode == 2 ? gPinSeed : fixedRandom() ? 0u : ticks); }

uint64_t peekRandom() { return gTestCounter ? gTestState : 0; }

// riu: GetTickCount in rdtsc's place (randomClock: the engine's clock, at Win32 GetTickCount's step)
static const Clock* gRandomClock = nullptr;
void randomClock(const Clock* c) { gRandomClock = c; }

// the counter half: rdtsc (N 0x100fb4f6, 0x100fb535, 0x100fb5a6), then SHR EAX, 0x1 on its low dword.
// BLOOMOO_FIXEDRANDOM makes it 0, as patch_dll.py --fixed-random does to the dll
static uint32_t counterHalf() {
    // riu 0x10088a60 / 0x10088a80: CALL GetTickCount, its value added as it is
    if (engine::game().randomTickCount) {
        if (fixedRandom() || !gRandomClock) return 0u;
        return animTickRiwc(gRandomClock->now());
    }
    uint32_t low = (uint32_t)hiresCounter();
    return fixedRandom() ? 0u : low >> 1;
}

// CDQ, IDIV n: the remainder of the sum read as int. n == 0 faults (#DE), and so does n == -1 with
// a sum of 0x80000000 (the quotient 2^31 does not fit): a crash in the dll. rand() + (counter >> 1)
// reaches it, at most 0x7fff + 0x7fffffff. the guard answers 0 (for -1 the remainder the division
// would have), strict stops
static int idivRemainder(uint32_t sum, int n, const char* fn) {
    int s = (int)sum;
    if (n == 0 || (n == -1 && s == INT32_MIN)) {
        if (objects::guardsOn()) return 0;
        objects::strictCrash(fn);
    }
    return s % n;
}

// CXRandom::random(int) N 0x100fb4f0 / W 0x100fbd40 (thunk 0x10006b22): RDTSC first, then
// n == 0 returns 0 without a rand(); else rand() (CALL [0x10540c6c]), ADD EAX, ESI (the counter
// half), CDQ, IDIV EDI
int random(int n) {
    uint32_t t = counterHalf();
    // riu 0x10088a60 has no zero test: % 0 faults (idivRemainder)
    if (n == 0 && !engine::game().randomTickCount) return 0;
    uint32_t r = (uint32_t)objects::crtRand();
    return idivRemainder(r + t, n, "CXRandom::random 0x100fb4f0 (idiv)");
}

// CXRandom::random(int, int) N 0x100fb530 / W 0x100fbd80 (thunk 0x10002dd8): RDTSC, rand(), ADD,
// CDQ, IDIV [n], ADD EAX, min. no zero check: % 0 kills the dll
int random(int min, int n) {
    uint32_t t = counterHalf();
    uint32_t r = (uint32_t)objects::crtRand();
    return idivRemainder(r + t, n, "CXRandom::random 0x100fb530 (idiv)") + min;
}

// the static buffer the dll returns (N 0x10467d20, W 0x10465d28, WC 0x10330a20, ric 0x103204a8). the xrefs put the
// next static 1200 ints on in N / W (0x10468fe0 / 0x10466fe8) and 1000 in riwc (0x103319c0) and ric (0x10321448);
// the 10000 test of N / W / WC lets the write run on over the statics after it all the same. the port keeps 10000
// slots here, so the values come back as the dll reads them; the statics past the buffer go to engine/rvecstatics.h
static int buffer_[10000];

// the buffer as the dll reads it back: past randomVectorBuffer the statics, as the block holds them now (a static the
// dll's code wrote since is its own value, which the port keeps only where rvecstatics.h models it: the last value
// random_vector put there stands in)
static std::vector<int> readBack(int count) {
    std::vector<int> v(buffer_, buffer_ + count);
    const int cap = engine::game().randomVectorBuffer;
    if (cap)
        for (int i = cap; i < count; i++)
            if (rvec::written(i)) v[(size_t)i] = rvec::value(i);
    return v;
}

// CXRandom::random_vector N 0x100fb560 / W 0x100fbdb0 (thunk 0x100027ac) / WC 0x100cf0b0 / ric 0x100c60c0
std::vector<int> randomVector(int min, int n, int count, bool unique) {
    if (count == 0) count = n - min;
    // ric 0x100c60c0 has no such test. slot randomVectorBuffer on lands on the statics after the buffer
    // (rvecstatics.h), slot randomVectorFaultAt is the first word of a read-only page
    const int cap = engine::game().randomVectorBuffer;
    if (!engine::game().randomVectorNoArgTest && count > 10000) {
        // too many: "Arguments error" and the buffer as the last call left it
        return readBack(10000);
    }
    if (count > 0 && n == 0) {
        if (objects::guardsOn()) return {};
        objects::strictCrash("CXRandom::random_vector 0x100fb560 (idiv)");
    }
    // the write of this slot faults (ric .rsrc 0x10322000, riwc .reloc 0x10332000): strict stops there, the guard
    // stops the write there
    if (const int fault = engine::game().randomVectorFaultAt; fault && count > fault) {
        if (!objects::guardsOn())
            objects::strictCrash("CXRandom::random_vector (a write into the read-only page after .data)");
        count = fault;
    }
    // ric with the guard past the fault: no more than the port's buffer holds
    if (count > 10000) count = 10000;
    for (int i = 0; i < count; i++) {
        // unique: rerolled until no earlier slot holds it, for ever when the span is too small
        long tries = 0;
        for (;;) {
            uint32_t t = counterHalf();
            uint32_t r = (uint32_t)objects::crtRand();
            int x = idivRemainder(r + t, n, "CXRandom::random_vector 0x100fb560 (idiv)") + min;
            buffer_[i] = x;
            if (cap && i >= cap) rvec::write(i, x);
            if (!unique) break;
            bool dup = false;
            for (int j = 0; j < i; j++)
                if (buffer_[j] == x) {
                    dup = true;
                    break;
                }
            if (!dup) break;
            if (objects::guardsOn() && ++tries > 100000) break;
        }
    }
    if (count < 0) return {};
    return readBack(count);
}

// RAND, version 1: the crt's state, rand()'s draw count (the traces' "rnd" lines go by it), the counter stand-in
// (what stands for rdtsc on a real run is the machine's, no state) and random_vector's buffer as runs of equal values.
// the statics past the buffer that random_vector wrote (rvecstatics.h) have no serializer yet
void saveRandomState(state::SaveCtx& c, state::Writer& w) {
    w.u32(objects::crtSeed());
    w.u64(objects::crtDraws());
    w.flag(gTestCounter);
    w.flag(gFixedCounter);
    w.u64(gTestState);
    std::vector<std::pair<int32_t, uint32_t>> runs;
    for (int v : buffer_) {
        if (!runs.empty() && runs.back().first == v) runs.back().second++;
        else runs.push_back({v, 1});
    }
    w.u32((uint32_t)runs.size());
    for (auto& [v, n] : runs) {
        w.i32(v);
        w.u32(n);
    }
    if (rvec::anyWritten()) c.notSerialized("random_vector's writes past its buffer (rvecstatics.h)");
}

void loadRandomState(state::LoadCtx& c, state::Reader& r) {
    uint32_t seed = r.u32();
    uint64_t draws = r.u64();
    bool test = r.flag(), fixed = r.flag();
    uint64_t st = r.u64();
    uint32_t runs = r.u32();
    std::vector<int> buf;
    for (uint32_t i = 0; i < runs && !r.bad; i++) {
        int32_t v = r.i32();
        uint32_t n = r.u32();
        if (n > 10000 - buf.size()) {
            r.bad = true;
            break;
        }
        buf.insert(buf.end(), n, v);
    }
    if (r.bad || buf.size() != 10000) {
        r.bad = true;
        return;
    }
    if (rvec::anyWritten()) c.notSerialized("random_vector's writes past its buffer (rvecstatics.h)");
    objects::seedCrtRand(seed);
    objects::setCrtDraws(draws);
    gTestCounter = test;
    gFixedCounter = fixed;
    gTestState = st;
    std::copy(buf.begin(), buf.end(), buffer_);
}

}

namespace bloomoo::engine::state {
void registerRandomState(Registry& reg) {
    SectionIo s;
    s.tag = kRand;
    s.save = saveRandomState;
    s.load = loadRandomState;
    reg.section(std::move(s));
}
}
