#include "sekai/host.h"
#include "engine/crt.h"

#include <chrono>
#include <cstdlib>

namespace bloomoo::riwc::sekai {

namespace {
class SystemClock : public Clock {
public:
    bool queryPerformanceFrequency(int64_t* f) override {
        *f = 1000000000;
        return true;
    }
    void queryPerformanceCounter(int64_t* c) override {
        *c = (int64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(
                 std::chrono::steady_clock::now().time_since_epoch())
                 .count();
    }
    uint32_t timeGetTime() override {
        return (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    }
};

void boxToStderr(const char* text, const char* caption) { std::fprintf(stderr, "%s: %s\n", caption, text); }
}

std::FILE* openRb(const char* path) { return std::fopen(path, "rb"); }

Clock& systemClock() {
    static SystemClock c;
    return c;
}
Clock*& timeSource() {
    static Clock* c = &systemClock();
    return c;
}
OpenFile& openFile() {
    static OpenFile f = openRb;
    return f;
}
MessageBox& messageBox() {
    static MessageBox m = boxToStderr;
    return m;
}
Atoi& crtAtoi() {
    static Atoi a = engine::crtMsvcrtXp.atoi;
    return a;
}
Atof& crtAtof() {
    static Atof a = engine::crtMsvcrtXp.atof;
    return a;
}

void crash(const char* dllFunction) {
    std::fprintf(stderr, "sekai: the original faults in %s here\n", dllFunction);
    std::abort();
}

}
