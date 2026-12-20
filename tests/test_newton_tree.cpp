// the wall of RTYPE's WORLD.INE against what Newton.dll builds, dumped under wine at 0x10022a90
#include <doctest.h>

#include "objects/newton_rikwa.h"

#include <cstdint>
#include <cstring>
#include <vector>

using namespace bloomoo::objects::newton;

static float fl(uint32_t u) {
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}
static uint32_t bits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

TEST_CASE("the WORLD.INE wall is the one the dll builds, bit for bit") {
    World w;
    const uint32_t pts[] = {0xc07f6074, 0xc02b394f, 0x407ac19e, 0xc02ba661, 0x407aa9f3, 0x400e425a, 0xc07ad9e1, 0x400e36a9, 0xc07ae590, 0xc032f6c7};
    std::vector<float> xy;
    for (uint32_t p : pts) xy.push_back(fl(p));
    w.createTree(xy);

    const uint32_t verts[] = {0xc07f6074, 0xc02b394f, 0xbf800000, 0xc07f6074, 0xc02b394f, 0x3f800000, 0xc07ae590, 0xc032f6c7, 0x3f800000, 0xc07ae590,
                              0xc032f6c7, 0xbf800000, 0xc07ad9e1, 0x400e36a9, 0x3f800000, 0xc07ad9e1, 0x400e36a9, 0xbf800000, 0x407aa9f3, 0x400e425a,
                              0x3f800000, 0x407aa9f3, 0x400e425a, 0xbf800000, 0x407ac19e, 0xc02ba661, 0x3f800000, 0x407ac19e, 0xc02ba661, 0xbf800000};
    REQUIRE(w.treeVertices().size() == 30);
    for (size_t i = 0; i < 30; i++) CHECK(bits(w.treeVertices()[i]) == verts[i]);

    // the dll's index list is 1 0 1 8 9  1 2 3 5 4  1 4 5 7 6  1 6 7 9 8, its leaves in walking order 6 1 11 16
    const std::vector<int> faces = {2, 3, 5, 4, 0, 1, 8, 9, 4, 5, 7, 6, 6, 7, 9, 8};
    CHECK(w.treeFaces() == faces);

    const uint32_t nodes[3][6] = {{0xc083b03a, 0xc03af6c7, 0xbf900000, 0x408160cf, 0x4016425a, 0x3f900000},
                                  {0xc083b03a, 0xc033a661, 0xbf900000, 0x408160cf, 0x4016425a, 0x3f900000},
                                  {0xc0816cf0, 0xc033a661, 0xbf900000, 0x408160cf, 0x4016425a, 0x3f900000}};
    REQUIRE(w.treeNodes().size() == 3);
    for (int n = 0; n < 3; n++)
        for (int k = 0; k < 3; k++) {
            CHECK(bits(w.treeNodes()[(size_t)n].min[k]) == nodes[n][k]);
            CHECK(bits(w.treeNodes()[(size_t)n].max[k]) == nodes[n][k + 3]);
        }

    // a box over everything comes back in the walk's order
    const float lo[3] = {-9, -9, -9}, hi[3] = {9, 9, 9};
    CHECK(w.queryTree(lo, hi) == std::vector<int>{0, 1, 2, 3});
}

TEST_CASE("the licence string hashes to what the dll checks") {
    CHECK(licenceHashOfText() == 0x39540166u);
    CHECK(licenceHash(nullptr) == 0u);
}

TEST_CASE("newton box: half edges as 0x10028520 builds them through 0x10044290") {
    // the six faces given at 0x1002887d to 0x100288d0, worked by hand from 0x10044290: an edge's key is (vertex << 32) +
    // previous vertex, the map's order numbers them, its vertex is the previous one, twin and next by key. not from the dll
    const int want[24][3] = {
        {1, 3, 12}, {2, 6, 3}, {4, 12, 6}, {0, 0, 9}, {3, 9, 15}, {5, 15, 0},
        {0, 1, 18}, {3, 10, 1}, {6, 18, 10}, {1, 4, 7}, {2, 7, 21}, {7, 21, 4},
        {0, 2, 16}, {5, 16, 19}, {6, 19, 2}, {1, 5, 22}, {4, 13, 5}, {7, 22, 13},
        {2, 8, 14}, {4, 14, 23}, {7, 23, 8}, {3, 11, 20}, {5, 17, 11}, {6, 20, 17}};
    for (int i = 0; i < 24; i++) {
        const BoxEdgeRow r = boxEdgeRow(i);
        CHECK(r.vert == want[i][0]);
        CHECK(r.twin == want[i][1]);
        CHECK(r.next == want[i][2]);
    }
}
