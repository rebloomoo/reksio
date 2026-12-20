// port wave port-rikwa: RiKwA's static initializers (__xc_a), from the W decompiles
#include <doctest.h>

#include "engine/xversion_rikn_rikwa.h"

#include <memory>

using namespace bloomoo;

TEST_CASE("port-rikwa: CXVersion::current_version W 0x1018ec00 is {2, 1, 0, 9}") {
    std::unique_ptr<engine::XVersion> v(engine::initCurrentVersion());
    REQUIRE(v);
    CHECK(v->type == 2);
    CHECK(v->getMajor() == 1);
    CHECK(v->getMinor() == 0);
    CHECK(v->getBuild() == 9);
    // the CMC_Application ctor W 0x10037010 writes the BlooMooWeb registry for type 3 only
    CHECK(v->type != 3);
}
