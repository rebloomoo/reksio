// the physics alone against digests of the original's floats under wine
#include <doctest.h>

#include "newton_replay.h"

#include <fstream>
#include <sstream>

static std::string slurp(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

TEST_CASE("RTYPE's physics replays to the original's floats") {
    for (const char* name : {"rtype_keys_level1", "rtype_keys_level2", "rtype_keys_level3", "rtype_keys_level4", "rtype_keys_level5", "rtype_keys_level6", "rtype_keys_level7", "rtype_keys_level8", "rtype_keys_level9", "rtype_keys_up", "rtype_keys_down", "rtype_keys_left", "rtype_keys_right", "rtype_keys_up_left", "rtype_keys_down_left", "rtype_keys_up_right", "rtype_keys_down_right", "rtype_edit_bottom", "rtype_edit_down_left", "rtype_edit_down_right", "rtype_edit_up_left", "rtype_edit_up_right", "rtype_edit_box_tree", "rtype_edit_box_box", "rtype_edit_radius0"}) {
        const std::string base = std::string(BLOOMOO_SOURCE_DIR) + "/tests/data/" + name;
        const std::string ops = slurp(base + ".ops");
        REQUIRE(!ops.empty());
        auto r = bloomoo::objects::newton::replayOps(ops, slurp(base + ".digest"));
        INFO(name, " first bad at ", r.firstBad, " of ", r.lines);
        CHECK(r.firstBad == 0);
        CHECK(r.checked > 0);
    }
}
