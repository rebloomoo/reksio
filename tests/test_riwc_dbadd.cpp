// riwc CMC_Database_Runner::add 0x10064d90: the same instructions as rikn's 0x10051220 (getParameterString of
// argument 0, its name, getObject, CMC_Database::add), so the riwc row takes the shared name lookup, not null
#include <doctest.h>

#include "engine/game.h"
#include "engine/game_riwc.h"
#include "objects/database.h"

using namespace bloomoo;

TEST_CASE("riwc CMC_Database_Runner::add 0x10064d90 names the structure as rikn's 0x10051220") {
    REQUIRE(engine::gameRiwc.databaseAddName != nullptr);
    CHECK(engine::gameRiwc.databaseAddName == objects::parameterStringName);
    // a literal has no name: the lookup finds no structure, as in the dll
    CHECK(engine::gameRiwc.databaseAddName(script::Value::ofStr("SROW")) ==
          objects::parameterStringName(script::Value::ofStr("SROW")));
}
