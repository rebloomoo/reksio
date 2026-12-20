// 0x1001f520's level and cell, and 0x1001efb0's pairs across levels. the expected values are worked by hand from
// the decompile with Inertia's world, -1000 to 1000: cells 2000, 1000, 500 and 250 wide on levels 0 to 3. none of
// this was compared with the dll
#include <doctest.h>

#include "objects/newton_rikwa.h"

#include <utility>
#include <vector>

using namespace bloomoo::objects::newton;

static void place(World& w, Body* b, float x, float y, float z, int level, int index) {
    w.setPosition(b, x, y, z);
    CHECK(w.gridLevel(b) == level);
    CHECK(w.gridIndex(b) == index);
}

TEST_CASE("a body lands on the finest level whose one cell holds its aabb") {
    World w;
    Body* s = w.createSphere(1.0f);
    CHECK(w.gridLevel(s) == 0);
    CHECK(w.gridIndex(s) == 0);

    // z not crossing 0 is not enough: x crossing 0 keeps it on level 0
    place(w, s, 0.0f, 0.0f, 10.0f, 0, 0);
    // (1009, 1019, 1009) / 250 is cell 4, 4, 4; x + 8 * (z + 8 * y)
    place(w, s, 10.0f, 20.0f, 10.0f, 3, 292);
    // y 979 to 981 is cell 3, z 1029 to 1031 cell 4
    place(w, s, 10.0f, -20.0f, 30.0f, 3, 228);
    // z 1249 to 1251 crosses 1250, on level 2 it is cell 2, 2, 2; x + 4 * (z + 4 * y)
    place(w, s, 10.0f, 20.0f, 250.0f, 2, 42);
    // z 1499 to 1501 crosses 1500 too, on level 1 it is cell 1, 1, 1
    place(w, s, 10.0f, 20.0f, 500.0f, 1, 7);
    // out of the world the cell is clamped: z 6009 to 6011 is 24, so 7
    place(w, s, 10.0f, 20.0f, 5010.0f, 3, 316);
    // -4011 to -4009 is -17, so 0
    place(w, s, 10.0f, 20.0f, -5010.0f, 3, 260);
    // and back
    place(w, s, 0.0f, 0.0f, 0.0f, 0, 0);
}

TEST_CASE("the cells keep their bodies across moves and destruction") {
    World w;
    std::vector<Body*> bodies;
    for (int i = 0; i < 40; i++) {
        Body* s = w.createSphere(1.0f);
        place(w, s, 10.0f, 20.0f, 10.0f, 3, 292);
        bodies.push_back(s);
    }
    // the chunk of 32 and the one after it empty out and fill again
    for (int i = 0; i < 39; i++) {
        place(w, bodies[(size_t)i], 10.0f, 20.0f, 250.0f, 2, 42);
    }
    for (int i = 0; i < 39; i++) {
        place(w, bodies[(size_t)i], 10.0f, 20.0f, 10.0f, 3, 292);
    }
    for (Body* b : bodies) w.destroy(b);
}

TEST_CASE("a fine cell meets every coarser one, and a massless pair stays out") {
    World w;
    std::vector<std::pair<Body*, Body*>> pairs;
    w.onPair = [&](Body* a, Body* b) { pairs.emplace_back(a, b); };

    Body* wall = w.createBox(600.0f, 600.0f, 600.0f);
    CHECK(w.gridLevel(wall) == 0);
    Body* fine = w.createSphere(1.0f);
    w.setMass(fine, 1.0f, 1.0f, 1.0f, 1.0f);
    place(w, fine, 10.0f, 20.0f, 10.0f, 3, 292);
    Body* middle = w.createSphere(1.0f);
    w.setMass(middle, 1.0f, 1.0f, 1.0f, 1.0f);
    place(w, middle, 10.0f, 20.0f, 250.0f, 2, 42);
    // the same cell as fine, without a mass: 0x1001e1d0 from the massless wall skips it
    Body* still = w.createSphere(1.0f);
    place(w, still, 100.0f, 20.0f, 10.0f, 3, 292);

    w.update();
    // level 3 first against 2, 1, 0, then level 2 against 1, 0. wall's min is the less on x, so it is the a
    REQUIRE(pairs.size() == 2);
    CHECK(pairs[0].first == wall);
    CHECK(pairs[0].second == fine);
    CHECK(pairs[1].first == wall);
    CHECK(pairs[1].second == middle);
}

TEST_CASE("0x10020670: the world's size sets the grid, under 16 a unit is 16, and bodies go through level 0") {
    World w;
    Body* s = w.createSphere(1.0f);
    place(w, s, 10.0f, 20.0f, 10.0f, 3, 292);

    // the largest extent, 100, makes a unit of 6.25, under 16: the grid is 256 wide around the centre (0, 0, 15).
    // the sphere is re-celled by it: (137, 147, 122) / 32 is cell 4, 4, 3
    const float mn[3] = {-50.0f, -10.0f, -10.0f}, mx[3] = {50.0f, 10.0f, 40.0f};
    w.setWorldSize(mn, mx);
    CHECK(w.gridLevel(s) == 3);
    CHECK(w.gridIndex(s) == 4 + 8 * (3 + 8 * 4));

    // past the 16: 4000 wide, cells of 500 on level 3. (2600, 2020, 2010) / 500 is cell 5, 4, 4
    const float mn2[3] = {-2000.0f, 0.0f, 0.0f}, mx2[3] = {2000.0f, 0.0f, 0.0f};
    w.setWorldSize(mn2, mx2);
    place(w, s, 600.0f, 20.0f, 10.0f, 3, 5 + 8 * (4 + 8 * 4));
}
