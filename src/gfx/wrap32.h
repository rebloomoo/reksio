#pragma once
// the dlls' 32 bit integer arithmetic, the same on every target (a long is 64 bits on macos and linux, 32 on
// wasm32 and windows): imul, add and sub wrap
#include <cstdint>

namespace bloomoo::wrap32 {

inline int32_t mul32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }
inline int32_t add32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
inline int32_t sub32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)b); }

// new[] of count elements of size bytes as vc8 emits it (mul, seto, neg, or): a size past 32 bits asks
// operator new for 0xffffffff bytes, which a 32 bit process never has
inline bool newArrayOverflows(uint32_t count, uint32_t size) { return (uint64_t)count * size > 0xffffffffu; }

// what a loop of rows, each a loop of columns, goes through (both tests signed: 0 < n). a count, not a product
// of the dll's
inline int64_t loopCount(int32_t rows, int32_t cols) { return rows > 0 && cols > 0 ? (int64_t)rows * cols : 0; }

}  // namespace bloomoo::wrap32
