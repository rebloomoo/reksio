#pragma once
// a digest of msvcr80's sin and cos over a sweep, the same on native and on wasm (tests/test_msvcr80_sincos.cpp and
// tests/web/newton_replay_main.cpp). the value is the port's own, kept as a regression value, not one from the dll
#include "objects/msvcr80_sincos.h"

namespace bloomoo::objects::msvcr80 {
inline constexpr uint64_t kSweepDigest = 0xaeacf7bdcc437a9eull;
inline uint64_t sweepDigest() {
    uint64_t h = 0xcbf29ce484222325ull;
    const auto mix = [&](double v) {
        const uint64_t b = bits(v);
        for (int i = 0; i < 8; i++) {
            h ^= (b >> (i * 8)) & 255;
            h *= 0x100000001b3ull;
        }
    };
    for (int i = -200000; i <= 200000; i++) {
        const double x = i * 0.00137;
        mix(fstDouble(sinEntry(x, 0x1f80, 0x27f)));
        mix(fstDouble(cosEntry(x, 0x9f80, 0x7f)));
        // the small ones, by the exponent, and past the core's range
        const double tiny = real(((uint64_t)((i + 200000) % 2047) << 52) | (uint64_t)(i + 200000) * 0x9e3779b97f4aull);
        mix(fstDouble(sinEntry(tiny, 0x9f80, 0x7f)));
        mix(fstDouble(cosEntry(tiny, 0x1f80, 0x27f)));
    }
    return h;
}
}  // namespace bloomoo::objects::msvcr80
