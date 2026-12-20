#pragma once
// the nan an invalid operation leaves (0 / 0, inf - inf, 0 * inf, sqrt of a negative): the x87 and sse make the
// negative quiet nan 0xfff8000000000000 (msvcr80 prints it 1#IND), as the games' dlls had it; arm64 and wasm make
// the positive 0x7ff8000000000000. where a nan becomes visible (a script value, a save state, a trace line, a number
// printed) the host's fresh one is turned into the x87's: riwc's samochodzik has five bodies at nan from the first
// step, fff8 in the original under wine (Sekai.dll's MoveObjects probed), 7ff8 in the arm64 port. on an x86 host the
// sse's nan is the x87's already and nothing is turned (a 7ff8 there is a negated nan, as the x87 would have it)
#include <cstdint>
#include <cstring>

namespace bloomoo::engine {

#if defined(__aarch64__) || defined(__arm__) || defined(__wasm__)
inline double x87Nan(double v) {
    uint64_t u;
    std::memcpy(&u, &v, 8);
    if (u != 0x7ff8000000000000ull) return v;
    u = 0xfff8000000000000ull;
    std::memcpy(&v, &u, 8);
    return v;
}
inline float x87Nan(float v) {
    uint32_t u;
    std::memcpy(&u, &v, 4);
    if (u != 0x7fc00000u) return v;
    u = 0xffc00000u;
    std::memcpy(&v, &u, 4);
    return v;
}
#else
inline double x87Nan(double v) { return v; }
inline float x87Nan(float v) { return v; }
#endif

}  // namespace bloomoo::engine
