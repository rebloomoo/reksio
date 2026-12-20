// sound effects, music loops and .seq sequences on the game clock
#include <doctest.h>

#include "audio/mixer.h"
#include "audio/pcm.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/music.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/sequence.h"
#include "objects/sound.h"
#include "objects/variable.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <filesystem>
#ifndef _WIN32
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace bloomoo;
using objects::Container;

namespace {
// a mono 16 bit wav of the given length
std::string makeWav(int ms, int rate = 22050) {
    int frames = rate * ms / 1000;
    std::string d = "RIFF";
    auto put32 = [&](uint32_t v) {
        for (int i = 0; i < 4; i++) d += (char)((v >> (8 * i)) & 0xff);
    };
    auto put16 = [&](uint16_t v) {
        d += (char)(v & 0xff);
        d += (char)(v >> 8);
    };
    put32(36 + frames * 2);
    d += "WAVEfmt ";
    put32(16);
    put16(1);
    put16(1);
    put32(rate);
    put32(rate * 2);
    put16(2);
    put16(16);
    d += "data";
    put32(frames * 2);
    d.append((size_t)frames * 2, '\0');
    return d;
}

void freshSaves() {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_audio";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
}

struct AudioEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Variable* log;
    AudioEnv() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", script::VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
    }
    void load(const std::vector<std::string>& lines) {
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    // one CWindow::Tick worth of the systems that matter here
    void tick(int ms) {
        clk.t += ms;
        eng.anims().domodal();
        eng.sounds().domodal();
        eng.tickMusic();
    }
    std::string logged() const { return log->value().s; }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
};
}

TEST_CASE("decoded wav length and directsound gain curve") {
    auto p = audio::decodeSound(makeWav(500));
    CHECK(p->rate == 22050);
    CHECK(p->durationMs() == 500);
    CHECK(audio::decodeSound("")->frames() == 0);
    CHECK(audio::cbToGain(0) == 1.0f);
    CHECK(audio::cbToGain(-10000) == 0.0f);
    CHECK(audio::cbToGain(-2000) == doctest::Approx(0.1f));
}

TEST_CASE("mixer: pan attenuates the far side, loops count wraps") {
    audio::Mixer m;
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 44100;
    p->samples.assign(4, 1000);
    int id = m.play(p, 0, 2000, true);  // pan right: left side down by 20 dB
    int16_t out[16];
    m.mix(out, 8);
    CHECK(out[0] == 100);
    CHECK(out[1] == 1000);
    CHECK(m.loops(id) == 1);
}

TEST_CASE("mixer held (web page hidden): silence out, no voice moves, then on from the same place") {
    audio::Mixer m;
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 44100;
    p->samples.assign(200, 0);
    for (size_t i = 0; i < p->samples.size(); i++) p->samples[i] = (int16_t)(i * 10 + 10);
    int id = m.play(p, 0, 0, false);
    int16_t out[32];
    m.mix(out, 4);
    uint32_t at = m.position(id);
    uint64_t mixed = m.mixedFrames();
    m.setHeld(true);
    for (int k = 0; k < 50; k++) {
        m.mix(out, 16);
        CHECK(std::all_of(out, out + 32, [](int16_t v) { return v == 0; }));
    }
    CHECK(m.position(id) == at);
    CHECK(m.mixedFrames() == mixed);
    m.setHeld(false);
    m.mix(out, 1);
    CHECK(out[0] == p->samples[(size_t)at * (p->channels > 0 ? p->channels : 1)]);  // the next frame, not 800 on
    CHECK(m.position(id) == at + 1);
}

TEST_CASE("SOUND: ONSTARTED at once, ONFINISHED on the manager pass after its end") {
    freshSaves();
    platform::vfs().put("wavs/beep.wav", makeWav(100));
    AudioEnv e;
    e.load({"OBJECT=SND", "SND:TYPE=SOUND", "SND:FILENAME=BEEP.WAV", "SND:PRELOAD=TRUE",
            "SND:ONSTARTED={LOG^SET([LOG+\"s\"]);}", "SND:ONFINISHED={LOG^SET([LOG+\"f\"]);}"});
    e.run("SND^PLAY()");
    CHECK(e.logged() == "s");
    CHECK(e.run("SND^ISPLAYING()").b);
    e.tick(99);
    CHECK(e.logged() == "s");
    e.tick(1);
    CHECK(e.logged() == "sf");
    CHECK(!e.run("SND^ISPLAYING()").b);
    // STOP() also finishes, but only on the next pass; STOP(FALSE) never signals
    e.run("SND^PLAY()");
    e.run("SND^STOP()");
    CHECK(e.logged() == "sfs");
    e.tick(1);
    CHECK(e.logged() == "sfsf");
    e.run("SND^PLAY()");
    e.run("SND^STOP(FALSE)");
    e.tick(1);
    CHECK(e.logged() == "sfsfs");
    // a pause keeps it alive, the resume signals and continues where it was
    e.run("SND^PLAY()");
    e.tick(50);
    e.run("SND^PAUSE()");
    e.tick(500);
    CHECK(e.logged() == "sfsfss");
    e.run("SND^RESUME()");
    // the pause kept the bytes of frame 1102 (1102.5 cut): 1103 frames left, 50.02 ms
    e.tick(50);
    CHECK(e.run("SND^ISPLAYING()").b);
    e.tick(1);
    CHECK(e.logged() == "sfsfssf");
    // SETVOLUME 0..1000 -> centibels, below -3099 silences
    e.run("SND^SETVOLUME(1000)");
    CHECK(static_cast<objects::Sound*>(e.scene.getObject("SND"))->player()->volume() == 800);
    e.run("SND^SETVOLUME(20)");
    CHECK(static_cast<objects::Sound*>(e.scene.getObject("SND"))->player()->volume() == -10000);
}

TEST_CASE("SOUND: PLAY re-arms the finish signal after STOP(FALSE) (CUTSCENKI release then reuse)") {
    freshSaves();
    platform::vfs().put("wavs/beep.wav", makeWav(100));
    AudioEnv e;
    e.load({"OBJECT=SND", "SND:TYPE=SOUND", "SND:FILENAME=BEEP.WAV",
            "SND:ONFINISHED={LOG^SET([LOG+\"f\"]);}", "SND:ONRESUMED={LOG^SET([LOG+\"r\"]);}"});
    // released while idle: the flag drops, nothing consumes it
    e.run("SND^STOP(FALSE)");
    e.tick(10);
    // CSound4::Play sets +0x90 again, so the next natural end signals
    e.run("SND^PLAY()");
    e.tick(100);
    CHECK(e.logged() == "f");
    // PLAY on a paused sound goes through Play with the paused state: ONRESUMED, from the start
    e.run("SND^PLAY()");
    e.tick(40);
    e.run("SND^PAUSE()");
    e.run("SND^PLAY()");
    CHECK(e.logged() == "fr");
    e.tick(99);
    CHECK(e.logged() == "fr");
    e.tick(1);
    CHECK(e.logged() == "frf");
}

TEST_CASE("music: ONMUSICLOOPED comes from the refill that wraps the decoder, a buffer ahead") {
    freshSaves();
    platform::vfs().put("loop.wav", makeWav(2000));  // 44100 frames at 22050
    AudioEnv e;
    auto b = std::make_unique<objects::Behaviour>(&e.scene, "BL", "{LOG^SET([LOG+\"l\"]);}");
    b->init();
    e.scene.addHandler("ONMUSICLOOPED", static_cast<objects::Behaviour*>(e.scene.adopt(std::move(b))));
    e.eng.setMusicScene(&e.scene);
    e.eng.startMusic("LOOP.WAV", true);
    REQUIRE(e.eng.musicPlaying());
    CHECK(e.eng.musicStream()->bufferFrames() == 26460);  // 1.2 s of 22050 mono
    // the first fill holds 1.2 s, each 50 ms tick refills what the cursor played: the
    // decoder ends exactly at 800 ms and the 850 ms tick wraps it
    e.tick(800);
    CHECK(e.logged() == "");
    e.tick(50);
    CHECK(e.logged() == "l");
    e.tick(1950);
    CHECK(e.logged() == "l");
    e.tick(50);
    CHECK(e.logged() == "ll");
    // a frame that stalls runs every missed timer period
    e.tick(4000);
    CHECK(e.logged() == "llll");
}

namespace {
// rate 1000 mono: the ring is 1200 frames, sample i holds i
std::shared_ptr<audio::Pcm> rampPcm(int frames) {
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 1000;
    for (int i = 0; i < frames; i++) p->samples.push_back((int16_t)i);
    return p;
}
}

TEST_CASE("music stream: a wrap restarts the segment over the file's tail, a split lock does not wrap") {
    engine::ManualClock clk;
    engine::MusicStream m(rampPcm(1500), clk, nullptr);
    REQUIRE(m.opened());
    CHECK(m.bufferFrames() == 1200);
    m.play(true);
    CHECK(m.ring()[1199] == 1199);
    // 300 frames left, but the loop starts over at the front of the segment
    CHECK(m.tick(1100));
    CHECK(m.ring()[0] == 0);
    CHECK(m.ring()[1099] == 1099);
    CHECK(m.sourcePos() == 1100);
    CHECK(m.progress() == 1100);

    engine::MusicStream s(rampPcm(2500), clk, nullptr);
    s.play(true);
    CHECK(!s.tick(1000));  // ring[0..1000) = 1200..2199
    // 200 frames at the end of the ring, then 500 from the front: the file ends 100 in
    CHECK(!s.tick(500));
    CHECK(s.ring()[1199] == 2399);
    CHECK(s.ring()[99] == 2499);
    CHECK(s.ring()[100] == 1300);  // stale, from the previous lap
    CHECK(s.sourcePos() == 2500);
    // the next tick reads nothing in its first segment and wraps there
    CHECK(s.tick(600));
    CHECK(s.ring()[500] == 0);
    CHECK(s.sourcePos() == 100);
    CHECK(s.writeOffset() == 600);
}

TEST_CASE("music stream: without the loop flag it pads silence and stops once the rest drained") {
    engine::ManualClock clk;
    engine::MusicStream m(rampPcm(1500), clk, nullptr);
    m.play(false);
    CHECK(!m.tick(400));  // reads 300, pads 100, 800 frames before the write offset remain
    CHECK(m.foundEnd());
    CHECK(m.ring()[300] == 0);
    CHECK(m.isPlaying());
    m.tick(800);
    m.tick(0);  // 800 frames of silence written over: drained
    CHECK(m.isPlaying());
    m.tick(10);  // the next tick sees it and marks it done
    CHECK(!m.isPlaying());
}

TEST_CASE("music: same file keeps its stream, another one replaces it at once, volume is per stream") {
    freshSaves();
    platform::vfs().put("a.wav", makeWav(2000));
    platform::vfs().put("b.wav", makeWav(2000));
    AudioEnv e;
    e.eng.setMusicVolume(-500);  // nothing to set yet: lost
    e.eng.startMusic("A.WAV", true);
    auto* first = e.eng.musicStream();
    CHECK(e.eng.musicVolume() == 0);
    e.eng.setMusicVolume(-500);
    e.eng.startMusic("a.wav", true);  // compared without case
    CHECK(e.eng.musicStream() == first);
    CHECK(e.eng.musicVolume() == -500);
    e.eng.startMusic("B.WAV", true);
    CHECK(e.eng.musicVolume() == 0);
    // CUnit6::startMusic: no name keeps whatever plays, the same name too
    e.eng.unitStartMusic("", true, false);
    CHECK(e.eng.musicPlaying());
    e.eng.lastMusic = "B.WAV";
    auto* second = e.eng.musicStream();
    e.eng.unitStartMusic("b.wav", true, false);
    CHECK(e.eng.musicStream() == second);
    e.eng.unitStartMusic("A.WAV", false, false);  // not forced, scene says no
    CHECK(e.eng.musicStream() == second);
    e.eng.stopMusic();
    CHECK(!e.eng.musicPlaying());
    // a file that does not open leaves a silent stream behind
    e.eng.startMusic("NOPE.WAV", true);
    CHECK(!e.eng.musicPlaying());
}

namespace {
std::shared_ptr<engine::AnnData> talkAnn() {
    auto d = std::make_shared<engine::AnnData>();
    formats::AnnImage im;
    im.w = im.h = 1;
    d->file.images.push_back(im);
    auto ev = [&](const char* name, int frames) {
        formats::AnnEvent e;
        e.name = name;
        e.raw.assign(0x43, 0);
        e.raw[0x20] = (uint8_t)frames;
        e.raw[0x36] = 0xff;
        for (int i = 0; i < frames; i++) {
            e.imageIndex.push_back(0);
            formats::AnnFrameRef r;
            e.frames.push_back(r);
        }
        d->file.events.push_back(e);
    };
    ev("GADA_START", 1);
    ev("GADA_1", 2);
    ev("GADA_STOP", 1);
    return d;
}
}

TEST_CASE("SEQUENCE: parameter mode picks the SPEAKING child, talks while the wav plays, then ends") {
    freshSaves();
    platform::vfs().put("wavs/talk1.wav", makeWav(300));
    platform::vfs().put("wavs/talk2.wav", makeWav(100));
    platform::vfs().put("t/test.seq",
                          "NAME = TEST\r\nTEST:TYPE = SEQUENCE\r\nTEST:MODE = PARAMETER\r\n"
                          "TEST:SEQEVENT:FIRST = 1\r\nTEST:SEQEVENT:SECOND = 2\r\n\r\n"
                          "NAME = A\r\nA:TYPE = SPEAKING\r\nA:ANIMOFN = AN\r\nA:PREFIX = GADA\r\nA:WAVFN = TALK1\r\n"
                          "A:STARTING = TRUE\r\nA:ENDING = TRUE\r\nA:ADD TEST\r\n\r\n"
                          "NAME = B\r\nB:TYPE = SPEAKING\r\nB:ANIMOFN = AN\r\nB:PREFIX = GADA\r\nB:WAVFN = TALK2\r\n"
                          "B:STARTING = FALSE\r\nB:ENDING = TRUE\r\nB:ADD TEST\r\n");
    AudioEnv e;
    auto a = std::make_unique<objects::Animo>(&e.scene, nullptr);
    a->setName("AN");
    auto* an = static_cast<objects::Animo*>(e.scene.adopt(std::move(a)));
    an->attachPlayer(talkAnn());
    an->fps = 10;
    e.eng.anims().add(an);
    e.load({"OBJECT=SQ", "SQ:TYPE=SEQUENCE", "SQ:FILENAME=$T\\TEST.SEQ",
            "SQ:ONSTARTED={LOG^SET([LOG+\"<\"]);}", "SQ:ONFINISHED={LOG^SET([LOG+\">\"]);}",
            "SQ:ONFINISHED^A={LOG^SET([LOG+\"1\"]);}"});
    e.run("SQ^PLAY(\"FIRST\")");
    CHECK(e.logged() == "<");
    CHECK(an->eventName(an->ev) == "GADA_START");
    CHECK(e.run("SQ^ISPLAYING()").b);
    std::vector<std::string> seen;
    for (int i = 0; i < 100 && e.run("SQ^ISPLAYING()").b; i++) {
        e.tick(50);
        if (an->isPlaying() && (seen.empty() || seen.back() != an->eventName(an->ev)))
            seen.push_back(an->eventName(an->ev));
    }
    CHECK(e.logged() == "<>1");
    REQUIRE(!seen.empty());
    CHECK(seen.front() == "GADA_START");
    CHECK(std::find(seen.begin(), seen.end(), "GADA_1") != seen.end());
    CHECK(seen.back() == "GADA_STOP");
    CHECK(e.run("SQ^GETEVENTNAME()").s == "FIRST");
    // STOP(FALSE) ends a running one silently
    e.run("SQ^PLAY(\"SECOND\")");
    CHECK(e.logged() == "<>1<");
    e.run("SQ^STOP(FALSE)");
    e.tick(50);
    CHECK(!e.run("SQ^ISPLAYING()").b);
    CHECK(e.logged() == "<>1<");
    // an unknown event maps to no child: nothing starts after the started signal, but
    // CPlayable::play(CXString) 0x10002ced set the playing status before play()
    e.run("SQ^PLAY(\"NOPE\")");
    CHECK(e.run("SQ^ISPLAYING()").b);
}

// CSpeakingAnimation::finish: ric's 0x100d1d50 stops the talking animation with notify (0x100d1db1 push 1), so
// onPlayableFinished 0x100d1bc0 stops the node and notifies 3 in the pass the wav ends, and GADA_STOP plays on;
// rikn 0x100e1410, rikwa 0x100e1490 and riwc 0x100db1e0 push 0: the node is done when GADA_STOP ends
TEST_CASE("SEQUENCE SPEAKING ENDING: ric's finish 0x100d1d50 notifies at the wav end, the others after _STOP") {
    CHECK(engine::gameRic.seqSpeakingFinishStopNotifies);
    for (const engine::GameProfile* p : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc})
        CHECK_FALSE(p->seqSpeakingFinishStopNotifies);
    for (bool ric : {false, true}) {
        CAPTURE(ric);
        engine::GameProfile row = engine::game();
        row.seqSpeakingFinishStopNotifies = ric;
        const engine::GameProfile* was = engine::swapGame(&row);
        freshSaves();
        platform::vfs().put("wavs/talk1.wav", makeWav(300));
        platform::vfs().put("t/test.seq",
                              "NAME = TEST\r\nTEST:TYPE = SEQUENCE\r\nTEST:MODE = PARAMETER\r\n"
                              "TEST:SEQEVENT:FIRST = 1\r\n\r\n"
                              "NAME = A\r\nA:TYPE = SPEAKING\r\nA:ANIMOFN = AN\r\nA:PREFIX = GADA\r\nA:WAVFN = TALK1\r\n"
                              "A:STARTING = FALSE\r\nA:ENDING = TRUE\r\nA:ADD TEST\r\n");
        {
            AudioEnv e;
            auto a = std::make_unique<objects::Animo>(&e.scene, nullptr);
            a->setName("AN");
            auto* an = static_cast<objects::Animo*>(e.scene.adopt(std::move(a)));
            an->attachPlayer(talkAnn());
            an->fps = 10;
            e.eng.anims().add(an);
            e.load({"OBJECT=SQ", "SQ:TYPE=SEQUENCE", "SQ:FILENAME=$T\\TEST.SEQ",
                    "SQ:ONFINISHED^A={LOG^SET([LOG+\"1\"]);}"});
            e.run("SQ^PLAY(\"FIRST\")");
            // the state when the node's ONFINISHED goes out: is GADA_STOP playing
            bool stopPlayingAtFinish = false, finished = false, stopSeen = false;
            for (int i = 0; i < 100 && !(finished && !an->isPlaying()); i++) {
                e.tick(50);
                if (an->isPlaying() && an->eventName(an->ev) == "GADA_STOP") stopSeen = true;
                if (!finished && e.logged() == "1") {
                    finished = true;
                    stopPlayingAtFinish = an->isPlaying() && an->eventName(an->ev) == "GADA_STOP";
                }
            }
            CHECK(finished);
            CHECK(e.logged() == "1");
            CHECK(stopSeen);
            CHECK(stopPlayingAtFinish == ric);
        }
        engine::swapGame(was);
    }
}

#ifndef _WIN32
namespace {
bool abortsStrictAudio(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
}

// CSpeakingAnimation::playOnOf (N 0x100e1670, W 0x100e16f0, WC 0x100da080, C 0x100d0c30): rand() % the event count
// with no test, an animation with no events divides by 0 after the draw; the default mode draws and plays nothing
TEST_CASE("SEQUENCE SPEAKING: playOnOf on an animation with no events, rand() % 0 (strictCrash)") {
    freshSaves();
    platform::vfs().put("wavs/talk1.wav", makeWav(300));
    platform::vfs().put("t/test.seq",
                          "NAME = TEST\r\nTEST:TYPE = SEQUENCE\r\nTEST:MODE = PARAMETER\r\n"
                          "TEST:SEQEVENT:FIRST = 1\r\n\r\n"
                          "NAME = A\r\nA:TYPE = SPEAKING\r\nA:ANIMOFN = AN\r\nA:PREFIX = GADA\r\nA:WAVFN = TALK1\r\n"
                          "A:STARTING = FALSE\r\nA:ENDING = TRUE\r\nA:ADD TEST\r\n");
    AudioEnv e;
    auto a = std::make_unique<objects::Animo>(&e.scene, nullptr);
    a->setName("AN");
    auto* an = static_cast<objects::Animo*>(e.scene.adopt(std::move(a)));
    auto d = std::make_shared<engine::AnnData>();
    formats::AnnImage im;
    im.w = im.h = 1;
    d->file.images.push_back(im);
    an->attachPlayer(d);
    e.eng.anims().add(an);
    e.load({"OBJECT=SQ", "SQ:TYPE=SEQUENCE", "SQ:FILENAME=$T\\TEST.SEQ"});
    REQUIRE(an->numEvents() == 0);
    CHECK(abortsStrictAudio([&] { e.run("SQ^PLAY(\"FIRST\")"); }));
    const bool was = objects::strictMode();
    objects::strictMode() = false;
    e.run("SQ^PLAY(\"FIRST\")");
    CHECK_FALSE(an->isPlaying());
    objects::strictMode() = was;
}

// riu's CWindow::setMusicVolume 0x100a5c50 -> 0x10084160 -> CSndStream::setVolume 0x10090bb0: no stream or no buffer
// test, so SETMUSICVOLUME before the music has a buffer faults (S14_4_STARTRAKIETY); rikn 0x100e9650 / 0x100eca80,
// rikwa 0x100e96d0 / 0x100ecb00, riwc 0x100c8790 / 0x100d7c80 and ric 0x100bfa10 / 0x100cf720 test both
TEST_CASE("music: riu's CSndStream::setVolume 0x10090bb0 with no stream or buffer (strictCrash), the others skip it") {
    CHECK(engine::gameRiu.musicVolumeUnchecked);
    for (const engine::GameProfile* p : {&engine::gameRikn, &engine::gameRikwa, &engine::gameRiwc, &engine::gameRic, &engine::gameRisp})
        CHECK_FALSE(p->musicVolumeUnchecked);
    freshSaves();
    platform::vfs().put("a.wav", makeWav(2000));
    for (bool riu : {false, true}) {
        CAPTURE(riu);
        engine::GameProfile row = engine::game();
        row.musicVolumeUnchecked = riu;
        const engine::GameProfile* was = engine::swapGame(&row);
        {
            AudioEnv e;
            // no stream yet
            CHECK(abortsStrictAudio([&] { e.eng.setMusicVolume(-500); }) == riu);
            // a stream with no buffer: a file that does not open
            e.eng.startMusic("NOPE.WAV", true);
            REQUIRE(e.eng.musicStream());
            CHECK_FALSE(e.eng.musicStream()->opened());
            CHECK(abortsStrictAudio([&] { e.eng.setMusicVolume(-500); }) == riu);
            // the default mode skips both
            e.eng.setMusicVolume(-500);
            // with its buffer the volume is set in every game, strict too
            e.eng.startMusic("A.WAV", true);
            REQUIRE(e.eng.musicStream()->opened());
            CHECK_FALSE(abortsStrictAudio([&] { e.eng.setMusicVolume(-500); }));
            e.eng.setMusicVolume(-500);
            CHECK(e.eng.musicVolume() == -500);
        }
        engine::swapGame(was);
    }
}
#endif

TEST_CASE("sped up, sound keeps its pitch and its length in game time") {
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 44100;
    p->channels = 1;
    p->samples.resize(44100 * 4);
    for (size_t i = 0; i < p->samples.size(); i++) p->samples[i] = (int16_t)(8000.0 * std::sin(2 * 3.14159265358979 * 440.0 * (double)i / 44100.0));
    audio::Mixer m;
    m.play(p, 0, 0, false);
    m.setSpeed(4.0f);
    std::vector<int16_t> out(2048 * 2);
    m.mix(out.data(), 2048);
    // inside a piece, past its fades: 440 Hz, not four times that
    int crossings = 0;
    for (int f = 200; f < 1800; f++)
        if ((out[f * 2] < 0) != (out[(f + 1) * 2] < 0)) crossings++;
    double hz = crossings / 2.0 / (1600.0 / 44100.0);
    CHECK(hz > 400);
    CHECK(hz < 480);
    // and it has moved on four times as far: 4 s of sound is over after about 1 s
    m.mix(out.data(), 2048);
    CHECK(std::any_of(out.begin(), out.end(), [](int16_t v) { return v != 0; }));
    for (int i = 0; i < 22; i++) m.mix(out.data(), 2048);
    CHECK(std::all_of(out.begin(), out.end(), [](int16_t v) { return v == 0; }));
}

TEST_CASE("mixed ahead from a snapshot: the same samples, the voices unmoved, a change seen") {
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 22050;
    p->samples.resize(22050);
    for (size_t i = 0; i < p->samples.size(); i++) p->samples[i] = (int16_t)((i * 37) % 2000 - 1000);
    audio::Mixer m;
    m.play(p, -300, 500, true);
    uint64_t g = m.generation();
    auto s = m.snapshot();
    std::vector<int16_t> ahead(3000 * 2), real(3000 * 2);
    audio::Mixer::renderSnapshot(*s, ahead.data(), 3000);
    CHECK(m.mixedFrames() == 0);
    m.mix(real.data(), 3000);
    CHECK(ahead == real);
    CHECK(m.generation() == g);
    m.setSpeed(2.0f);
    CHECK(m.generation() != g);
}

// BLOOMOO_MIX_DUMP=dir: the voices and the mixed samples, for web/audioout.js's own mixing to be held against
TEST_CASE("mixer: samples and voices written out for the web's worklet") {
    const char* dir = std::getenv("BLOOMOO_MIX_DUMP");
    if (!dir) return;
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 22050;
    p->channels = 2;
    p->samples.resize(30000 * 2);
    for (size_t i = 0; i < p->samples.size(); i++) p->samples[i] = (int16_t)(((i * 7919) % 60001) - 30000);
    auto q = std::make_shared<audio::Pcm>();
    q->rate = 44100;
    q->samples.resize(5000);
    for (size_t i = 0; i < q->samples.size(); i++) q->samples[i] = (int16_t)(((i * 104729) % 50001) - 25000);
    for (float speed : {1.0f, 3.0f}) {
        audio::Mixer m;
        m.play(p, -700, 1300, true, 120);
        m.play(q, -150, -2600, false);
        m.setSpeed(speed);
        auto s = m.snapshot();
        std::vector<int16_t> out(40000 * 2);
        m.mix(out.data(), 40000);
        std::string name = std::string(dir) + "/mix" + std::to_string((int)speed);
        std::ofstream o(name + ".pcm", std::ios::binary);
        o.write((const char*)out.data(), (std::streamsize)(out.size() * 2));
        std::ofstream v(name + ".txt");
        v.precision(17);
        v << s->grainPhase << " " << s->speed << " " << s->gain << "\n";
        for (auto& [id, x] : s->voices)
            v << (x.pcm == p ? 1 : 2) << " " << x.pos << " " << x.step << " " << x.gl << " " << x.gr << " " << x.loop << " " << x.paused << " " << x.grainPos << "\n";
    }
    std::ofstream a(std::string(dir) + "/pcm1.raw", std::ios::binary);
    a.write((const char*)p->samples.data(), (std::streamsize)(p->samples.size() * 2));
    std::ofstream b(std::string(dir) + "/pcm2.raw", std::ios::binary);
    b.write((const char*)q->samples.data(), (std::streamsize)(q->samples.size() * 2));
}

namespace {
// a tas run's music as a sound card plays it (MusicStream::cursorOnClock): passes of 1000/60 ms on the game clock, the
// card's 735 frames a pass mixed `late` passes behind them (a turn that ran passes back to back: the clock ahead of the
// card) or, after `stallAt`, `stallPasses` passes the card plays on while the clock stands (a stall the host does not
// catch up). the frames heard as the file's frames: how many times what is heard is not the next frame of the file
struct TasMusicRun {
    int jumps = 0, heard = 0;
};
TasMusicRun tasMusic(int late, int stallAt = -1, int stallPasses = 0, int passes = 150) {
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 22050;
    p->samples.resize(22050 * 8);
    for (size_t i = 0; i < p->samples.size(); i++) p->samples[i] = (int16_t)(i % 30000);
    const bool was = engine::MusicStream::cursorOnClock();
    engine::MusicStream::cursorOnClock() = true;
    engine::ManualClock clk;
    audio::Mixer mx;
    mx.setDeviceless();
    TasMusicRun r;
    {
        engine::MusicStream m(p, clk, &mx);
        const uint32_t t0 = clk.t;
        m.play(true);
        std::vector<int16_t> out(735 * 2);
        int last = -1;
        auto card = [&] {
            mx.mix(out.data(), 735);
            // 22050 into 44100: each frame of the file twice
            for (int f = 0; f < 735; f++) {
                const int v = out[f * 2];
                if (last >= 0 && v != last && v != last + 1 && !(last == 29999 && v == 0)) r.jumps++;
                last = v;
                r.heard += v != 0;
            }
        };
        for (int k = 1; k <= passes; k++) {
            clk.t = t0 + (uint32_t)((uint64_t)k * 1000 / 60);
            // (a headless run's order: the card where the clock is at the refill)
            if (k > late) card();
            m.poll();
            if (k == stallAt)
                for (int s = 0; s < stallPasses; s++) card();
        }
        // the card's lag made up again at the end: the passes it owes
        for (int k = 0; k < late; k++) card();
    }
    engine::MusicStream::cursorOnClock() = was;
    return r;
}
}

TEST_CASE("tas music: the voice heard is the file's frames in order, the card behind the clock or a ring ahead of it") {
    // the card on the clock (a headless run's passes): nothing moved, nothing skipped
    auto on = tasMusic(0);
    CHECK(on.jumps == 0);
    CHECK(on.heard > 149 * 735);
    // passes run back to back at the music's start (a scene's or a relaunch's first passes): the card 17 to 50 ms
    // behind the clock. without the voice kept on the clock each refill wrote the next lap over the part of its 50 ms
    // the card had not played yet: two jumps a refill (before: 99 jumps in these 2.5 s at 1 and 2 passes, 50 at 3),
    // a crackle for as long as the music played. now one jump at most, then the file in order
    for (int late : {1, 2, 3, 4, 5}) CHECK(tasMusic(late).jumps <= 1);
    // the card on, the clock standing 70 passes (1.17 s, a stall not caught up): a ring ahead of the refills, the
    // last lap's segments heard (before: 73 jumps). a jump or two back to the clock
    CHECK(tasMusic(0, 40, 70).jumps <= 2);
    // a stall shorter than the ring's slack moves nothing
    CHECK(tasMusic(0, 40, 30).jumps == 0);
}
