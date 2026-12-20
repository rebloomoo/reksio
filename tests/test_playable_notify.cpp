// CPlayable::notify: the notifier list cloned before anyone is told (N 0x100ddbf0, W 0x100ddc70, WC 0x100ccf60,
// C 0x100c4080) against riu's 0x10086a00 and risp's 0x10047c10, which walk the live list. riwc CS_STARYKRETES:
// STKRETES3 ONFINISHED^WCHODZI starts a SPEAKING node with STARTING = TRUE, whose play adds its notifier to the
// same animation while that finish is told; the dll plays GADA_START first, the node's notifier does not hear
// WCHODZI's finish
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "formats/ann.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <filesystem>

using namespace bloomoo;
using objects::Container;

namespace {
std::string wav(int ms, int rate = 22050) {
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

std::shared_ptr<engine::AnnData> kretAnn() {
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
    ev("WCHODZI", 2);
    ev("GADA_START", 3);
    ev("GADA_1", 2);
    ev("GADA_STOP", 1);
    return d;
}

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Variable* log;
    objects::Animo* an = nullptr;
    Env() {
        auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_playable_notify";
        std::filesystem::remove_all(dir);
        platform::vfs().setSaveDir(dir.string());
        platform::vfs().putDir("t");
        platform::vfs().put("wavs/talk1.wav", wav(2000));
        platform::vfs().put("t/seqcs.seq", "NAME = SEQCS\r\nSEQCS:TYPE = SEQUENCE\r\nSEQCS:MODE = SEQUENCE\r\n"
                                          "SEQCS:SEQEVENT:PLAY = 1\r\n\r\n"
                                          "NAME = N1\r\nN1:TYPE = SPEAKING\r\nN1:ANIMOFN = KRET\r\nN1:PREFIX = GADA\r\n"
                                          "N1:WAVFN = TALK1\r\nN1:STARTING = TRUE\r\nN1:ENDING = TRUE\r\nN1:ADD SEQCS\r\n");
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto lv = std::make_unique<objects::Variable>(&scene, "LOG", script::VType::Str);
        log = static_cast<objects::Variable*>(scene.adopt(std::move(lv)));
        load({"OBJECT=KRET", "KRET:TYPE=ANIMO", "OBJECT=SEQCS", "SEQCS:TYPE=SEQUENCE", "SEQCS:FILENAME=$T\\SEQCS.SEQ",
              "KRET:ONFINISHED^WCHODZI={LOG^SET([LOG+\"w\"]);SEQCS^PLAY(\"PLAY\");}",
              "KRET:ONSTARTED^GADA_START={LOG^SET([LOG+\"s\"]);}", "KRET:ONFINISHED^GADA_START={LOG^SET([LOG+\"S\"]);}",
              "KRET:ONSTARTED^GADA_1={LOG^SET([LOG+\"1\"]);}"});
        an = static_cast<objects::Animo*>(scene.getObject("KRET"));
        REQUIRE(an);
        an->attach(kretAnn());
    }
    void load(const std::vector<std::string>& lines) {
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    void tick(int ms) {
        clk.t += ms;
        eng.timers().poll();
        eng.anims().domodal();
        eng.sounds().domodal();
    }
    std::string logged() const { return log->value().s; }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
};
}  // namespace

TEST_CASE("CPlayable::notify WC 0x100ccf60: a speaking node started from ONFINISHED does not hear that finish, its START plays first") {
    struct Swap {
        const engine::GameProfile* was = engine::swapGame(&engine::gameRiwc);
        ~Swap() { engine::swapGame(was); }
    } swap;
    {
        Env e;
        e.run("KRET^PLAY(\"WCHODZI\")");
        for (int i = 0; i < 40; i++) e.tick(50);
        std::string l = e.logged();
        // WCHODZI's finish starts the node: GADA_START starts and finishes before the first talk event
        REQUIRE(l.size() >= 4);
        CHECK(l.substr(0, 4) == "wsS1");
    }
}

TEST_CASE("CPlayable::notify: the clone in kn / wa / wc / c8, the live list in riu 0x10086a00 and risp 0x10047c10") {
    CHECK_FALSE(engine::gameRikn.playableNotifyLive);
    CHECK_FALSE(engine::gameRikwa.playableNotifyLive);
    CHECK_FALSE(engine::gameRiwc.playableNotifyLive);
    CHECK_FALSE(engine::ricRow().playableNotifyLive);
    CHECK(engine::riuRow().playableNotifyLive);
    CHECK(engine::rispRow().playableNotifyLive);
}

// CSpeakingAnimation::play (N 0x100e1a70, WC 0x100dac60, C 0x100d1810) adds its notifier to the sound first; apply
// (N 0x100e0ed0, WC 0x100daa30, C 0x100d15e0) adds none and stop (N 0x100e1120, WC 0x100daea0, C 0x100d1a50) takes
// it off. riwc ARCADE: SEQBLANK's node talks over the scene SOUND SNDATGOAL and is played from SNDATGOAL's own
// ONFINISHED; the clone of that sound's list (WC 0x100ccf60) is taken before the node listens, so the node does not
// finish at once (the port raised SEQBLANK ONFINISHED one pass later)
TEST_CASE("CSpeakingAnimation::play WC 0x100dac60: a node played from its scene SOUND's ONFINISHED does not hear that finish") {
    struct Swap {
        const engine::GameProfile* was = engine::swapGame(&engine::gameRiwc);
        ~Swap() { engine::swapGame(was); }
    } swap;
    Env e;
    platform::vfs().put("t/seqb.seq", "NAME = SEQB\r\nSEQB:TYPE = SEQUENCE\r\nSEQB:MODE = PARAMETER\r\n"
                                      "SEQB:SEQEVENT:N2 = 1\r\n\r\n"
                                      "NAME = N2\r\nN2:TYPE = SPEAKING\r\nN2:ANIMOFN = KRET\r\nN2:PREFIX = GADA\r\n"
                                      "N2:WAVFN = SNDA\r\nN2:STARTING = TRUE\r\nN2:ENDING = TRUE\r\nN2:ADD SEQB\r\n");
    e.load({"OBJECT=SNDA", "SNDA:TYPE=SOUND", "SNDA:FILENAME=TALK1.WAV", "OBJECT=VB", "VB:TYPE=BOOL", "VB:VALUE=FALSE",
            "OBJECT=SEQB", "SEQB:TYPE=SEQUENCE", "SEQB:FILENAME=$T\\SEQB.SEQ",
            "SNDA:ONFINISHED={LOG^SET([LOG+\"f\"]);@IF(\"VB\",\"_\",\"FALSE\",\"BPLAY\",\"\");}",
            "OBJECT=BPLAY", "BPLAY:TYPE=BEHAVIOUR", "BPLAY:CODE={VB^SET(TRUE);SEQB^PLAY(\"N2\");}",
            "SEQB:ONFINISHED={LOG^SET([LOG+\"F\"]);}"});
    e.run("SNDA^PLAY()");
    for (int i = 0; i < 41; i++) e.tick(50);
    REQUIRE(e.logged().size() >= 1);
    CHECK(e.logged()[0] == 'f');
    for (int i = 0; i < 10; i++) e.tick(50);
    // GADA_START, then the talk over the sound loaded again: no finish of the node
    CHECK(e.logged().substr(0, 4) == "fsS1");
    CHECK(e.logged().find('F') == std::string::npos);
}
