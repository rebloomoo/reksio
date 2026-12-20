// the body pool's pages in objects/newton_rikwa.h, past 0x100 live bodies. the expected values are read from the listing
// of 0x10007e80, 0x10013820 and 0x10005530, none of this was compared with the dll
#include <doctest.h>

#include "objects/newton_rikwa.h"

#include <algorithm>
#include <vector>

using namespace bloomoo::objects::newton;

TEST_CASE("newton body pages: addresses rise over the page") {
    CHECK(bodyAddress(0) == 0x30u);
    CHECK(bodyAddress(1) == 0x1a0u);
    CHECK(bodyAddress(0xff) == 0x30u + 0xffu * 0x170u);
    for (int i = 0; i + 1 < 0x100; i++) CHECK(bodyAddress(i) < bodyAddress(i + 1));
}

TEST_CASE("newton body pages: the free list gives the oldest back first and a reused body keeps its address") {
    World w;
    std::vector<Body*> b;
    for (int i = 0; i < 200; i++) b.push_back(w.createSphere(0.1f));
    const uint32_t a10 = b[10]->addr, a157 = b[157]->addr, a20 = b[20]->addr;
    w.destroy(b[157]);
    w.destroy(b[10]);
    w.destroy(b[20]);
    // what was freed in that order comes back in that order, out of slot order
    Body* n0 = w.createSphere(0.1f);
    Body* n1 = w.createSphere(0.1f);
    Body* n2 = w.createSphere(0.1f);
    CHECK(n0->addr == a157);
    CHECK(n1->addr == a10);
    CHECK(n2->addr == a20);
    // the free list is empty: the newest page's next item
    CHECK(w.createSphere(0.1f)->addr == bodyAddress(200));
}

TEST_CASE("newton body pages: the active list runs in address order also after frees") {
    World w;
    std::vector<Body*> b;
    for (int i = 0; i < 200; i++) {
        b.push_back(w.createSphere(0.1f));
        w.setMass(b.back(), 1.0f, 1.0f, 1.0f, 1.0f);
    }
    w.destroy(b[5]);
    w.destroy(b[180]);
    Body* again = w.createSphere(0.1f);
    w.setMass(again, 1.0f, 1.0f, 1.0f, 1.0f);
    const std::vector<uint32_t> order = w.activeOrder();
    CHECK(std::is_sorted(order.begin(), order.end()));
    CHECK(std::find(order.begin(), order.end(), bodyAddress(5)) != order.end());
    CHECK(std::find(order.begin(), order.end(), bodyAddress(180)) == order.end());
    CHECK(order.back() == bodyAddress(199));
}
