#pragma once
// the sums of Inertia.dll that can be pinned without an engine, addresses are Inertia.dll's
#include "objects/x87_math.h"

namespace bloomoo::objects {

// 0x10013dcb to 0x10013dd5: fld the remainder, fld 1/60, fcompp, test ah 0x41, jp to the end. ah & 0x41 has even parity
// when 1/60 is above the remainder and when they are unordered, so a nan ends the pass where !(rem < 1/60) would go on
inline bool inertiaStepDue(float remainder) { return 0.016666668f <= remainder; }

// 0x10009140 to 0x10009165: the sphere's mass matrix row, (m * 0.2f) * (a * a + b * b). every fmul and faddp rounds to the
// precision control, 53 bits or 24 when a script runs this from inside a step
inline float inertiaSphereRow(float m, float a, float b) {
    const double sum = x87::fadd(x87::fmul((double)a, (double)a), x87::fmul((double)b, (double)b));
    return (float)x87::fmul(x87::fmul((double)m, 0.20000000298023224), sum);
}

// 0x10007f4d to 0x10007f73: the box's, ((a * a + b * b) * m) / 12.0 under the same precision control
inline float inertiaBoxRow(float m, float a, float b) {
    const double sum = x87::fadd(x87::fmul((double)a, (double)a), x87::fmul((double)b, (double)b));
    return (float)x87::fdiv(x87::fmul(sum, (double)m), 12.0);
}

}
