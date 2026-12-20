// port wave port-rikwa: RiKwA's own CGraphicsObject statics (gfx/gobject_rikwa.h), from the W decompiles
#include <doctest.h>

#include "gfx/gobject_rikwa.h"

using namespace bloomoo;
using gfx::HeapPtr;

TEST_CASE("port-rikwa: __initialize_mmx_array W 0x100badf0 / __get / __done, the alpha in four words") {
    gfx::doneMmxArray();
    CHECK(gfx::getMmxArray() == nullptr);
    gfx::initializeMmxArray();
    HeapPtr t = gfx::getMmxArray();
    REQUIRE(t != nullptr);
    REQUIRE(t->bytes.size() == 0x800);
    for (int a : {0, 1, 7, 0x80, 0xf8, 0xff})
        for (int k = 0; k < 4; k++) CHECK(gfx::heapRd16(t, a * 8 + k * 2, "test") == a);
    // set already: the same block
    gfx::initializeMmxArray();
    CHECK(gfx::getMmxArray() == t);
    gfx::doneMmxArray();
    CHECK(gfx::getMmxArray() == nullptr);
    CHECK(!gfx::heapLive(t));
    gfx::doneMmxArray();
}

TEST_CASE("port-rikwa: ReleaseGraphics W 0x100bd1a0 frees the mul array and the mmx table") {
    gfx::mulArray() = gfx::heapNew(4, "test");
    HeapPtr m = gfx::mulArray();
    gfx::initializeMmxArray();
    HeapPtr t = gfx::getMmxArray();
    gfx::releaseGraphicsRikwa();
    CHECK(gfx::mulArray() == nullptr);
    CHECK(gfx::getMmxArray() == nullptr);
    CHECK(!gfx::heapLive(m));
    CHECK(!gfx::heapLive(t));
    // nothing set: nothing to do
    gfx::releaseGraphicsRikwa();
}

TEST_CASE("port-rikwa: __copy_alpha16 W 0x100b5090 multiplies by the mmx table's word (MOVD MM0, [table + a * 8])") {
    gfx::doneMmxArray();
    // no table yet: the first blend makes it, as an object's initialize would have
    uint16_t half = gfx::blendAlpha16Rikwa(0x0000, 0xffff, 0x80);
    REQUIRE(gfx::getMmxArray() != nullptr);
    CHECK(half == (uint16_t)(0x0f | 0x1f << 5 | 0x0f << 11));
    // the table, not the alpha, is what the blend reads
    gfx::heapWr16(gfx::getMmxArray(), 0x80 * 8, 0, "test");
    CHECK(gfx::blendAlpha16Rikwa(0x1234, 0xffff, 0x80) == 0x1234);
    gfx::doneMmxArray();
    gfx::initializeMmxArray();
    CHECK(gfx::blendAlpha16Rikwa(0x0000, 0xffff, 0x80) == half);
    // below 8 and from 0xf8 the table is not read
    CHECK(gfx::blendAlpha16Rikwa(0x1234, 0x4321, 7) == 0x1234);
    CHECK(gfx::blendAlpha16Rikwa(0x1234, 0x4321, 0xf8) == 0x4321);
}
