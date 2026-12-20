#pragma once
// the compiler's 64 bit helpers linked into both bloomoo.dlls, where the port divides on the dll's behalf
#include <cstdint>

namespace bloomoo::objects {

// __alldiv N 0x1015b380 / W 0x1015bc20: each negative operand negated and counted (0x1015b38d, 0x1015b3a9), the
// unsigned quotient of the two magnitudes (a divisor high dword of 0: two DIVs at 0x1015b3cb; else both shifted right
// until the divisor fits, one DIV, the quotient one less when the product passes the dividend, 0x1015b3e7 to
// 0x1015b415), negated when exactly one was taken (0x1015b41a). that is truncation toward zero, but INT64_MIN / -1
// takes both signs off, 2^63 / 1, and gives INT64_MIN where a c++ division traps. a zero divisor faults in the DIV:
// every caller tests its divisor first
inline int64_t alldiv(int64_t a, int64_t b) {
    int neg = 0;
    uint64_t ua = (uint64_t)a, ub = (uint64_t)b;
    if (a < 0) neg++, ua = 0 - ua;
    if (b < 0) neg++, ub = 0 - ub;
    uint64_t q = ua / ub;
    if (neg == 1) q = 0 - q;
    return (int64_t)q;
}

}
