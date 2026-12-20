// port wave port-rikn-2: CMElementCreator::createPlayable N 0x100da5f0 and CMultimediaSequenceCreator::create N 0x100dd2b0
#include <doctest.h>

#include <map>

#include "engine/engine.h"
#include "objects/container.h"
#include "objects/seqelements.h"

using namespace bloomoo;

TEST_CASE("port-rikn-2: CMultimediaSequenceCreator::create over CMElements (createPlayable by TYPE)") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    scene.setEngine(&eng);
    std::map<std::string, script::CnvElement> els;
    auto& root = els["ROOT"];
    root.name = "ROOT";
    root.props = {{"TYPE", "SEQUENCE"}};
    auto& sub = els["SUB"];
    sub.name = "SUB";
    sub.props = {{"TYPE", "SEQUENCE"}};
    auto& bare = els["BARE"];
    bare.name = "BARE";
    bare.props = {{"TYPE", "ANIMO"}};  // no FILENAME: null
    auto& odd = els["ODD"];
    odd.name = "ODD";
    odd.props = {{"TYPE", "sequence"}};  // operator== as written: null
    root.children = {&sub, &bare, &odd};
    script::CnvElement missing;
    missing.name = "NOWHERE";
    root.children.push_back(&missing);
    auto lookup = [&](const std::string& n) -> const script::CnvElement* {
        auto i = els.find(n);
        return i == els.end() ? nullptr : &i->second;
    };
    objects::MeBuilt built;
    objects::MePlayable* p = objects::meCreate(&scene, "ROOT", lookup, built);
    REQUIRE(p != nullptr);
    CHECK(p->name == "ROOT");
    CHECK(p->group != nullptr);
    REQUIRE(p->children.size() == 1);
    CHECK(p->children[0]->name == "SUB");
    CHECK(p->children[0]->parents == 1);
    CHECK(built.all.size() == 2);
    CHECK(objects::meCreate(&scene, "NOWHERE", lookup, built) == nullptr);
    CHECK(objects::meCreate(&scene, "BARE", lookup, built) == nullptr);
}
