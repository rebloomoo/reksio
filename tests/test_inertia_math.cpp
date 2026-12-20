// branches of Inertia.dll that no recording reaches. the expected values are read from the listing, none of this
// was compared with the dll
#include <doctest.h>

#include "objects/inertia_math.h"

#include <limits>

using namespace bloomoo::objects;

TEST_CASE("0x10013dd5: the tick's loop runs at 1/60 and above and leaves on a nan") {
    CHECK(inertiaStepDue(0.016666668f));
    CHECK(inertiaStepDue(1.0f));
    CHECK_FALSE(inertiaStepDue(0.016666666f));
    CHECK_FALSE(inertiaStepDue(std::numeric_limits<float>::quiet_NaN()));
}

namespace {
struct AtStep {
    AtStep() { x87::inStep = true; }
    ~AtStep() { x87::inStep = false; }
};
}

TEST_CASE("0x10009165: the sphere's row rounds each operation to the precision control") {
    const float m = 5.3f, a = 0.1f, b = 0.17f;
    const double c = (double)m * 0.20000000298023224;
    CHECK(inertiaSphereRow(m, a, b) == (float)(c * ((double)a * (double)a + (double)b * (double)b)));
    AtStep at;
    volatile float aa = a * a, bb = b * b, sum = aa + bb, mc = m * 0.2f, row = mc * sum;
    CHECK(inertiaSphereRow(m, a, b) == row);
}

TEST_CASE("0x10007f73: the box's row rounds each operation to the precision control") {
    const float m = 5.3f, a = 0.1f, b = 0.17f;
    CHECK(inertiaBoxRow(m, a, b) == (float)(((double)a * (double)a + (double)b * (double)b) * (double)m / 12.0));
    AtStep at;
    volatile float aa = a * a, bb = b * b, sum = aa + bb, p = sum * m, row = p / 12.0f;
    CHECK(inertiaBoxRow(m, a, b) == row);
}
