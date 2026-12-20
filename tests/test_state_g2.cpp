// the graphics objects in a save state (g2 graphics): animations in the middle of an event, their clones and the
// animation manager, pictures sharing a CImage, pixels that are no file's any more, the canvas's draw list and
// background. each case: saved in one runtime, started from the state in another, both run on, and a state of each
// is the same bytes
#include <doctest.h>

#include "engine/game_core_risp.h"
#include "engine/runtime.h"
#include "engine/state/savestate.h"
#include "formats/ann.h"
#include "objects/animo.h"
#include "objects/image.h"
#include "objects/variable.h"
#include "audio/mixer.h"
#include "objects/sequence.h"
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

// a 16 bit PIK picture of one colour (CImage::Load's header, formats/image.cpp)
std::string pik(int w, int h, uint16_t colour) {
    std::string s("PIK\0", 4);
    int32_t head[9] = {w, h, 16, 0, 0, 0, 0, 0, 0};
    s.append((const char*)head, sizeof head);
    for (int i = 0; i < w * h; i++) s.append((const char*)&colour, 2);
    return s;
}

formats::AnnEvent event(const char* name, std::vector<int> images, int loopEnd, const char* sound = nullptr) {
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
        // the second frame's sound
        if (sound && i == 1) r.soundPtr = 1, r.sound = sound;
        e.frames.push_back(r);
    }
    return e;
}

// four frames of 6 x 4 and two events: RUN loops for ever over three of them, ONCE plays two and ends
std::string ann(std::vector<formats::AnnEvent> events = {event("RUN", {0, 1, 2}, 2), event("ONCE", {3, 1}, 0)}) {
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

struct Game {
    fs::path root = fs::temp_directory_path() / ("bloomoo_test_state_g2_" + std::to_string(::getpid()));
    Game() {
        fs::remove_all(root);
        fs::path sc = root / "dane" / "a" / "e" / "s";
        fs::create_directories(sc);
        fs::create_directories(root / "dane" / "a" / "e" / "o");
        std::ofstream(root / "dane" / "application.def")
            << "OBJECT=APP\nAPP:TYPE=APPLICATION\nAPP:PATH=a\nAPP:EPISODES=EP\nAPP:STARTWITH=EP\nOBJECT=EP\nEP:TYPE=EPISODE\nEP:PATH=a\\e\n"
               "EP:SCENES=SC,OTHER\nEP:STARTWITH=OTHER\nOBJECT=SC\nSC:TYPE=SCENE\nSC:PATH=a\\e\\s\nSC:BACKGROUND=BACK.IMG\n"
               "OBJECT=OTHER\nOTHER:TYPE=SCENE\nOTHER:PATH=a\\e\\o\n";
        std::ofstream(sc / "sc.cnv")
            << "OBJECT=AN\nAN:TYPE=ANIMO\nAN:FILENAME=WALK.ANN\nAN:TOCANVAS=TRUE\nAN:VISIBLE=TRUE\nAN:PRIORITY=4\nAN:FPS=20\n"
               "AN:ONFINISHED^ONCE={DONE^ADD(1);}\n"
               "OBJECT=AN2\nAN2:TYPE=ANIMO\nAN2:FILENAME=WALK.ANN\nAN2:TOCANVAS=TRUE\nAN2:VISIBLE=TRUE\nAN2:PRIORITY=2\n"
               "OBJECT=AN3\nAN3:TYPE=ANIMO\nAN3:FILENAME=WALK2.ANN\nAN3:TOCANVAS=TRUE\nAN3:VISIBLE=FALSE\nAN3:PRIORITY=2\n"
               "OBJECT=I1\nI1:TYPE=IMAGE\nI1:FILENAME=BOX.IMG\nI1:TOCANVAS=TRUE\nI1:VISIBLE=TRUE\nI1:PRIORITY=1\n"
               "OBJECT=I2\nI2:TYPE=IMAGE\nI2:FILENAME=BOX.IMG\nI2:TOCANVAS=TRUE\nI2:VISIBLE=TRUE\nI2:PRIORITY=1\n"
               "OBJECT=I3\nI3:TYPE=IMAGE\nI3:FILENAME=WIDE.IMG\nI3:TOCANVAS=TRUE\nI3:VISIBLE=TRUE\nI3:PRIORITY=3\n"
               "OBJECT=DONE\nDONE:TYPE=INTEGER\nDONE:VALUE=0\n"
               // ANS has a frame with a sound; SQ plays a file animation no ANIMO is, then speaks
               "OBJECT=ANS\nANS:TYPE=ANIMO\nANS:FILENAME=BEEP.ANN\nANS:TOCANVAS=TRUE\nANS:VISIBLE=FALSE\nANS:PRIORITY=6\nANS:FPS=10\n"
               // (w6 sweep riu risp) ANR's frame sound is a name with ';': risp picks one of the files at every play
               "OBJECT=ANR\nANR:TYPE=ANIMO\nANR:FILENAME=PICK.ANN\nANR:TOCANVAS=TRUE\nANR:VISIBLE=FALSE\nANR:PRIORITY=6\nANR:FPS=10\n"
               "OBJECT=SQ\nSQ:TYPE=SEQUENCE\nSQ:FILENAME=SQ.SEQ\nSQ:ONFINISHED={DONE^ADD(1000);}\n"
               "OBJECT=__INIT__\n__INIT__:TYPE=BEHAVIOUR\n__INIT__:CODE={AN^PLAY(\"RUN\");AN3^SETPOSITION(40,50);}\n";
        std::ofstream(sc / "walk.ann", std::ios::binary) << ann();
        std::ofstream(sc / "walk2.ann", std::ios::binary) << ann();
        std::ofstream(sc / "solo.ann", std::ios::binary) << ann();
        std::ofstream(sc / "beep.ann", std::ios::binary) << ann({event("BEEP", {0, 1, 2, 3}, 3, "F.WAV")});
        std::ofstream(sc / "pick.ann", std::ios::binary) << ann({event("BEEP", {0, 1, 2, 3}, 3, "F.WAV;SAY.WAV;F2.WAV")});
        std::ofstream(sc / "plain.ann", std::ios::binary) << ann({event("SHOW", {0, 1, 2, 3, 2, 1, 0, 1, 2, 3}, 0)});
        std::ofstream(sc / "talk.ann", std::ios::binary)
            // (one talk event: the two runtimes of a test draw from one generator, a pick among several would differ)
            << ann({event("T_START", {0, 1}, 0), event("T_1", {1, 2, 3}, 0), event("T_END", {1, 0}, 0)});
        std::ofstream(sc / "sq.seq") << "NAME = SQ\nSQ:TYPE = SEQUENCE\nSQ:MODE = SEQUENCE\nSQ:SEQEVENT:GO = 1\n"
                                        "NAME = A1\nA1:FILENAME = PLAIN.ANN\nA1:TYPE = SIMPLE\nA1:EVENT = SHOW\nA1:ADD = SQ\n"
                                        "NAME = SP\nSP:TYPE = SPEAKING\nSP:ANIMOFN = TALK.ANN\nSP:PREFIX = T\nSP:WAVFN = SAY.WAV\nSP:ADD = SQ\n";
        fs::create_directories(root / "wavs");
        std::ofstream(root / "wavs" / "f.wav", std::ios::binary) << rampWav(600, 22050, 7);
        std::ofstream(root / "wavs" / "say.wav", std::ios::binary) << rampWav(900, 22050, 3);
        std::ofstream(root / "wavs" / "f2.wav", std::ios::binary) << rampWav(700, 22050, 5);
        std::ofstream(sc / "solo.img", std::ios::binary) << pik(5, 5, 0x001f);
        std::ofstream(sc / "box.img", std::ios::binary) << pik(8, 8, 0xf800);
        std::ofstream(sc / "wide.img", std::ios::binary) << pik(40, 30, 0x07e0);
        std::ofstream(sc / "back.img", std::ios::binary) << pik(800, 600, 0x1234);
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

// (a mixer with no device, as the round trip's runs have: the voices move with the passes)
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
    objects::Image* image(const char* n) { return dynamic_cast<objects::Image*>(rt.currentScene()->getObject(n)); }
    // a pass and its picture, as the main loop's frame: a state is saved after the redraw, which leaves its own
    // marks on the objects (the frame last drawn, a queue's pixels, the background's wrapped place)
    void pass(int ms) {
        clk.t += ms;
        rt.frame(true);
        rt.composeNow();
        mixer.advance(ms * 441 / 10, nullptr);
    }
    // script calls between two frames, then the frame's redraw
    void run(const std::string& code) {
        script::Ctx ctx;
        ctx.cont = rt.currentScene();
        script::runText(code, ctx);
        // (a file just loaded is decoded in the background: the frame waits for it, as the main loop's does)
        settle(5000);
        rt.composeNow();
    }
    void begin() {
        REQUIRE(rt.boot());
        rt.currentEpisode()->gotoScene("SC");
        // (some passes on: the timer the left scene's unit removed is still in the list at the first, and such a
        // list is the timer part's to hold)
        for (int i = 0; i < 4; i++) pass(17);
        REQUIRE(rt.currentScene()->name() == "SC");
    }
    bool saved(Saved& s, Refusal* why = nullptr, std::vector<std::string>* missing = nullptr) {
        host.frame = (int32_t)rt.passCount;
        host.fixedClock = clk.t;
        host.headless = true;
        settle(5000);
        SaveCtx c(rt, host);
        bool ok = save(c, s);
        if (why) *why = c.why;
        if (missing) *missing = c.missing;
        INFO(c.why.text);
        return ok;
    }
};

// b started from a's state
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

// a state of each is the same, part by part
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
        const auto &da = fa.sections[i].data, &db = fb.sections[i].data;
        size_t at = 0;
        while (at < da.size() && at < db.size() && da[at] == db[at]) at++;
        // (the bytes around the first difference, not the whole part)
        std::string near;
        for (size_t k = at < 24 ? 0 : at - 24; k < at + 8 && k < da.size() && k < db.size(); k++)
            near += " " + std::to_string(da[k]) + (da[k] == db[k] ? "" : "/" + std::to_string(db[k]));
        INFO(tagName(fa.sections[i].tag) << " at " << at << " of " << da.size() << " and " << db.size() << ":" << near);
        CHECK((da == db));
    }
}

// both go on for n passes and stay the same
void goOn(Side& a, Side& b, int n) {
    for (int i = 0; i < n; i++) a.pass(17), b.pass(17);
    INFO("after " << n << " passes");
    sameState(a, b);
}

void roundTrip(Side& a, Side& b, int passes = 40) {
    Saved s;
    REQUIRE(a.saved(s));
    loaded(b, s.zip);
    sameState(a, b);
    goOn(a, b, passes);
}
}

TEST_CASE("save state g2: an animation in the middle of an event, a second ANIMO on its player, the frame timer's phase") {
    Game game;
    Side a, b;
    a.begin();
    for (int i = 0; i < 7; i++) a.pass(17);
    objects::Animo* an = a.animo("AN");
    REQUIRE(an);
    CHECK(an->isPlaying());
    // AN2 holds AN's player: one CAnimo6 per file in a scene
    CHECK(a.animo("AN2")->player() == an);
    Saved s;
    REQUIRE(a.saved(s));
    loaded(b, s.zip);
    objects::Animo* bn = b.animo("AN");
    CHECK(bn->isPlaying());
    CHECK(bn->ev == an->ev);
    CHECK(bn->frame == an->frame);
    CHECK(bn->image == an->image);
    CHECK(bn->drawnX() == an->drawnX());
    CHECK(b.animo("AN2")->player() == bn);
    CHECK(b.rt.anims().entries().size() == a.rt.anims().entries().size());
    for (size_t i = 0; i < a.rt.anims().entries().size(); i++) CHECK(b.rt.anims().entries()[i]->tick == a.rt.anims().entries()[i]->tick);
    sameState(a, b);
    // the next frame comes at the same pass in both
    for (int i = 0; i < 30; i++) {
        a.pass(17), b.pass(17);
        CHECK(bn->frame == an->frame);
        CHECK(bn->image == an->image);
    }
    sameState(a, b);
}

TEST_CASE("save state g2: an event that ends after the load raises its signal; pause, direction, a reversed event") {
    Game game;
    Side a, b;
    a.begin();
    SUBCASE("ONCE ends after the load") {
        a.run("AN^PLAY(\"ONCE\")");
        a.pass(17);
        roundTrip(a, b);
        CHECK(static_cast<objects::Variable*>(b.rt.currentScene()->getObject("DONE"))->value().i == 1);
    }
    SUBCASE("paused") {
        a.pass(60);
        a.run("AN^PAUSE()");
        roundTrip(a, b);
        CHECK(b.animo("AN")->state == 2);
        a.run("AN^RESUME()"), b.run("AN^RESUME()");
        goOn(a, b, 20);
    }
    SUBCASE("an event playReverse built") {
        a.run("AN3^SHOW()");
        a.run("AN3^PLAYREVERSE(\"ONCE\")");
        CHECK(a.animo("AN3")->numEvents() == 3);
        roundTrip(a, b, 3);
        CHECK(b.animo("AN3")->numEvents() == 3);
        CHECK(b.animo("AN3")->eventName(2) == "ONCE_reverse");
        // the built event is found again, not built twice
        a.run("AN3^PLAYREVERSE(\"ONCE\")"), b.run("AN3^PLAYREVERSE(\"ONCE\")");
        CHECK(b.animo("AN3")->numEvents() == 3);
        goOn(a, b, 20);
    }
    SUBCASE("a LOAD while AN2 holds AN's own player: the new one is no script object's") {
        a.run("AN^LOAD(\"SOLO.ANN\")");
        a.run("AN^PLAY(\"ONCE\")");
        REQUIRE(a.animo("AN")->player() != a.animo("AN"));
        CHECK(a.animo("AN2")->player() == a.animo("AN"));
        roundTrip(a, b);
        REQUIRE(b.animo("AN")->player() != b.animo("AN"));
        CHECK(b.animo("AN2")->player() == b.animo("AN"));
        CHECK(b.rt.anims().contains(b.animo("AN")->player()));
        // its ONFINISHED reached AN's handler in both
        CHECK(static_cast<objects::Variable*>(b.rt.currentScene()->getObject("DONE"))->value().i ==
              static_cast<objects::Variable*>(a.rt.currentScene()->getObject("DONE"))->value().i);
    }
    SUBCASE("hidden, moved, another priority, an opacity") {
        a.run("AN^HIDE()");
        a.run("AN3^SHOW()");
        a.run("AN3^SETPRIORITY(9)");
        a.run("AN3^SETOPACITY(100)");
        a.run("AN3^MOVE(5,6)");
        a.run("AN3^SETFRAME(\"RUN\",2)");
        roundTrip(a, b);
        CHECK_FALSE(b.animo("AN")->visible);
        CHECK(b.rt.canvas().priority(b.animo("AN3")) == 9);
        CHECK(b.rt.canvas().indexOf(b.animo("AN3")) == a.rt.canvas().indexOf(a.animo("AN3")));
    }
}

TEST_CASE("save state g2: clones are made again and share their original's frames; PLAYRAND entries") {
    Game game;
    Side a, b;
    a.begin();
    SUBCASE("clones") {
        a.run("AN3^SHOW()");
        a.run("AN3^CLONE(2)");
        a.run("AN3_2^SETPOSITION(100,120)");
        a.run("AN3_2^PLAY(\"RUN\")");
        a.run("AN3_1^SETFRAME(\"ONCE\",1)");
        for (int i = 0; i < 5; i++) a.pass(17);
        REQUIRE(a.animo("AN3_2"));
        roundTrip(a, b);
        REQUIRE(b.animo("AN3_2"));
        CHECK(b.animo("AN3_2")->isClone);
        CHECK(b.animo("AN3_2")->isPlaying());
        CHECK(b.animo("AN3")->cloneCount == 2);
        CHECK(b.rt.canvas().items().size() == a.rt.canvas().items().size());
        // the next CLONE takes the next name in both
        a.run("AN3^CLONE()"), b.run("AN3^CLONE()");
        CHECK(b.animo("AN3_3"));
        goOn(a, b, 10);
    }
    SUBCASE("a clone's frame changed in place is its original's too") {
        a.run("AN3^SHOW()");
        a.run("AN3^CLONE()");
        a.run("AN3_1^FLIPH()");
        roundTrip(a, b, 5);
        // one buffer in both: a write through the clone shows in the original
        formats::Bitmap* w = b.animo("AN3_1")->writableFrame();
        REQUIRE(w);
        w->px[0] = 0x4321;
        CHECK(b.animo("AN3")->currentBitmap()->px[0] == 0x4321);
    }
    SUBCASE("PLAYRAND") {
        a.run("AN3^PLAYRAND(30,2,\"ONCE\")");
        a.run("AN3^PLAYRAND(60,1,\"RUN\")");
        REQUIRE(a.animo("AN3")->randomEntries().size() == 2);
        a.pass(1100);
        Saved s;
        // the unit's list is made by the scene start here too: a list a script made is the timer part's
        REQUIRE(a.saved(s));
        loaded(b, s.zip);
        REQUIRE(b.animo("AN3")->randomEntries().size() == 2);
        CHECK(b.animo("AN3")->randomEntries()[0]->countdown == a.animo("AN3")->randomEntries()[0]->countdown);
        CHECK(objects::randomPlayableEntries(b.rt) == 2);
        sameState(a, b);
        for (int i = 0; i < 40; i++) a.pass(500), b.pass(500);
        sameState(a, b);
    }
}

TEST_CASE("save state g2: pictures of one file share a CImage; a LOAD of another file; pixels changed in place") {
    Game game;
    Side a, b;
    a.begin();
    CHECK(a.image("I2")->cimage() == a.image("I1"));
    SUBCASE("the shared CImage") {
        a.run("I2^SETPOSITION(30,40)");
        a.run("I1^SETOPACITY(77)");
        roundTrip(a, b, 3);
        CHECK(b.image("I2")->cimage() == b.image("I1"));
        CHECK(b.image("I1")->x == 30);
        CHECK(b.image("I1")->opacity == 77);
        // still the cache's pixels: nothing of them is in the state
        CHECK_FALSE(b.image("I1")->bitmapOwned());
    }
    SUBCASE("a LOAD gives I2 a CImage of its own") {
        a.run("I2^LOAD(\"WIDE.IMG\")");
        CHECK(a.image("I2")->cimage() != a.image("I1"));
        Saved s;
        Refusal why;
        // I2 now holds I3's listed CImage, a script object's
        REQUIRE(a.saved(s, &why));
        loaded(b, s.zip);
        CHECK(b.image("I2")->cimage() == b.image("I3"));
        sameState(a, b);
        goOn(a, b, 3);
    }
    SUBCASE("a LOAD while I2 holds I1's own CImage: the new one is no script object's") {
        a.run("I1^LOAD(\"SOLO.IMG\")");
        a.run("I1^SETPOSITION(9,8)");
        REQUIRE(a.image("I1")->cimage() != a.image("I1"));
        CHECK(a.image("I2")->cimage() == a.image("I1"));
        roundTrip(a, b, 3);
        REQUIRE(b.image("I1")->cimage() != b.image("I1"));
        CHECK(b.image("I2")->cimage() == b.image("I1"));
        CHECK(b.image("I1")->cimage()->x == 9);
        CHECK(b.image("I1")->cimage()->gfxWidth() == 5);
        CHECK(b.rt.canvas().contains(b.image("I1")->cimage()));
    }
    SUBCASE("flipped pixels are the state's, the flags with them") {
        a.run("I3^FLIPH()");
        formats::Bitmap* w = a.image("I3")->writableBitmap();
        REQUIRE(w);
        w->px[5] = 0xabcd;
        roundTrip(a, b, 3);
        CHECK(b.image("I3")->bitmapOwned());
        CHECK(b.image("I3")->flippedH);
        CHECK(b.image("I3")->bitmap()->px == a.image("I3")->bitmap()->px);
    }
    SUBCASE("an own copy still equal to the file is stored as the file") {
        REQUIRE(a.image("I3")->writableBitmap());
        Saved s;
        REQUIRE(a.saved(s));
        size_t pixl = 0;
        for (auto& [tag, n] : s.sizes)
            if (tag == "PIXL") pixl = n;
        CHECK(pixl < 200);
        loaded(b, s.zip);
        CHECK(b.image("I3")->bitmapOwned());
        CHECK(b.image("I3")->bitmap()->px == a.image("I3")->bitmap()->px);
        sameState(a, b);
    }
    SUBCASE("an animation drawn onto a picture: the queue, the backup, the picture's pixels") {
        a.run("AN3^SHOW()");
        a.run("AN3^SETPOSITION(2,3)");
        a.run("AN3^DRAWONTO(\"I3\")");
        for (int i = 0; i < 3; i++) a.pass(17);
        REQUIRE(a.image("I3")->queue.size() == 1);
        roundTrip(a, b, 5);
        REQUIRE(b.image("I3")->queue.size() == 1);
        CHECK(b.image("I3")->queue[0] == static_cast<gfx::Drawable*>(b.animo("AN3")));
        CHECK(b.image("I3")->bitmap()->px == a.image("I3")->bitmap()->px);
        // the queued animation moves on: the picture is redrawn from its backup in both
        a.run("AN3^SETFRAME(\"RUN\",1)"), b.run("AN3^SETFRAME(\"RUN\",1)");
        goOn(a, b, 3);
        CHECK(b.image("I3")->bitmap()->px == a.image("I3")->bitmap()->px);
    }
}

TEST_CASE("save state g2: the canvas's order among equal priorities, a background written into") {
    Game game;
    Side a, b;
    a.begin();
    SUBCASE("SETPRIORITY puts a picture behind its equals") {
        // I1 leaves its place in front of AN2 and AN3 and comes back after them
        a.run("I1^SETPRIORITY(2)");
        roundTrip(a, b, 3);
        REQUIRE(b.rt.canvas().items().size() == a.rt.canvas().items().size());
        CHECK(b.rt.canvas().indexOf(b.image("I1")) == a.rt.canvas().indexOf(a.image("I1")));
        CHECK(b.rt.canvas().priority(b.image("I1")) == 2);
    }
    SUBCASE("the scene's background is the file's: no pixels; written into: pixels") {
        Saved s;
        REQUIRE(a.saved(s));
        size_t pixl = 0;
        for (auto& [tag, n] : s.sizes)
            if (tag == "PIXL") pixl = n;
        CHECK(pixl < 200);
        REQUIRE(a.rt.canvas().background());
        a.rt.canvas().background()->px[7] = 0xffff;
        a.rt.canvas().backgroundWritten();
        a.rt.canvas().setBackgroundPos(-3, 2);
        a.rt.composeNow();
        roundTrip(a, b, 3);
        REQUIRE(b.rt.canvas().background());
        CHECK(b.rt.canvas().background()->px[7] == 0xffff);
        CHECK(b.rt.canvas().backgroundX() == a.rt.canvas().backgroundX());
        // written into: no file's pixels for another canvas or the next game (Canvas::bkgPixelsOf)
        CHECK(a.rt.canvas().bkgPixelsOf.empty());
        CHECK(b.rt.canvas().bkgPixelsOf.empty());
    }
    SUBCASE("a background only moved (the scene's mark gone, nothing drawn) is the file's pixels still") {
        REQUIRE(a.rt.canvas().background());
        CHECK(!a.rt.canvas().bkgPixelsOf.empty());
        a.rt.canvas().bkgFile.clear();
        a.rt.canvas().setBackgroundPos(-3, 2);
        a.rt.composeNow();
        roundTrip(a, b, 3);
        REQUIRE(b.rt.canvas().background());
        CHECK(b.rt.canvas().background()->px == a.rt.canvas().background()->px);
        CHECK(b.rt.canvas().bkgPixelsOf == a.rt.canvas().bkgPixelsOf);
        CHECK(b.rt.canvas().bkgFile.empty());
    }
}

TEST_CASE("save state g2: a frame's sound playing; a sequence's file animation mid event; a speaking node mid speech") {
    Game game;
    Side a, b;
    a.begin();
    SUBCASE("an ANIMO in an event with a frame sound still playing") {
        a.run("ANS^SHOW()");
        a.run("ANS^PLAY(\"BEEP\")");
        for (int i = 0; i < 9; i++) a.pass(17);
        // the second frame came and its CSound plays (600 ms)
        REQUIRE(a.animo("ANS")->soundSlot());
        CHECK(a.animo("ANS")->soundSlot()->isPlaying());
        roundTrip(a, b, 60);
        REQUIRE(b.animo("ANS")->soundSlot());
        CHECK(b.animo("ANS")->soundSlot()->isPlaying() == a.animo("ANS")->soundSlot()->isPlaying());
        CHECK(b.rt.sounds().list().size() == a.rt.sounds().list().size());
    }
    SUBCASE("a SIMPLE node's file animation in the middle of its event") {
        a.run("SQ^PLAY(\"GO\")");
        for (int i = 0; i < 12; i++) a.pass(17);
        CHECK(a.var("DONE") == 0);
        roundTrip(a, b, 20);
        // on through the speech to the sequence's end, in both
        int guard = 0;
        while (a.var("DONE") < 1000 && guard++ < 400) a.pass(17), b.pass(17);
        CHECK(a.var("DONE") >= 1000);
        CHECK(b.var("DONE") == a.var("DONE"));
        sameState(a, b);
    }
    SUBCASE("a SPEAKING node in the middle of its wav") {
        a.run("SQ^PLAY(\"GO\")");
        int guard = 0;
        // past A1's ten frames, into the speech
        for (int i = 0; i < 50; i++) a.pass(17);
        CHECK(a.var("DONE") == 0);
        roundTrip(a, b, 10);
        while (a.var("DONE") < 1000 && guard++ < 400) a.pass(17), b.pass(17);
        CHECK(a.var("DONE") >= 1000);
        CHECK(b.var("DONE") == a.var("DONE"));
        sameState(a, b);
    }
}

TEST_CASE("save state g2: risp's frame sound of a name with ';' is the file rand picked at its play (w6 sweep riu risp)") {
    struct Risp {
        std::string was = engine::game().key;
        Risp() {
            REQUIRE(engine::setGame("risp"));
            // (the unit is the process's: scenes of earlier tests' runtimes are gone)
            engine::unitRisp().scenes.clear();
        }
        ~Risp() { engine::setGame(was); }
    } risp;
    Game game;
    Side a, b;
    a.begin();
    a.run("ANR^SHOW()");
    // some draws first, so the pick is not the first of a fresh generator
    for (int i = 0; i < 5; i++) objects::crtRand();
    a.run("ANR^PLAY(\"BEEP\")");
    for (int i = 0; i < 9; i++) a.pass(17);
    REQUIRE(a.animo("ANR")->soundSlot());
    REQUIRE(a.animo("ANR")->soundSlot()->data());
    CHECK(a.animo("ANR")->soundSlot()->isPlaying());
    const std::string picked = a.animo("ANR")->soundSlot()->data()->source;
    // risp's unit is one for the process: a goes on to its end before b starts from the state
    Saved at, enda, endb;
    REQUIRE(a.saved(at));
    for (int i = 0; i < 30; i++) a.pass(17);
    const bool playing = a.animo("ANR")->soundSlot() && a.animo("ANR")->soundSlot()->isPlaying();
    const size_t players = a.rt.sounds().list().size();
    REQUIRE(a.saved(enda));
    loaded(b, at.zip);
    REQUIRE(b.animo("ANR")->soundSlot());
    REQUIRE(b.animo("ANR")->soundSlot()->data());
    CHECK(b.animo("ANR")->soundSlot()->data()->source == picked);
    for (int i = 0; i < 30; i++) b.pass(17);
    CHECK((b.animo("ANR")->soundSlot() && b.animo("ANR")->soundSlot()->isPlaying()) == playing);
    CHECK(b.rt.sounds().list().size() == players);
    REQUIRE(b.saved(endb));
    File fa, fb;
    Refusal w;
    REQUIRE(readZip(enda.zip, "", fa, w));
    REQUIRE(readZip(endb.zip, "", fb, w));
    REQUIRE(fa.sections.size() == fb.sections.size());
    for (size_t k = 0; k < fa.sections.size(); k++) {
        INFO(tagName(fa.sections[k].tag));
        CHECK((fa.sections[k].data == fb.sections[k].data));
    }
}
