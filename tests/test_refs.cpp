#include <doctest.h>

#include "formats/refs.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>

using namespace bloomoo::formats;

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("annSoundRefs: a frame naming several sounds gives each (eifeltower 3_flame.ann)") {
    std::ifstream f(std::string(BLOOMOO_GAME_DIR) + "/dane/game/przygoda/eifeltower/3_flame.ann", std::ios::binary);
    REQUIRE(f);
    std::stringstream ss;
    ss << f.rdbuf();
    auto names = annSoundRefs(ss.str());
    for (auto& n : names) CHECK(n.find(';') == std::string::npos);
    CHECK(std::count(names.begin(), names.end(), "SFX\\PARABACH.WAV") == 1);
    CHECK(std::count(names.begin(), names.end(), "SFX\\PARABACH3.WAV") == 1);
    // found under wavs, as the manifest lists them
    auto got = resolveRefs(names, {"wavs"}, [](const std::string& p) {
        return p == "wavs/sfx/parabach.wav" || p == "wavs/sfx/parabach2.wav" || p == "wavs/sfx/parabach3.wav";
    });
    CHECK(got.size() == 3);
}
#endif
