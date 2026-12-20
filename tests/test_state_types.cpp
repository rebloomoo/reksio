// the remaining object types in a save state (w1 types): a PATTERN's cells, a SCROLL, a PATH walked by a PATH
// filter, fades and waves under way, a VIRTUALGRAPHICSOBJECT, a GRBUFFER's stamps, a CANVAS, a MOVIE's fields, the
// background written into, a SEQUENCE loaded twice, players and CImages let go of. each case: saved in one runtime,
// started from the state in another, both run on, and a state of each is the same bytes
#include <doctest.h>

#include "audio/mixer.h"
#include "engine/runtime.h"
#include "engine/state/savestate.h"
#include "formats/ann.h"
#include "objects/animo.h"
#include "objects/canvasobj.h"
#include "objects/filter.h"
#include "objects/grbuffer.h"
#include "objects/image.h"
#include "objects/pattern.h"
#include "objects/sequence.h"
#include "objects/variable.h"
#include "objects/vgo.h"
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

std::string pik(int w, int h, uint16_t colour) {
    std::string s("PIK\0", 4);
    int32_t head[9] = {w, h, 16, 0, 0, 0, 0, 0, 0};
    s.append((const char*)head, sizeof head);
    for (int i = 0; i < w * h; i++) s.append((const char*)&colour, 2);
    return s;
}

// four frames of 6 x 4, one looping event
std::string ann() {
    formats::AnnEvent e;
    e.raw.assign(0x43, 0);
    std::memcpy(e.raw.data(), "RUN", 4);
    uint16_t n = 3, end = 2;
    std::memcpy(e.raw.data() + 0x20, &n, 2);
    std::memcpy(e.raw.data() + 0x28, &end, 2);
    e.imageIndex = {0, 1, 2};
    for (int i = 0; i < 3; i++) {
        formats::AnnFrameRef r;
        r.namePtr = 1;
        r.name = "RUN" + std::to_string(i);
        e.frames.push_back(r);
    }
    formats::AnnSaveAnimo a;
    a.fps = 20;
    a.events = {e};
    for (int i = 0; i < 4; i++) {
        formats::AnnSaveFrame f;
        f.w = 6, f.h = 4, f.x = 10 * i, f.y = 5;
        for (int k = 0; k < 24; k++) f.data.push_back((uint8_t)(0x11 * (i + 1))), f.data.push_back((uint8_t)k);
        a.frames.push_back(f);
    }
    return formats::animoSave3(a, 0);
}

struct Game {
    fs::path root = fs::temp_directory_path() / ("bloomoo_test_state_types_" + std::to_string(::getpid()));
    Game() {
        fs::remove_all(root);
        fs::path sc = root / "dane" / "a" / "e" / "s";
        fs::create_directories(sc);
        fs::create_directories(root / "dane" / "a" / "e" / "o");
        std::ofstream(root / "dane" / "application.def")
            << "OBJECT=APP\nAPP:TYPE=APPLICATION\nAPP:PATH=a\nAPP:EPISODES=EP\nAPP:STARTWITH=EP\nOBJECT=EP\nEP:TYPE=EPISODE\nEP:PATH=a\\e\n"
               "EP:SCENES=SC,OTHER\nEP:STARTWITH=OTHER\nOBJECT=SC\nSC:TYPE=SCENE\nSC:PATH=a\\e\\s\nSC:BACKGROUND=BACK.IMG\n"
               "OBJECT=OTHER\nOTHER:TYPE=SCENE\nOTHER:PATH=a\\e\\o\n";
        std::string cnv;
        const char* names[] = {"I1", "I2", "I3", "I4", "I5"};
        for (int i = 0; i < 5; i++)
            cnv += std::string("OBJECT=") + names[i] + "\n" + names[i] + ":TYPE=IMAGE\n" + names[i] + ":FILENAME=P" + std::to_string(i + 1) + ".IMG\n" +
                   names[i] + ":TOCANVAS=TRUE\n" + names[i] + ":VISIBLE=TRUE\n" + names[i] + ":PRIORITY=2\n";
        cnv += "OBJECT=AN\nAN:TYPE=ANIMO\nAN:FILENAME=WALK.ANN\nAN:TOCANVAS=TRUE\nAN:VISIBLE=TRUE\nAN:PRIORITY=4\nAN:FPS=20\n"
               "OBJECT=AN2\nAN2:TYPE=ANIMO\nAN2:FILENAME=WALK.ANN\nAN2:TOCANVAS=TRUE\nAN2:VISIBLE=TRUE\nAN2:PRIORITY=2\n"
               "OBJECT=I6\nI6:TYPE=IMAGE\nI6:FILENAME=P1.IMG\nI6:TOCANVAS=TRUE\nI6:VISIBLE=TRUE\nI6:PRIORITY=2\n"
               "OBJECT=CANVASOBSERVER\nCANVASOBSERVER:TYPE=CANVAS_OBSERVER\n"
               "OBJECT=DONE\nDONE:TYPE=INTEGER\nDONE:VALUE=0\nOBJECT=H\nH:TYPE=INTEGER\nH:VALUE=0\n"
               "OBJECT=PAT\nPAT:TYPE=PATTERN\nPAT:TOCANVAS=TRUE\nPAT:VISIBLE=TRUE\nPAT:PRIORITY=3\nPAT:LAYERS=0\nPAT:WIDTH=40\nPAT:HEIGHT=40\n"
               "PAT:GRIDX=20\nPAT:GRIDY=20\n"
               "OBJECT=SCR\nSCR:TYPE=SCROLL\nSCR:VIEWPORT=10,10,200,200\n"
               "OBJECT=V1\nV1:TYPE=VECTOR\nV1:SIZE=2\nV1:VALUE=40,10\nOBJECT=V2\nV2:TYPE=VECTOR\nV2:SIZE=2\nV2:VALUE=-20,60\n"
               "OBJECT=PTH\nPTH:TYPE=PATH\nPTH:NODES=V1,V2\n"
               "OBJECT=FP\nFP:TYPE=FILTER\nFP:ACTION=PATH\n"
               "OBJECT=FF\nFF:TYPE=FILTER\nFF:ACTION=FADEIN\nFF:ONFINISHED={DONE^ADD(1);}\n"
               "OBJECT=FW\nFW:TYPE=FILTER\nFW:ACTION=WAVING\nOBJECT=FWA\nFWA:TYPE=FILTER\nFWA:ACTION=WATER\n"
               "OBJECT=VG\nVG:TYPE=VIRTUALGRAPHICSOBJECT\nVG:TOCANVAS=TRUE\nVG:VISIBLE=TRUE\nVG:PRIORITY=5\n"
               "OBJECT=GB\nGB:TYPE=GRBUFFER\nGB:SOURCE=I1\nGB:DESTINY=BACKGROUND\n"
               "OBJECT=CV\nCV:TYPE=CANVAS\nCV:WIDTH=32\nCV:HEIGHT=24\nCV:ALPHA=TRUE\nCV:BACKGROUND=TRUE\nCV:PRIORITY=6\n"
               "OBJECT=MV\nMV:TYPE=MOVIE\nMV:PRIORITY=1\nMV:POSITION=5,7\n"
               "OBJECT=SQ\nSQ:TYPE=SEQUENCE\nSQ:FILENAME=SQ.SEQ\n"
               "OBJECT=__INIT__\n__INIT__:TYPE=BEHAVIOUR\n__INIT__:CODE={AN^PLAY(\"RUN\");I2^SETPOSITION(60,10);I3^SETPOSITION(100,100);"
               "I4^SETPOSITION(200,40);I5^SETPOSITION(300,60);}\n";
        std::ofstream(sc / "sc.cnv") << cnv;
        std::ofstream(sc / "walk.ann", std::ios::binary) << ann();
        std::ofstream(sc / "plain.ann", std::ios::binary) << ann();
        std::ofstream(sc / "sq.seq") << "NAME = SQ\nSQ:TYPE = SEQUENCE\nSQ:MODE = SEQUENCE\nSQ:SEQEVENT:GO = 1\n"
                                        "NAME = A1\nA1:FILENAME = PLAIN.ANN\nA1:TYPE = SIMPLE\nA1:EVENT = RUN\nA1:ADD = SQ\n";
        const uint16_t colours[] = {0xf800, 0x07e0, 0x07ff, 0xf81f, 0xffe0};
        for (int i = 0; i < 5; i++) std::ofstream(sc / ("p" + std::to_string(i + 1) + ".img"), std::ios::binary) << pik(16 + 4 * i, 12, colours[i]);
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
        // (runText takes one statement)
        for (size_t at = 0; at < code.size();) {
            size_t end = code.find(';', at);
            if (end == std::string::npos) end = code.size();
            if (end > at) script::runText(code.substr(at, end - at), ctx);
            at = end + 1;
        }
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


namespace {
// the size of a part of a state
size_t partSize(const std::string& zip, const char* tag) {
    File f;
    Refusal w;
    REQUIRE(readZip(zip, "", f, w));
    for (auto& s : f.sections)
        if (tagName(s.tag) == tag) return s.data.size();
    return 0;
}
}

TEST_CASE("save state types: pattern cells, a scroll, a path filter and a fade under way, a vgo, a canvas, a movie") {
    Game game;
    Side a, b;
    a.begin();
    a.run("PAT^ADD(\"A\",0,0,\"I1\",7);PAT^ADD(\"B\",1,1,\"I2\",9);PAT^SETPOSITION(400,300);SCR^ADD(\"I3\");SCR^SCROLLDOWN(15);"
          "FP^SETPROPERTY(\"PATHDEF\",\"PTH\");FP^LINK(\"I4\");FP^START(\"I4\");FF^SETPROPERTY(\"SPEED\",\"1.5\");FF^LINK(\"AN\");FF^START(\"AN\");"
          "VG^SETSOURCE(\"I3\");VG^SETMASK(\"AN\");VG^SETPOSITION(500,300);CV^ADD(\"I5\",1);CV^DRAW(\"I1\",2,2);CV^SETPOSITION(40,320);"
          "MV^SETLOOP(3,9);MV^SETPOSITION(30,40);PTH^SETPROPERTY(\"DENSITY\",\"2.5\");");
    for (int i = 0; i < 5; i++) a.pass(17);
    auto* pat = dynamic_cast<objects::PatternObject*>(a.rt.currentScene()->getObject("PAT"));
    auto* fp = dynamic_cast<objects::Filter*>(a.rt.currentScene()->getObject("FP"));
    REQUIRE(pat);
    REQUIRE(fp);
    CHECK(pat->layers == 1);
    CHECK(pat->lists[0].size() == 2);
    REQUIRE(fp->filter()->records().size() == 1);
    CHECK(fp->filter()->records()[0]->running);
    Saved s;
    REQUIRE(a.saved(s));
    loaded(b, s.zip);
    auto* bpat = dynamic_cast<objects::PatternObject*>(b.rt.currentScene()->getObject("PAT"));
    auto* bfp = dynamic_cast<objects::Filter*>(b.rt.currentScene()->getObject("FP"));
    REQUIRE(bpat->lists[0].size() == 2);
    CHECK(bpat->lists[0][1]->gfx == static_cast<gfx::Drawable*>(b.image("I2")));
    REQUIRE(bfp->filter()->records().size() == 1);
    CHECK(bfp->filter()->records()[0]->step == fp->filter()->records()[0]->step);
    CHECK(bfp->filter()->records()[0]->gfx == static_cast<gfx::Drawable*>(b.image("I4")));
    sameState(a, b);
    // the path filter walks on from the same step, the fade ends on the same pass
    for (int i = 0; i < 60; i++) {
        a.pass(17), b.pass(17);
        CHECK(b.image("I4")->x == a.image("I4")->x);
        CHECK(b.var("DONE") == a.var("DONE"));
    }
    sameState(a, b);
    // cells removed and a hidden canvas after the load, in both
    for (Side* x : {&a, &b}) x->run("PAT^REMOVE(\"A\");CV^HIDE();SCR^REMOVE(\"I3\");FP^UNLINK(\"I4\");");
    roundTrip(a, b);
}

TEST_CASE("save state types: waves and water on pictures, the pixels they keep") {
    Game game;
    Side a, b;
    a.begin();
    a.run("FW^LINK(\"I5\");FW^START(\"I5\");FWA^LINK(\"I3\");FWA^START(\"I3\");");
    for (int i = 0; i < 25; i++) a.pass(17);
    Saved s;
    REQUIRE(a.saved(s));
    loaded(b, s.zip);
    sameState(a, b);
    goOn(a, b, 40);
    for (Side* x : {&a, &b}) x->run("FW^STOP(\"I5\");FWA^SETPROPERTY(\"FACTOR\",\"2.2\");");
    goOn(a, b, 20);
}

TEST_CASE("save state types: a background written into is stored as its changes; a grbuffer's stamp and its undo") {
    Game game;
    Side a, b;
    a.begin();
    Saved before;
    REQUIRE(a.saved(before));
    a.run("CANVASOBSERVER^MOVEBKG(0,0);");
    Saved moved;
    REQUIRE(a.saved(moved));
    // touched and not changed: no pixel more is stored
    CHECK(partSize(moved.zip, "PIXL") < partSize(before.zip, "PIXL") + 64);
    a.run("CANVASOBSERVER^PASTE(\"I2\",700,500);H^SET(GB^CREATE(600,400));GB^DRAW(H,TRUE);");
    Saved s;
    REQUIRE(a.saved(s));
    // the two stamps' rectangle, not the 960000 bytes of the picture
    CHECK(partSize(s.zip, "PIXL") > partSize(before.zip, "PIXL") + 64);
    CHECK(partSize(s.zip, "PIXL") < 120000);
    loaded(b, s.zip);
    REQUIRE(b.rt.canvas().background());
    CHECK((b.rt.canvas().background()->px == a.rt.canvas().background()->px));
    sameState(a, b);
    for (Side* x : {&a, &b}) x->run("GB^UNDO(H,TRUE);");
    CHECK((b.rt.canvas().background()->px == a.rt.canvas().background()->px));
    goOn(a, b, 10);
}

TEST_CASE("save state types: a sequence whose tree an init loaded over") {
    Game game;
    Side a, b;
    a.begin();
    auto* sq = dynamic_cast<objects::Sequence*>(a.rt.currentScene()->getObject("SQ"));
    REQUIRE(sq);
    a.run("SQ^PLAY(\"GO\");");
    for (int i = 0; i < 3; i++) a.pass(17);
    // the second init: the first tree stays, playing
    sq->init();
    a.run("SQ^PLAY(\"GO\");");
    for (int i = 0; i < 3; i++) a.pass(17);
    roundTrip(a, b);
}

TEST_CASE("save state types: a player and a CImage their object let go of that live on") {
    Game game;
    Side a, b;
    a.begin();
    for (int i = 0; i < 5; i++) a.pass(17);
    // AN2 holds AN's player, I6 I1's CImage: their done lets go of it with no delete
    REQUIRE(a.animo("AN2")->player() == a.animo("AN"));
    a.animo("AN2")->done();
    a.image("I6")->done();
    a.rt.composeNow();
    roundTrip(a, b);
}
