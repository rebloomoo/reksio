#pragma once
// BLOOMOO_PERF: where the time of a slow frame went (loads, decodes, scripts)
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>

namespace bloomoo::engine {

struct PerfBucket {
    const char* name;
    double ms = 0;
    int count = 0;
};

enum PerfKind { PerfRead, PerfAnnParse, PerfDecode, PerfSound, PerfImg, PerfCnv, PerfCreate, PerfInit, PerfRender, PerfTimers, PerfAnims, PerfSounds, PerfInput, PerfScenes, PerfUnload, PerfInitBeh, PerfKinds };
PerfBucket* perfBuckets();

class PerfScope {
public:
    explicit PerfScope(PerfKind k) : k_(k), t0_(std::chrono::steady_clock::now()) {}
    ~PerfScope() {
        auto& b = perfBuckets()[k_];
        b.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0_).count();
        b.count++;
    }

private:
    PerfKind k_;
    std::chrono::steady_clock::time_point t0_;
};

// self time per script method call (object^METHOD), for slow frames
void perfMethod(const std::string& key, double ms);
// prints and clears the buckets
void perfReport(double frameMs);
void perfClear();

// the cycle timer N 0x100924d0 / W 0x10092960 (N and W the same code): rdtsc, fn(arg), rdtsc,
// the difference as 64 bits (the high half through __allmul). the port's counter is the steady
// clock's tick (the time stamp counter's rate is the machine's anyway). unreachable in
// RiKN/RiKwA: no reference at all
inline int64_t cyclesOf(void (*fn)(void*), void* arg) {
    int64_t a = std::chrono::steady_clock::now().time_since_epoch().count();
    fn(arg);
    int64_t b = std::chrono::steady_clock::now().time_since_epoch().count();
    return b - a;
}

}
