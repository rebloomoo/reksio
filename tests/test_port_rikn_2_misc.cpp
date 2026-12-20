// port wave port-rikn-2: the rest of the dead members (CXPair / CXTriple, getObjectId, isStill)
#include <doctest.h>

#include "engine/engine.h"
#include "engine/xvalues.h"
#include "objects/container.h"
#include "objects/vector.h"

using namespace bloomoo;

TEST_CASE("port-rikn-2: CXPair(void*, void*), CXPair::clone, CXTriple::clone") {
    int a = 0, b = 0, c = 0;
    engine::XPair p = engine::XPair::make(&a, &b);
    CHECK(p.name.empty());
    CHECK(p.getFirst() == &a);
    p.name = "Key";
    engine::XPair q = p.clone();
    CHECK(q.name == "cloned");
    CHECK(q.getFirst() == &a);
    CHECK(q.getSecond() == &b);
    engine::XTriple t;
    t.first = &a;
    t.third = &c;
    engine::XTriple u = t.clone();
    CHECK(u.first == &a);
    CHECK(u.third == &c);
}

TEST_CASE("port-rikn-2: CMC_ObjectsContainer::getObjectId N 0x10023340, CMC_Vector's inline members") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    scene.setEngine(&eng);
    auto v = std::make_unique<objects::Vector>(&scene, nullptr);
    v->setName("V");
    auto* vp = static_cast<objects::Vector*>(scene.adopt(std::move(v)));
    CHECK(scene.getObjectId("V") == (int)scene.getObjects().size() - 1);
    CHECK(scene.getObjectId("nothing") == -1);
    vp->v = {1.0, 2.0};
    CHECK(vp->getSize() == 2);
    vp->set(1, 5.0);
    CHECK(vp->get(1) == 5.0);
    vp->fill(3.0);
    CHECK(vp->get(0) == 3.0);
}
