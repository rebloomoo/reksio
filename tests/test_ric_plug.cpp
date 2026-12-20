// ric-plug: the GameProfile fields the group adds (engine/game_plug_ric.cpp) and the sound family's ric rows
#include <doctest.h>

#include "audio/pcm.h"
#include "engine/game.h"
#include "engine/sound.h"
#include "engine/timers.h"
#include "sekai/sekai_ric.h"
#include "world/world_ric.h"

namespace bloomoo::engine {
void applyRicPlug(GameProfile& g);
}

namespace sk = bloomoo::riwc::sekai;

TEST_CASE("ric plug: GameProfile fields, null for rikn / rikwa / riwc, ric's from applyRicPlug") {
    using namespace bloomoo::engine;
    CHECK(gameRikn.worldDllVariant == nullptr);
    CHECK(gameRikwa.worldDllVariant == nullptr);
    CHECK(gameRiwc.worldDllVariant == nullptr);
    GameProfile g = gameRiwc;
    g.worldDllVariant = nullptr;
    applyRicPlug(g);
    REQUIRE(g.worldDllVariant != nullptr);
    CHECK(g.loadModules == gameRiwc.loadModules);
    CHECK(g.registerPlugins == gameRiwc.registerPlugins);
    g.worldDllVariant();
    CHECK(sk::variant() == &sk::variantRic());
    CHECK(bloomoo::riwc::world::variant() == &bloomoo::riwc::world::variantRic());
    sk::variant() = nullptr;
    bloomoo::riwc::world::variant() = nullptr;
}

TEST_CASE("ric plug sound: CSound4::play 0x100d0860 keeps the paused position, riwc's 0x100d9870 starts over") {
    using namespace bloomoo;
    for (bool ric : {false, true}) {
        engine::GameProfile g = engine::gameRiwc;
        if (ric) engine::applyRicPlug(g);
        const engine::GameProfile* before = engine::swapGame(&g);
        engine::ManualClock clk;
        engine::SoundManager mgr;
        engine::SoundPlayer p(clk, nullptr, &mgr);
        std::string codes;
        p.addNotifier(&codes, [&](int c) { codes += std::to_string(c); });
        auto pcm = std::make_shared<audio::Pcm>();
        pcm->samples.assign(22050, 0);  // one second at 22050
        p.setData(pcm);
        p.play();
        clk.t += 500;
        p.pause();
        CHECK(p.state() == 2);
        CHECK(p.keptPosition() == 500 * 22050 / 1000 * 2);
        p.play();
        CHECK(codes == "14");  // ONSTARTED, then ONRESUMED from the paused state in both
        clk.t += 600;
        // ric goes on from 0.5 s and is done; riwc began again and plays
        CHECK(p.isPlaying() == !ric);
        engine::swapGame(before);
    }
}

TEST_CASE("ric plug sound: the fields applyRicPlug sets, the others' defaults") {
    using namespace bloomoo::engine;
    for (const GameProfile* g : {&gameRikn, &gameRikwa, &gameRiwc}) {
        CHECK_FALSE(g->soundPlayKeepsPosition);
        CHECK(g->soundPanDivisor == 1600);
        CHECK_FALSE(g->soundLoadNoResult);
    }
    GameProfile g = gameRikwa;
    applyRicPlug(g);
    CHECK(g.soundPlayKeepsPosition);
    CHECK(g.soundPanDivisor == 400);
    CHECK(g.soundLoadNoResult);
    CHECK(g.soundPause == gameRikn.soundPause);
    // setPanning's two divisions are one by 1600 for every int (the shared code divides once now)
    bool same = true;
    for (int v = -20000; v <= 20000; v++) same = same && (((v - 400) * 3200) / 800) / 2 == ((v - 400) * 3200) / 1600;
    CHECK(same);
}
