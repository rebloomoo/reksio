// port wave 3: the dead export-only engine functions of the eighth reads in files, packs, text and
// containers, values; no script of RiKN or RiKwA reaches any of them. each case from the listings
#include <doctest.h>

#include "engine/memstorage.h"
#include "engine/xversion.h"
#include "objects/selfextract.h"

#include <cstdint>
#include <vector>

using namespace bloomoo;

TEST_CASE("CXVersion(a, b, c, d) N 0x101035e0, the getters and verify N 0x10103810") {
    engine::XVersion v(2, 3, 4, 5);
    CHECK(v.type == 2);
    CHECK(v.getMajor() == 3);
    CHECK(v.getMinor() == 4);
    CHECK(v.getBuild() == 5);
    // the other's type 0: always 1
    CHECK(v.verify({0, 9, 9, 9}));
    // a type of neither 1 nor the other's: 0
    CHECK_FALSE(v.verify({3, 1, 1, 1}));
    // type 1 takes any type; then the major, then the minor, the build never read
    engine::XVersion one(1, 3, 4, 0);
    CHECK(one.verify({7, 2, 9, 9}));
    CHECK_FALSE(one.verify({7, 4, 0, 0}));
    CHECK(one.verify({7, 3, 4, 99}));
    CHECK(one.verify({7, 3, 3, 0}));
    CHECK_FALSE(one.verify({7, 3, 5, 0}));
    // the same type passes the type test; signed compares
    CHECK(v.verify({2, -1, 0, 0}));
    CHECK_FALSE(engine::XVersion(2, -1, 0, 0).verify({2, 0, 0, 0}));
}

TEST_CASE("CSelfExtract() N 0x100d73c0 and CSelfExtractInfo::GetFileLength / GetCompressionLength N 0x100d8a80 / 0x100d8a90") {
    objects::SelfExtract s;
    CHECK(s.fileName().empty());
    CHECK(s.toc().empty());
    objects::SelfExtractInfo i;
    i.fileLength = 12;
    i.compressionLength = 7;
    CHECK(i.getFileLength() == 12);
    CHECK(i.getCompressionLength() == 7);
}
