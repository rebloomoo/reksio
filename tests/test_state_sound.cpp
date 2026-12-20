// the sounds in a save state (engine/sound_state.h, objects/sound_state.cpp, objects/sequence_state.cpp): a game
// saved in the middle of a sound, a sequence or the music and started from the state in another runtime goes on the
// same, pass for pass and sample for sample, and its own state is the same bytes
#include <doctest.h>

#include "audio/mixer.h"
#include "engine/runtime.h"
#include "engine/state/savestate.h"
#include "objects/sequence.h"
#include "objects/sound.h"
#include "objects/variable.h"
#include "platform/vfs.h"
#include "rampwav.h"
#include "script/interp.h"

#include <filesystem>
#include <fstream>
#include <unistd.h>

using namespace bloomoo;
using namespace bloomoo::engine::state;

namespace {
namespace fs = std::filesystem;

struct Game {
    fs::path root = fs::temp_directory_path() / ("bloomoo_test_state_sound_" + std::to_string(::getpid()));
    Game() {
        fs::remove_all(root);
        fs::create_directories(root / "dane" / "a" / "e" / "s");
        fs::create_directories(root / "wavs");
        std::ofstream(root / "dane" / "application.def")
            << "OBJECT=APP\nAPP:TYPE=APPLICATION\nAPP:PATH=a\nAPP:EPISODES=EP\nAPP:STARTWITH=EP\nOBJECT=EP\nEP:TYPE=EPISODE\nEP:PATH=a\\e\n"
               "EP:SCENES=SC\nEP:STARTWITH=SC\nOBJECT=SC\nSC:TYPE=SCENE\nSC:PATH=a\\e\\s\n";
        std::ofstream(root / "dane" / "a" / "app.cnv") << "OBJECT=G\nG:TYPE=INTEGER\nG:VALUE=3\n";
        // S1 and the sequence's W1 are one CSound4 (the unit's resources); the handlers count what is heard of them
        std::ofstream(root / "dane" / "a" / "e" / "s" / "sc.cnv")
            << "OBJECT=N\nN:TYPE=INTEGER\nN:VALUE=0\nOBJECT=M\nM:TYPE=INTEGER\nM:VALUE=0\n"
               "OBJECT=S1\nS1:TYPE=SOUND\nS1:FILENAME=S.WAV\nS1:PRELOAD=TRUE\nS1:ONFINISHED={N^ADD(1);}\nS1:ONSTARTED={N^ADD(1000);}\n"
               "S1:ONRESUMED={N^ADD(100000);}\n"
               "OBJECT=S2\nS2:TYPE=SOUND\nS2:FILENAME=T.WAV\nS2:PRELOAD=TRUE\nS2:ONFINISHED={N^ADD(10);}\n"
               "OBJECT=SQ\nSQ:TYPE=SEQUENCE\nSQ:FILENAME=SQ.SEQ\nSQ:ONFINISHED={M^ADD(1);}\nSQ:ONFINISHED^W1={M^ADD(100);}\n"
               "SQ:ONSTARTED^W2={M^ADD(10000);}\n";
        std::ofstream(root / "dane" / "a" / "e" / "s" / "sq.seq")
            << "NAME = SQ\nSQ:TYPE = SEQUENCE\nSQ:MODE = SEQUENCE\nSQ:SEQEVENT:GO = 1\n"
               "NAME = W1\nW1:FILENAME = S.WAV\nW1:TYPE = SIMPLE\nW1:ADD = SQ\n"
               "NAME = W2\nW2:FILENAME = T.WAV\nW2:TYPE = SIMPLE\nW2:ADD = SQ\n";
        std::ofstream(root / "wavs" / "s.wav", std::ios::binary) << rampWav(700, 22050, 5);
        std::ofstream(root / "wavs" / "t.wav", std::ios::binary) << rampWav(400, 11025, 9);
        std::ofstream(root / "m.wav", std::ios::binary) << rampWav(3000, 22050, 1);
        platform::vfs().setSaveDir((root / "save").string());
        REQUIRE(platform::vfs().mount(root.string()));
    }
    ~Game() {
        fs::remove_all(root);
#ifdef BLOOMOO_GAME_DIR
        platform::vfs().mount(BLOOMOO_GAME_DIR);
#endif
    }
};

// a runtime with a mixer that has no device: the voices move with the passes, as the round trip's runs do
struct Side {
    audio::Mixer mixer;
    engine::ManualClock clk;
    engine::Runtime rt{&clk};
    HostLoop host;
    std::vector<int16_t> heard;
    Side() {
        mixer.setManual(true);
        rt.setMixer(&mixer);
    }
    ~Side() { rt.setMixer(nullptr); }
    int var(const char* n) { return static_cast<objects::Variable*>(rt.currentScene()->getObject(n))->value().i; }
    objects::Sound* sound(const char* n) { return static_cast<objects::Sound*>(rt.currentScene()->getObject(n)); }
    void run(const std::string& code) {
        script::Ctx ctx;
        ctx.cont = rt.currentScene();
        script::runText(code, ctx);
    }
    void pass(int ms) {
        clk.t += ms;
        rt.frame(true);
        mixer.advance(ms * 441 / 10, &heard);
    }
    std::string save() {
        host.frame = (int32_t)rt.passCount;
        host.fixedClock = clk.t;
        host.headless = true;
        settle(5000);
        SaveCtx c(rt, host);
        Saved s;
        bool ok = engine::state::save(c, s);
        INFO(c.why.text);
        REQUIRE(ok);
        return s.zip;
    }
    void load(const std::string& zip) {
        Opened st;
        Refusal why;
        REQUIRE(open(zip, engine::game().key, st, why));
        LoadCtx c(rt, host);
        bool ok = start(c, "dane/application.def", st);
        INFO(c.why.text);
        REQUIRE(ok);
        clk.t = host.fixedClock;
    }
};

void started(Side& a) {
    REQUIRE(a.rt.boot());
    a.pass(17);
    REQUIRE(a.rt.currentScene()->name() == "SC");
    REQUIRE(a.sound("S1")->player()->hasData());
}

void sameState(Side& a, Side& b) {
    File fa, fb;
    Refusal w;
    REQUIRE(readZip(a.save(), "", fa, w));
    REQUIRE(readZip(b.save(), "", fb, w));
    REQUIRE(fa.sections.size() == fb.sections.size());
    for (size_t i = 0; i < fa.sections.size(); i++) {
        INFO(tagName(fa.sections[i].tag));
        CHECK(fa.sections[i].data == fb.sections[i].data);
    }
}

// both go on: the same numbers after every pass, the same samples
void sameFromHere(Side& a, Side& b, int passes) {
    for (int i = 0; i < passes; i++) {
        a.pass(17), b.pass(17);
        INFO("pass " << i);
        REQUIRE(a.var("N") == b.var("N"));
        REQUIRE(a.var("M") == b.var("M"));
        REQUIRE(a.heard == b.heard);
    }
}

// a saved here, b started from that; then both the same for a while and the same state at the end
void roundTrip(Side& a, int passes) {
    std::string zip = a.save();
    Side b;
    b.load(zip);
    sameState(a, b);
    sameFromHere(a, b, passes);
    sameState(a, b);
}
}

TEST_CASE("save state: a SOUND with its ONFINISHED within the next three passes finishes on the same pass, once") {
    Game game;
    Side a;
    started(a);
    a.run("S1^PLAY()");
    CHECK(a.var("N") == 1000);
    // 700 ms long: 39 passes of 17 ms are 663 ms in
    for (int i = 0; i < 39; i++) a.pass(17);
    CHECK(a.var("N") == 1000);
    std::string zip = a.save();
    Side b;
    b.load(zip);
    CHECK(b.sound("S1")->player()->isPlaying());
    sameState(a, b);
    int at = -1;
    for (int i = 0; i < 6; i++) {
        a.pass(17), b.pass(17);
        CHECK(a.var("N") == b.var("N"));
        CHECK(a.heard == b.heard);
        if (at < 0 && b.var("N") == 1001) at = i;
    }
    CHECK(at >= 0);
    CHECK(at < 3);
    CHECK(b.var("N") == 1001);
    sameState(a, b);
}

TEST_CASE("save state: a SOUND at its own rate, paused, resumes from its kept place") {
    Game game;
    Side a;
    started(a);
    a.run("S1^SETFREQ(16000)");
    a.run("S1^SETVOLUME(600)");
    a.run("S1^SETPAN(300)");
    a.run("S1^PLAY()");
    a.run("S2^PLAY()");
    for (int i = 0; i < 11; i++) a.pass(17);
    a.run("S1^PAUSE()");
    a.pass(17);
    std::string zip = a.save();
    Side b;
    b.load(zip);
    CHECK(b.sound("S1")->player()->isPaused() == a.sound("S1")->player()->isPaused());
    CHECK(b.sound("S1")->player()->keptPosition() == a.sound("S1")->player()->keptPosition());
    CHECK(b.sound("S1")->player()->bufferFrequency() == 16000);
    sameState(a, b);
    sameFromHere(a, b, 5);
    a.run("S1^RESUME()"), b.run("S1^RESUME()");
    sameFromHere(a, b, 80);
    CHECK(b.var("N") == a.var("N"));
    CHECK(b.var("N") % 10 == 1);
    sameState(a, b);
}

TEST_CASE("save state: a SEQUENCE in the middle of a node's wav, and between two nodes") {
    Game game;
    Side a;
    started(a);
    a.run("SQ^PLAY(\"GO\")");
    for (int i = 0; i < 20; i++) a.pass(17);
    // in W1 (the CSound4 S1 shares: its ONSTARTED came too)
    CHECK(a.var("N") == 1000);
    CHECK(a.var("M") == 0);
    roundTrip(a, 3);
    // on to W1's end: the group's 10 a second step has not started W2 yet
    int guard = 0;
    while (a.var("M") < 100 && guard++ < 100) a.pass(17);
    REQUIRE(a.var("M") >= 100);
    if (a.var("M") < 10000) roundTrip(a, 1);
    while (a.var("M") < 10000 && guard++ < 200) a.pass(17);
    REQUIRE(a.var("M") >= 10000);
    // in W2
    a.pass(17);
    std::string zip = a.save();
    Side b;
    b.load(zip);
    sameState(a, b);
    sameFromHere(a, b, 60);
    // the sequence ended in both
    CHECK(b.var("M") % 100 == 1);
    sameState(a, b);
}

TEST_CASE("save state: the music goes on to the sample, over the ring's wraps") {
    Game game;
    Side a;
    started(a);
    a.rt.lastMusic = "M.WAV";
    a.rt.startMusic("m.wav", true);
    a.run("S2^PLAY()");
    for (int at : {30, 55, 120}) {
        for (int i = 0; i < at; i++) a.pass(17);
        REQUIRE(a.rt.musicStream());
        roundTrip(a, 70);
    }
}

TEST_CASE("save state: a sound player nobody names refuses the save by its file") {
    Game game;
    Side a;
    started(a);
    engine::SoundPlayer stray(a.rt.clock(), a.rt.mixer(), &a.rt.sounds());
    stray.fileName = "stray.wav";
    a.host.headless = true;
    SaveCtx c(a.rt, a.host);
    Saved s;
    CHECK(!save(c, s));
    CHECK(c.why.kind == Refusal::NotSerialized);
    REQUIRE(!c.missing.empty());
    CHECK(c.missing[0].find("stray.wav") != std::string::npos);
}
