// the ric sweep's fixes. each case: saved in one runtime, started from the state in
// another, both run on, and a state of each is the same bytes
#include <doctest.h>

#include "audio/mixer.h"
#include "engine/runtime.h"
#include "engine/state/savestate.h"
#include "formats/ann.h"
#include "objects/animo.h"
#include "objects/sequence.h"
#include "objects/variable.h"
#include "platform/vfs.h"
#include "rampwav.h"
#include "script/interp.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <unistd.h>

using namespace bloomoo;
using namespace bloomoo::engine::state;

namespace {
namespace fs = std::filesystem;

formats::AnnEvent event(const char* name, std::vector<int> images, int loopEnd) {
    formats::AnnEvent e;
    e.raw.assign(0x43, 0);
    std::memcpy(e.raw.data(), name, std::strlen(name) + 1);
    uint16_t n = (uint16_t)images.size(), end = (uint16_t)loopEnd;
    std::memcpy(e.raw.data() + 0x20, &n, 2);
    std::memcpy(e.raw.data() + 0x28, &end, 2);
    e.imageIndex = images;
    for (size_t i = 0; i < images.size(); i++) {
        formats::AnnFrameRef r;
        r.namePtr = 1;
        r.name = std::string(name) + std::to_string(i);
        r.dx = (int16_t)(3 * i);
        r.dy = (int16_t)i;
        e.frames.push_back(r);
    }
    return e;
}

std::string ann(std::vector<formats::AnnEvent> events) {
    formats::AnnSaveAnimo a;
    a.fps = 20;
    a.events = std::move(events);
    for (int i = 0; i < 4; i++) {
        formats::AnnSaveFrame f;
        f.w = 6, f.h = 4, f.x = 10 * i, f.y = 5;
        for (int k = 0; k < 24; k++) f.data.push_back((uint8_t)(0x11 * (i + 1))), f.data.push_back((uint8_t)k);
        a.frames.push_back(f);
    }
    return formats::animoSave3(a, 0);
}

// ric's arcade in small: T0 and T1 are one file's player (T0's own), CH is the character a room's script loads a
// file into, SQ speaks with CH (its SPEAKING node names the scene ANIMO)
struct Game {
    fs::path root = fs::temp_directory_path() / ("bloomoo_test_state_w9_" + std::to_string(::getpid()));
    Game() {
        fs::remove_all(root);
        fs::path sc = root / "dane" / "a" / "e" / "s";
        fs::create_directories(sc);
        std::ofstream(root / "dane" / "application.def")
            << "OBJECT=APP\nAPP:TYPE=APPLICATION\nAPP:PATH=a\nAPP:EPISODES=EP\nAPP:STARTWITH=EP\nOBJECT=EP\nEP:TYPE=EPISODE\nEP:PATH=a\\e\n"
               "EP:SCENES=SC\nEP:STARTWITH=SC\nOBJECT=SC\nSC:TYPE=SCENE\nSC:PATH=a\\e\\s\n";
        std::ofstream(sc / "sc.cnv")
            << "OBJECT=T0\nT0:TYPE=ANIMO\nT0:FILENAME=TEMPLATE.ANN\nT0:TOCANVAS=TRUE\nT0:VISIBLE=TRUE\nT0:PRIORITY=2\n"
               "OBJECT=T1\nT1:TYPE=ANIMO\nT1:FILENAME=TEMPLATE.ANN\nT1:TOCANVAS=TRUE\nT1:VISIBLE=TRUE\nT1:PRIORITY=2\n"
               "OBJECT=CH\nCH:TYPE=ANIMO\nCH:FILENAME=PIXEL.ANN\nCH:TOCANVAS=TRUE\nCH:VISIBLE=TRUE\nCH:PRIORITY=5\n"
               "OBJECT=DONE\nDONE:TYPE=INTEGER\nDONE:VALUE=0\n"
               "OBJECT=SQ\nSQ:TYPE=SEQUENCE\nSQ:FILENAME=SQ.SEQ\nSQ:ONFINISHED={DONE^ADD(1);}\n";
        auto talk = [] { return ann({event("T_START", {0, 1}, 0), event("T_1", {1, 2, 3}, 0), event("T_END", {1, 0}, 0)}); };
        std::ofstream(sc / "template.ann", std::ios::binary) << talk();
        std::ofstream(sc / "pixel.ann", std::ios::binary) << talk();
        std::ofstream(sc / "who.ann", std::ios::binary) << talk();
        std::ofstream(sc / "sq.seq") << "NAME = SQ\nSQ:TYPE = SEQUENCE\nSQ:MODE = SEQUENCE\nSQ:SEQEVENT:GO = 1\n"
                                        "NAME = SP\nSP:TYPE = SPEAKING\nSP:ANIMOFN = CH\nSP:PREFIX = T\nSP:WAVFN = SAY.WAV\nSP:ADD = SQ\n";
        fs::create_directories(root / "wavs");
        std::ofstream(root / "wavs" / "say.wav", std::ios::binary) << rampWav(900, 22050, 3);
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

struct Side {
    audio::Mixer mixer;
    engine::ManualClock clk;
    engine::Runtime rt{&clk};
    HostLoop host;
    Side() {
        mixer.setManual(true);
        rt.setMixer(&mixer);
    }
    ~Side() { rt.setMixer(nullptr); }
    int var(const char* n) { return static_cast<objects::Variable*>(rt.currentScene()->getObject(n))->value().i; }
    objects::Animo* animo(const char* n) { return dynamic_cast<objects::Animo*>(rt.currentScene()->getObject(n)); }
    void pass(int ms) {
        clk.t += ms;
        rt.frame(true);
        rt.composeNow();
        mixer.advance(ms * 441 / 10, nullptr);
    }
    void run(const std::string& code) {
        script::Ctx ctx;
        ctx.cont = rt.currentScene();
        script::runText(code, ctx);
        settle(5000);
        rt.composeNow();
    }
    bool saved(Saved& s, std::string* why = nullptr) {
        host.frame = (int32_t)rt.passCount;
        host.fixedClock = clk.t;
        host.headless = true;
        settle(5000);
        SaveCtx c(rt, host);
        bool ok = save(c, s);
        if (why) *why = c.why.text;
        INFO(c.why.text);
        return ok;
    }
};

void loaded(Side& b, const std::string& zip) {
    Opened st;
    Refusal why;
    REQUIRE(open(zip, engine::game().key, st, why));
    LoadCtx c(b.rt, b.host);
    bool ok = start(c, "dane/application.def", st);
    INFO(c.why.text);
    REQUIRE(ok);
    b.clk.t = b.host.fixedClock;
}

void sameState(Side& a, Side& b) {
    Saved sa, sb;
    REQUIRE(a.saved(sa));
    REQUIRE(b.saved(sb));
    File fa, fb;
    Refusal w;
    REQUIRE(readZip(sa.zip, "", fa, w));
    REQUIRE(readZip(sb.zip, "", fb, w));
    REQUIRE(fa.sections.size() == fb.sections.size());
    for (size_t i = 0; i < fa.sections.size(); i++) {
        INFO(tagName(fa.sections[i].tag));
        CHECK((fa.sections[i].data == fb.sections[i].data));
    }
}
}

// ric ARCADE after a room change: ANNOBJECT0's own player is TEMPLATE.ANN's and 64 others hold it, so its LOAD of
// the room's character makes a CAnimo6 of its own; ANNCHARACTER's LOAD of the same file gets that one from the
// unit's resources, and SEQBLANK's speaking node follows ANNCHARACTER to it. the fresh start makes none of that
TEST_CASE("state w9: a speaking node on a player another ANIMO's LOAD made, at rest and mid speech") {
    Game game;
    Side a, b;
    REQUIRE(a.rt.boot());
    for (int i = 0; i < 4; i++) a.pass(17);
    a.run("T0^LOAD(\"WHO.ANN\")");
    a.run("CH^LOAD(\"WHO.ANN\")");
    // T0 holds a player that is not its own, CH shares it
    REQUIRE(a.animo("T0")->player() != a.animo("T0"));
    REQUIRE(a.animo("CH")->player() == a.animo("T0")->player());
    a.pass(17);
    SUBCASE("at rest") {}
    SUBCASE("mid speech") {
        a.run("SQ^PLAY(\"GO\")");
        for (int i = 0; i < 20; i++) a.pass(17);
        CHECK(a.var("DONE") == 0);
    }
    Saved s;
    REQUIRE(a.saved(s));
    loaded(b, s.zip);
    CHECK(b.animo("CH")->player() == b.animo("T0")->player());
    CHECK(b.animo("T0")->player() != b.animo("T0"));
    sameState(a, b);
    a.run("SQ^PLAY(\"GO\")");
    b.run("SQ^PLAY(\"GO\")");
    int guard = 0;
    while (a.var("DONE") < 1 && guard++ < 400) a.pass(17), b.pass(17);
    CHECK(a.var("DONE") >= 1);
    CHECK(b.var("DONE") == a.var("DONE"));
    sameState(a, b);
}
