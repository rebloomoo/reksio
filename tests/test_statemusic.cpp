// the sound's part of a save state (engine/audiostate.h): saved in one engine, put back in another, both go on
// the same, to the sample
#include <doctest.h>

#include "audio/mixer.h"
#include "engine/audiostate.h"
#include "engine/engine.h"
#include "engine/music.h"
#include "platform/vfs.h"
#include "rampwav.h"

#include <algorithm>
#include <filesystem>

using namespace bloomoo;

namespace {
void files() {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_statemusic";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().put("m.wav", rampWav(3000, 22050, 1));
    platform::vfs().put("s.wav", rampWav(700, 22050, 5));
    platform::vfs().put("t.wav", rampWav(1500, 11025, 9));
}

struct Side {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    audio::Mixer mixer;
    Side() { eng.setMixer(&mixer); }
    std::vector<int16_t> mix(int frames) {
        std::vector<int16_t> out((size_t)frames * 2);
        mixer.mix(out.data(), frames);
        return out;
    }
    // the voices (describe's first line counts what this mixer has mixed in all, for tests, no part of the state)
    std::string voices() {
        std::string d = mixer.describe();
        return d.substr(d.find('\n') + 1);
    }
    void tick(int ms) {
        clk.t += ms;
        eng.tickMusic();
    }
};
}

TEST_CASE("audio state: voices, music stream and names come back to the frame, then go on the same") {
    files();
    Side a;
    a.eng.lastMusic = "M.WAV";
    a.eng.startMusic("m.wav", true);
    a.eng.setMusicVolume(-700);
    a.tick(20);
    int s = a.mixer.play(a.eng.resources().sound("s.wav"), -300, 1200, false);
    int t = a.mixer.play(a.eng.resources().sound("t.wav"), 0, -400, true);
    a.mixer.setRate(t, 16000);
    for (int i = 0; i < 37; i++) {
        a.tick(17);
        a.mix(371);
    }
    a.mixer.pause(t);
    a.mix(100);
    a.mixer.resume(t);
    a.mix(5);
    REQUIRE(a.mixer.position(s) > 0);
    std::vector<uint8_t> st = engine::AudioState::save(a.eng);
    // no sound data in it: names, places and the ring as runs
    CHECK(st.size() < 1024);

    Side b;
    b.clk.t = a.clk.t;
    // b has its own sound going, which the load stops
    b.mixer.play(b.eng.resources().sound("t.wav"), 0, 0, true);
    std::string why;
    REQUIRE(engine::AudioState::restore(b.eng, st, &why));
    CHECK(why.empty());
    CHECK(b.eng.lastMusic == "M.WAV");
    CHECK(b.voices() == a.voices());
    REQUIRE(b.eng.musicStream());
    auto* ma = a.eng.musicStream();
    auto* mb = b.eng.musicStream();
    CHECK(mb->ring() == ma->ring());
    CHECK(mb->volume() == -700);
    // the same from here: what is mixed, the stream's refills on the 50 ms timer, the voices' ends
    for (int i = 0; i < 300; i++) {
        a.tick(13);
        b.tick(13);
        REQUIRE(a.mix(293) == b.mix(293));
        REQUIRE(mb->writeOffset() == ma->writeOffset());
        REQUIRE(mb->sourcePos() == ma->sourcePos());
        REQUIRE(mb->progress() == ma->progress());
        REQUIRE(mb->ring() == ma->ring());
    }
    CHECK(b.voices() == a.voices());
    // the same ids go on: the next voice of both
    CHECK(b.mixer.play(b.eng.resources().sound("s.wav"), 0, 0, false) == a.mixer.play(a.eng.resources().sound("s.wav"), 0, 0, false));
    // saved again after the load: the same bytes as the engine that never stopped
    CHECK(engine::AudioState::save(b.eng) == engine::AudioState::save(a.eng));
}

TEST_CASE("audio state: refused, and nothing changed, for another form, missing or other files, a cut state") {
    files();
    Side a;
    a.eng.startMusic("m.wav", true);
    a.mixer.play(a.eng.resources().sound("s.wav"), 0, 0, false);
    std::vector<uint8_t> st = engine::AudioState::save(a.eng);
    Side b;
    int keep = b.mixer.play(b.eng.resources().sound("t.wav"), 0, 0, true);
    auto unchanged = [&] {
        CHECK(b.mixer.position(keep) == 0);
        CHECK(b.mixer.describe().find("voice 1 ") != std::string::npos);
        CHECK(!b.eng.musicStream());
    };
    std::string why;
    auto newer = st;
    newer[4] = 99;
    CHECK(!engine::AudioState::restore(b.eng, newer, &why));
    CHECK(why.find("newer") != std::string::npos);
    unchanged();
    auto cut = st;
    cut.resize(cut.size() - 3);
    CHECK(!engine::AudioState::restore(b.eng, cut, &why));
    unchanged();
    CHECK(!engine::AudioState::restore(b.eng, {1, 2, 3}, &why));
    unchanged();
    // the game data changed under it: the sound is another length
    platform::vfs().put("s.wav", rampWav(900, 22050, 5));
    Side c;
    CHECK(!engine::AudioState::restore(c.eng, st, &why));
    CHECK(why.find("s.wav") != std::string::npos);
    // a save state's load on changed data (loads, no warning): that voice is left out, the music
    // and the rest come back
    Side d;
    why.clear();
    CHECK(engine::AudioState::restore(d.eng, st, &why, true));
    CHECK(why.empty());
    CHECK(d.eng.musicStream());
    auto count = [](const std::string& v) { return std::count(v.begin(), v.end(), '\n'); };
    CHECK(count(a.voices()) >= 1);
    CHECK(count(d.voices()) == count(a.voices()) - 1);
    // the music's file gone too: no music then, and none of its ring's voices
    platform::vfs().put("m.wav", std::string());
    Side e;
    CHECK(engine::AudioState::restore(e.eng, st, &why, true));
    CHECK(!e.eng.musicStream());
    CHECK(count(e.voices()) == 0);
}
