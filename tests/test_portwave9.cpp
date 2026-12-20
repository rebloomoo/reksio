// port wave 9: the last functions that were not ported. no script of RiKN or
// RiKwA reaches any of them; each case from the decompile or the listing
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>

#include "engine/bigfile.h"
#include "engine/engine.h"
#include "engine/httpheader.h"
#include "engine/scene.h"
#include "engine/xvalues.h"
#include "formats/compression.h"
#include "gfx/canvas.h"
#include "gfx/ilu.h"
#include "objects/container.h"
#include "objects/canvasobserver.h"
#include "objects/animo.h"
#include "engine/input.h"
#include "objects/gobjstate.h"
#include "objects/bloomooweb.h"
#include "objects/misc.h"
#include "objects/selfextract.h"
#include "objects/sequence.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

namespace {

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool strictStops(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st);
}

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
};

}  // namespace

TEST_CASE("STATICFILTER LINK onto the CANVAS_OBSERVER's screen: apply N 0x1008cf40, its +0x44 null") {
    const std::vector<std::string> l = {"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER", "OBJECT=F", "F:TYPE=STATICFILTER",
                                        "F:ACTION=NEGATIVE"};
    Env e(l);
    gfx::Drawable* s = objects::graphicsObject(&e.scene, "CO");
    REQUIRE(s);
    auto* so = dynamic_cast<gfx::ScreenObject*>(s);
    REQUIRE(so);
    // the screen is one of the kinds the filters reach through the base slots
    CHECK(objects::gobjOther(s));
    int w = 0, h = 0;
    objects::gobjSize(s, w, h);
    CHECK(w == e.eng.canvas().width);
    CHECK(h == e.eng.canvas().height);
    CHECK(objects::gobjData(s) == nullptr);
    // setSize (vt 0xd0) and SetPosition reach +0x38 / +0x3c and +0x7c / +0x80
    objects::gobjSetSize(s, 4, 3);
    CHECK(so->gfxWidth() == 4);
    CHECK(so->gfxHeight() == 3);
    objects::gobjSetPosition(s, 2, 1);
    int x = 0, y = 0;
    objects::gobjPosition(s, x, y);
    CHECK(x == 2);
    CHECK(y == 1);
    CHECK(so->getRect().x1 == 6);
    // every kernel reads +0x44 (null) for a size that is not empty: a strict stop, the guard leaves
    // the screen as it was
    CHECK(strictStops([&] {
        Env f(l);
        f.run("F^LINK(\"CO\")");
    }));
    for (const char* a : {"NEGATIVE", "ROTATE", "GRAYSCALE", "BLUR", "COLORCHANNEL", "SCALE"}) {
        Env g({"OBJECT=CO", "CO:TYPE=CANVAS_OBSERVER", "OBJECT=F", "F:TYPE=STATICFILTER", std::string("F:ACTION=") + a});
        g.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
        g.run("F^LINK(\"CO\")");
        gfx::Drawable* d = objects::graphicsObject(&g.scene, "CO");
        CHECK(objects::gobjData(d) == nullptr);
        int gw = 0, gh = 0;
        objects::gobjSize(d, gw, gh);
        CHECK(gw == g.eng.canvas().width);
        // the restore puts the kept null back
        g.run("F^UNLINK(\"CO\")");
        CHECK(objects::gobjData(d) == nullptr);
    }
}

TEST_CASE("CBlooMooWEB::install's callback N 0x100f3c30 / W 0x100f3cb0: vt 0 (url, game + .pik), false returns false") {
    using namespace objects::bmweb;
    struct Cb : InstallCallback {
        bool answer = false;
        std::vector<std::string> seen;
        bool fetch(const std::string& url, const std::string& file) override {
            seen.push_back(url);
            seen.push_back(file);
            return answer;
        }
    } cb;
    const std::string key = "Software\\AidemMedia\\BlooMooWeb\\PW9GAME";
    CHECK_FALSE(install("PW9GAME", "Full", "http://aidemmedia.pl", 5, &cb));
    REQUIRE(cb.seen.size() == 2);
    CHECK(cb.seen[0] == "http://aidemmedia.pl");
    CHECK(cb.seen[1] == "PW9GAME.pik");
    // nothing written after a refused fetch
    CHECK(getRegistry(HKCU, key, "InstallTime").empty());
    // a fetch that succeeds goes on as the null callback does (the extract and the remove refused)
    cb.answer = true;
    install("PW9GAME", "Full", "http://aidemmedia.pl", 7, &cb);
    CHECK(cb.seen.size() == 4);
    CHECK(getRegistry(HKCU, key, "InstallTime") == "7");
    CHECK(getRegistry(HKCU, key, "FullName") == "Full");
    // the strict build stops at the refused remove
    CHECK(strictStops([&] { install("PW9GAME2", "F", "u", 1, &cb); }));
}

TEST_CASE("CMC_Scene::getScene(CXString) N 0x10083ef0 / W 0x10084380: itself, else each sub scene's vt 0xc8") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    engine::Scene a(eng, 4), b(eng, 4), c(eng, 4), d(eng, 4);
    a.setName("A");
    b.setName("B");
    c.setName("C");
    d.setName("D");
    a.subs = {&b, &c};
    c.subs = {&d};
    CHECK(a.getScene("A") == &a);
    CHECK(a.getScene("D") == &d);  // through C's own getScene
    CHECK(a.getScene("C") == &c);
    CHECK(a.getScene("d") == nullptr);  // exact
    CHECK(b.getScene("C") == nullptr);
    a.subs.clear();
    c.subs.clear();
}

TEST_CASE("CInteger::parse N 0x100f8ec0, CXRect::addRect N 0x100fbe80") {
    engine::Integer i;
    i.parse("42");
    CHECK(i.value == 42);
    i.parse("x");
    CHECK(i.value == 0);
    std::vector<engine::XRect> v;
    engine::addRect(v, 1, 2, 3, 4);
    engine::addRect(v, 3, 2, 3, 4);  // l == r: nothing
    engine::addRect(v, 1, 4, 3, 4);  // t == b: nothing
    REQUIRE(v.size() == 1);
    CHECK(v[0] == engine::XRect(1, 2, 3, 4));
}

TEST_CASE("CBigFile chdir N 0x100f0ac0, FileExists N 0x100f2e20, Seek / Tell N 0x100f2920 / 0x100f2ba0") {
    engine::BigFile bf;
    engine::BigFileToc toc;
    engine::BigFileEntry root, sub;
    engine::BigFileRecord a, b;
    root.name = "\\";
    sub.name = "Dir";
    sub.parent = &root;
    engine::BigFileEntry* subs[1] = {&sub};
    root.sub = subs;
    root.dirs = 1;
    a.name = "Top.TXT";
    engine::BigFileRecord* rr[1] = {&a};
    root.rec = rr;
    root.files = 1;
    b.name = "In.dat";
    engine::BigFileRecord* sr[1] = {&b};
    sub.rec = sr;
    sub.files = 1;
    toc.root = &root;
    bf.toc = &toc;
    bf.cur = &root;
    CHECK(bf.chdir(".") == 0);
    CHECK(bf.chdir("..") == -1);  // no parent
    CHECK(bf.chdir("DIR") == 0);  // lowered on both sides
    CHECK(bf.cur == &sub);
    CHECK(bf.chdir("..") == 0);
    CHECK(bf.cur == &root);
    CHECK(bf.chdir("nope") == -1);
    // no '\\': the current folder's files, lowered
    CHECK(bf.FileExists("top.txt"));
    CHECK_FALSE(bf.FileExists("in.dat"));
    // a '\\' name is never split: chdir of the whole name fails, the root's files are searched
    // with the whole name; +0x30 restored after
    bf.cur = &sub;
    CHECK_FALSE(bf.FileExists("\\top.txt"));
    CHECK(bf.cur == &sub);
    // the arrays are the test's own: release them before ~BigFile's close
    root.sub = nullptr;
    root.rec = nullptr;
    sub.rec = nullptr;
    bf.toc = nullptr;
    struct S : engine::BigFileStream {
        int32_t at = 0;
        int32_t seek(int32_t o, int32_t) override { return at = o; }
        int32_t tell() override { return at; }
    } st;
    bf.file = &st;
    CHECK(bf.Seek(9, 0) == 9);
    CHECK(bf.Tell() == 9);
    bf.file = nullptr;
    CHECK(strictStops([&] {
        engine::BigFile x;
        x.Tell();
    }));
}

TEST_CASE("CSelfExtract::AddDirectory N 0x100d7f10, CSelfExtractInfo::GetCompressionType, CRLECompression2(...)") {
    struct F : objects::SelfExtractFinder {
        std::vector<std::string> asked;
        bool find(const std::string& p, std::vector<Found>& out) override {
            asked.push_back(p);
            if (p == "root\\*.*") out = {{".", true}, {"..", true}, {"a.txt", false}, {"sub", true}};
            else if (p == "root\\sub\\*.*") out = {{"b.bin", false}, {"skip.", false}};
            else return false;
            return true;
        }
    } f;
    objects::SelfExtract se;
    se.addDirectory("root", f);
    REQUIRE(f.asked.size() == 2);
    CHECK(f.asked[1] == "root\\sub\\*.*");
    REQUIRE(se.toc().size() == 2);
    CHECK(se.toc()[0].filename == "root\\a.txt");
    CHECK(se.toc()[1].filename == "root\\sub\\b.bin");
    CHECK(se.toc()[0].getCompressionType() == 1);
    // the OS refused: strict stops
    CHECK(strictStops([] {
        objects::SelfExtract x;
        x.addDirectory("d");
    }));
    const int16_t rows[1] = {2};
    const uint8_t data[2] = {0, 7};
    formats::Rle2Compression r(1, 1, rows, data, 2);
    CHECK(r.w == 1);
    CHECK(r.h == 1);
    CHECK(r.rows == rows);
    CHECK(r.data == data);
    CHECK(r.size == 2);
}

namespace {
// a playable that records what it is asked
struct LogNode : objects::SeqNode {
    int t;
    std::string* log;
    LogNode(int ty, std::string* l, const char* n) : t(ty), log(l) { name = n; }
    int type() const override { return t; }
    void play() override { *log += "p" + name + ";"; }
    void stop(bool) override { *log += "s" + name + ";"; }
    void setVolume(int cb) override { *log += "v" + std::to_string(cb) + ";"; }
    void setPanning(int cb) override { *log += "n" + std::to_string(cb) + ";"; }
    void setFrequency(int hz) override { *log += "f" + std::to_string(hz) + ";"; }
    void setPosition(int x, int y) override { *log += "x" + name + std::to_string(x) + std::to_string(y) + ";"; }
};
}  // namespace

TEST_CASE("CSequencedPlayable seek N 0x100e0720, CPlayable previous / next, getAllOfType, setPosition") {
    std::string log;
    LogNode a(1, &log, "A"), b(6, &log, "B"), c(1, &log, "C");
    objects::SeqGroup g(nullptr), inner(nullptr);
    g.children = {&a, &inner, &b};
    inner.children = {&c, &a};
    g.volumeCb = -5;
    g.panCb = 3;
    g.freq = 0;
    g.current = 0;
    g.seek(-2);  // A stopped, the last one (B) started
    CHECK(g.current == 2);
    CHECK(log == "sA;pB;v-5;n3;");
    log.clear();
    g.nextPlayable();  // past the last: -1, nothing started
    CHECK(g.current == -1);
    CHECK(log == "sB;");
    log.clear();
    g.current = 2;
    g.freq = 44100;
    g.previous();  // B stopped, one back: the inner group (its play runs: A, which is LogNode)
    CHECK(g.current == 1);
    CHECK(log.rfind("sB;", 0) == 0);
    CHECK(inner.freq == 44100);  // CPlayable::setFrequency stores it
    log.clear();
    // the current child outside the array: a strict stop before the stop
    CHECK(strictStops([&] {
        g.current = -1;
        g.seek(0);
    }));
    // getAllOfType: the groups walked, each node once, groups never listed
    auto ones = g.getAllOfType(1);
    REQUIRE(ones.size() == 2);
    CHECK(ones[0] == &a);
    CHECK(ones[1] == &c);
    CHECK(g.getAllOfType(7).empty());
    // setPosition: each child's vt 0x88, a group's goes down
    g.setPosition(1, 2);
    CHECK(log == "xA12;xC12;xA12;xB12;");
    inner.stop(false);
    g.children.clear();
    inner.children.clear();
}

TEST_CASE("alwaysOnTop: CRefreshScreen::SetFlags(obj, 1) through CAnimo N 0x100ab100 and CSequencedPlayable N 0x100df880") {
    Env e({"OBJECT=AN", "AN:TYPE=ANIMO", "AN:TOCANVAS=TRUE", "AN:VISIBLE=TRUE"});
    auto* an = dynamic_cast<objects::Animo*>(e.scene.getObject("AN"));
    REQUIRE(an);
    auto& cv = e.eng.canvas();
    auto flagsOf = [&](const gfx::Drawable* d) {
        for (auto& it : cv.items())
            if (it.d == d) return it.flags;
        return -1;
    };
    if (flagsOf(an) == -1) cv.put(an, 5);
    CHECK(flagsOf(an) == 0);
    an->alwaysOnTop();
    CHECK(flagsOf(an) == 1);
    // not on the list: false, nothing set; null sets +0x160
    gfx::ScreenObject other(cv);
    CHECK_FALSE(cv.setFlags(&other, 1));
    CHECK(cv.setFlags(nullptr, 4));
    CHECK(cv.flags == 4);
    cv.flags = 0;
    // a group passes it to each child; a plain node's is empty
    std::string log;
    LogNode a(1, &log, "A");
    objects::SeqGroup g(nullptr);
    g.children = {&a};
    g.alwaysOnTop();
    CHECK(log.empty());
    g.children.clear();
}

TEST_CASE("CUnit6::setCursor N 0x10028a50: +0x8c") {
    engine::Unit u;
    int x = 0;
    u.setCursor(&x);
    CHECK(u.cursor8c == &x);
}

TEST_CASE("the net's HttpQueryInfoA helper N 0x100e4b70 (lst)") {
    struct Os : engine::HttpQueryOs {
        std::vector<uint32_t> errors;  // GetLastError after each failed call
        std::vector<bool> answers;
        size_t call = 0;
        uint32_t err = 0;
        bool query(uintptr_t, uint32_t, std::vector<uint8_t>* buf, uint32_t& len) override {
            bool ok = answers[call];
            err = call < errors.size() ? errors[call] : 0;
            call++;
            len = 3;
            if (ok && buf) (*buf)[0] = 'x';
            return ok;
        }
        uint32_t lastError() override { return err; }
    };
    bool has = true;
    Os a;
    a.answers = {true};
    CHECK(engine::httpQueryInfo(1, 2, has, a).empty());  // a first success: null
    CHECK_FALSE(has);
    Os b;
    b.answers = {false, false, true};
    b.errors = {0x7a, 0x7a};
    auto v = engine::httpQueryInfo(1, 2, has, b);
    CHECK(has);
    REQUIRE(v.size() == 4);  // len + 1
    CHECK(v[0] == 'x');
    Os c;
    c.answers = {false};
    c.errors = {0x2f76};
    CHECK(engine::httpQueryInfo(1, 2, has, c).empty());
    CHECK_FALSE(has);
    CHECK(strictStops([] {
        bool h;
        engine::httpQueryInfo(1, 2, h);
    }));
}
