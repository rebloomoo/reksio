// port wave 5: the CGraphicsObject slots of a TEXT as the other types call them, then the dead
// export-only engine functions of the eighth reads in files, packs, text and containers, values;
// no script of RiKN or RiKwA reaches any of them. each case from the listings
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>

#include "engine/bigfile.h"
#include "engine/cmdline.h"
#include "engine/engine.h"
#include "engine/filemisc.h"
#include "engine/xvalues.h"
#include "formats/compression.h"
#include "formats/textcoder.h"
#include "objects/archive.h"
#include "objects/container.h"
#include "objects/gfxref.h"
#include "objects/misc.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;

namespace {

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
[[maybe_unused]] bool strictStops(const std::function<void()>& fn) {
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

struct Scene {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Scene(std::vector<std::string> lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    template <class T>
    T* get(const std::string& n) {
        return dynamic_cast<T*>(scene.getObject(n));
    }
};

}  // namespace

TEST_CASE("pw5: a TEXT's getPosition / setPosition / Move as CANVAS, PATTERN and SCROLL call them (+0x7c / +0x80)") {
    Scene s({"OBJECT=T", "T:TYPE=TEXT"});
    auto* t = s.get<objects::Text>("T");
    REQUIRE(t);
    t->width = 5;
    t->height = 4;
    // a right / bottom justified text: its lines sit at +0x7c / +0x80, not at the rect's corner
    t->setJustify({10, 20, 30, 40}, objects::JRight, objects::JBottom);
    REQUIRE(t->posX == 25);
    REQUIRE(t->posY == 36);
    int x = 0, y = 0;
    objects::gfxPosition(t, x, y);
    CHECK(x == 25);
    CHECK(y == 36);
    objects::gfxDrawnPosition(t, x, y);
    CHECK(x == 25);
    CHECK(y == 36);
    // SetPosition 0x100076f8: +0x7c / +0x80 only, the rect kept
    objects::gfxSetPosition(t, 100, 200);
    CHECK(t->posX == 100);
    CHECK(t->posY == 200);
    CHECK(t->rect.x0 == 10);
    CHECK(t->rect.y1 == 40);
    // CMultilineText6::Move 0x100c4b40: the rect moved and laid out again
    objects::gfxMove(t, 3, -2);
    CHECK(t->rect.x0 == 13);
    CHECK(t->rect.y0 == 18);
    CHECK(t->posX == 28);
    CHECK(t->posY == 34);
}

TEST_CASE("pw5: CCommandLine6(char*) defaults and parse N 0x10018600, the getters") {
    engine::CommandLine6 d(std::vector<std::string>{});
    int cx = 0, cy = 0;
    d.getResolution(cx, cy);
    CHECK(cx == 800);
    CHECK(cy == 600);
    CHECK_FALSE(d.isHdd());
    CHECK(d.isMusicEnabled());
    CHECK(d.isSoundEnabled());
    // parse sets +0x15 to findToken("nogfx"): the ctor's 1 is gone
    CHECK_FALSE(d.isGFXEnabled());
    CHECK_FALSE(d.isWindowMode());
    CHECK(d.getServer() == "http://aidemmedia.pl");
    CHECK(d.getNoArgs() == 0);
    CHECK_FALSE(d.isGame());
    CHECK_FALSE(d.isToPack());
    CHECK(d.getDelay() == 0);
    CHECK_FALSE(d.isSecondaryDisplayEnabled());

    engine::CommandLine6 c({"-nomusic", "/nosound", "-window", "-nogfx", "-cheat", "-res", "640", "480", "-game",
                            "G1", "-pack", "-player", "P", "-server", "S", "-product", "X", "-delay", "-3",
                            "-noframe", "-omitdir", "-forcenew", "-fullname", "a b c", "-version", "7", "-hdd"});
    CHECK_FALSE(c.isMusicEnabled());
    CHECK_FALSE(c.isSoundEnabled());
    CHECK(c.isWindowMode());
    CHECK(c.isGFXEnabled());
    CHECK(c.isCheatMode());
    // isHdd N 0x10018f20 is xor al, al; ret: 0 whatever +0x10 holds
    CHECK_FALSE(c.isHdd());
    CHECK(c.isServer());
    c.getResolution(cx, cy);
    CHECK(cx == 640);
    CHECK(cy == 480);
    CHECK(c.getPath() == "G1");
    CHECK(c.isGame());
    CHECK(c.isToPack());
    CHECK(c.getPackDir() == "G1");
    CHECK(c.getPackFile() == "G1.pik");
    CHECK(c.getPlayer() == "P");
    CHECK(c.getServer() == "S");
    CHECK(c.getProductName() == "X");
    CHECK(c.getDelay() == -3);
    CHECK_FALSE(c.isSecondaryDisplayEnabled());
    CHECK(c.isNoFrame());
    CHECK(c.isOmitDir());
    CHECK(c.isForceNew());
    CHECK(c.getFullName() == "a_b_c");
    CHECK(c.getVersion() == "7");
    CHECK(c.getDownloadedPIKFile().empty());
    CHECK(c.getNoArgs() == 27);
    c.setAsHdd(false);
    c.setAsShowDbg(true);
    c.runInWindow(false);
    CHECK_FALSE(c.isHdd());
    CHECK(c.isDebugMode());
    CHECK_FALSE(c.isWindowMode());
    c.setAsWindow(true);
    CHECK(c.isWindowMode());
    c.setPath("Q");
    CHECK(c.getPath() == "Q");

    // the height is the token after the first one equal to the width's text: here "-game"'s 800
    engine::CommandLine6 r({"-game", "800", "x", "-res", "800", "600"});
    r.getResolution(cx, cy);
    CHECK(cx == 800);
    CHECK(cy == 0);
    // "-file" only with "-pack"
    CHECK(engine::CommandLine6({"-pack", "-file", "F"}).getPackFile() == "F");
    CHECK(engine::CommandLine6({"-file", "F"}).getPackFile().empty());
    // gupizdybel is the other cheat switch
    CHECK(engine::CommandLine6({"/gupizdybel"}).isCheatMode());
}

TEST_CASE("pw5: CCommandLine6() N 0x10016260 leaves the flags unset: a getter reads garbage") {
    engine::CommandLine6 d;
    CHECK(d.getNoArgs() == 0);
    int cx = 1, cy = 1;
    d.getResolution(cx, cy);
    CHECK(cx == 0);
    CHECK(cy == 0);
    CHECK(d.getPackDir().empty());
    CHECK_FALSE(d.isWindowMode());
    CHECK(strictStops([] { (void)engine::CommandLine6().isWindowMode(); }));
    CHECK(strictStops([] { (void)engine::CommandLine6().getDelay(); }));
    CHECK(strictStops([] { (void)engine::CommandLine6().isNoFrame(); }));
    // parse fills every flag and +0x3c, not the delay without a "-delay"
    CHECK_FALSE(strictStops([] {
        engine::CommandLine6 p;
        p.parse();
        (void)p.isVMem();
        (void)p.isNoFrame();
    }));
    CHECK(strictStops([] {
        engine::CommandLine6 p;
        p.parse();
        (void)p.getDelay();
    }));
}

TEST_CASE("pw5: CFileNameResolver resolve N 0x100d9050: the first folder twice, a drive as a folder") {
    engine::FileNameResolver a("dane\\game\\x.seq");
    CHECK(a.getFileName() == "x.seq");
    CHECK(a.getPureFileName() == "x");
    CHECK(a.getExtension() == "seq");
    CHECK(a.getPath().empty());
    CHECK(a.getDrive() == 0);
    CHECK(*a.getDirectories() == std::vector<std::string>{"dane", "dane", "game"});
    engine::FileNameResolver d("c:\\a\\b.c.d");
    CHECK(d.getDrive() == 'c');
    CHECK(*d.getDirectories() == std::vector<std::string>{"c:", "a"});
    CHECK(d.getPureFileName() == "b");
    CHECK(d.getExtension() == "c");
    engine::FileNameResolver one("f");
    CHECK(one.getFileName() == "f");
    CHECK(*one.getDirectories() == std::vector<std::string>{"f"});
    engine::FileNameResolver none("");
    CHECK(none.getFileName().empty());
    CHECK(none.getDirectories()->empty());
    // only separators: GetAt(-1) of the empty token reads before its buffer
    CHECK(strictStops([] { engine::FileNameResolver r("\\\\"); }));
}

TEST_CASE("pw5: CFileResolver log / load / release, CBigFile's stubs, CFile's getters, fSeek / fTell") {
    engine::FileResolver r;
    engine::FileResolver::log("x", true);
    CHECK_FALSE(r.isLoaded());
    r.load();
    CHECK(r.isLoaded());
    r.release();
    CHECK_FALSE(r.isLoaded());
    engine::BigFile b;
    CHECK_FALSE(b.verbose);
    CHECK(b.GetFile() == nullptr);
    char buf[4] = {'a', 0, 0, 0};
    b.GetCurrentDirectoryA(4, buf);
    CHECK(buf[0] == 'a');
    CHECK(b.GetOffset("x") == 0);
    CHECK(b.ExtractFile("a", "b"));
    CHECK(b.Update("a"));
    CHECK(b.UpdateFile("a", "b"));
    CHECK(b.UpdateFile("a"));
    const char data[] = "abcdef";
    engine::FileStream f(data, 6);
    CHECK(f.getWindow() == nullptr);
    CHECK(std::string(f.GetFileName()).empty());
    CHECK(engine::fSeek(f, 4, 0) == 4);
    CHECK(engine::fTell(f) == 4);
}

TEST_CASE("pw5: CPath::SetExtension, getTextLocale, isSeparator, CTextFileReader(window, buffer, n), setCycle, CRLECompression") {
    engine::Path p;
    p.name = script::xOf("a.b.c");
    CHECK(p.SetExtension(".x") == "a.x");
    CHECK(p.name.text == "a.x");
    engine::Path q;
    q.name = script::xOf("abc");
    // no '.': Left(-1)
    CHECK(q.SetExtension(".x") == script::xConcat(script::xLeft(script::xOf("abc"), -1), script::xOf(".x")).text);
    CHECK(engine::getTextLocale(1, 1) == "Brak p\xb3yty CD.");
    CHECK(engine::getTextLocale(7, 2) == "Vlo\x9ei\x9d disk!");
    CHECK(engine::getTextLocale(3, 1) == "CD not found.<<");
    CHECK(engine::getTextLocale(1, 3).empty());
    CHECK(engine::tokenizerIsSeparator(script::xOf(" .\\"), '.'));
    CHECK_FALSE(engine::tokenizerIsSeparator(script::xOf(" .\\"), 'a'));
    CHECK_FALSE(engine::tokenizerIsSeparator(script::xOf(""), 0));
    formats::TextFileReader t("ab\ncd\n", 6);
    CHECK(t.getLine() == "ab");
    formats::TextFileReader e("x", -1);
    CHECK(e.eof());
    formats::TextCoder c("plain\n");
    c.setCycle(5);
    CHECK(c.cycle() == 5);
    const uint8_t px[2] = {1, 2};
    formats::RleCompression rc(px, 2);
    CHECK(rc.size == 2);
    CHECK(rc.data == px);
    CHECK(formats::Rle2Compression::Compress() == 0);
}

TEST_CASE("pw5: CXObject, CXPoint, CXSize, CXRect, CXPair, CXTriple, CInteger") {
    engine::XObject o;
    o.setErrorCode(5);
    CHECK(o.LastError() == 5);
    engine::XPoint p(3);
    CHECK(p.y == 3);
    CHECK((p + 2) == engine::XPoint(5, 5));
    CHECK((p - 4) == engine::XPoint(-1, -1));
    CHECK(engine::XPoint(1, 2) != engine::XPoint(1, 3));
    CHECK_FALSE(engine::XPoint(1, 2) != engine::XPoint(1, 2));
    engine::XSize s(-3, 4);
    CHECK(s.mul() == -12);
    CHECK(s.Sum() == 1);
    CHECK(s.AbsSum() == 7);
    CHECK(engine::XSize(INT32_MIN, 0).AbsSum() == INT32_MIN);
    engine::XRect r(1, 2, 11, 7);
    CHECK(r.Width() == 10);
    CHECK(r.Height() == 5);
    CHECK(r.CenterPoint() == engine::XPoint(6, 4));
    CHECK(engine::XRect(0, 0, -3, -3).CenterPoint() == engine::XPoint(-1, -1));
    CHECK(r.TopLeft() == engine::XPoint(1, 2));
    CHECK(r.BottomRight() == engine::XPoint(11, 7));
    CHECK(r.RightTop() == engine::XPoint(11, 2));
    CHECK(r.LeftBottom() == engine::XPoint(1, 7));
    CHECK(r.IsPartOf(engine::XRect(0, 0, 20, 20)));
    CHECK_FALSE(r.IsPartOf(engine::XRect(2, 0, 20, 20)));
    CHECK(r.isInside(engine::XRect(1, 2, 11, 7)));
    int order = 0, wAt = 0, hAt = 0;
    auto c = r.GetCenteredPosition([&] { wAt = ++order; return 3; }, [&] { hAt = ++order; return 2; });
    CHECK(wAt == 1);
    CHECK(hAt == 2);
    CHECK(c == engine::XPoint(4, 3));
    engine::XRect e = r;
    e.Explode(engine::XPoint(1, 2));
    CHECK(e == engine::XRect(0, 0, 12, 9));
    e.Explode(engine::XSize(1, 0));
    CHECK(e == engine::XRect(-1, 0, 13, 9));
    CHECK(e.Explode(1) == engine::XRect(-2, -1, 14, 10));
    CHECK(engine::XRect() == engine::XRect(0));
    engine::XPair pr;
    int a = 0, b = 0;
    pr.name = "N";
    pr.setFirst(&a);
    pr.setSecond(&b);
    CHECK(pr.getName() == "N");
    CHECK(pr.getFirst() == &a);
    CHECK(pr.getSecond() == &b);
    engine::XTriple t;
    t.setThird(&a);
    CHECK(t.getThird() == &a);
    CHECK(t.getFirst() == nullptr);
    engine::Integer i("12x");
    CHECK(i.value == 12);
    i.increment();
    CHECK(i.value == 13);
    i.decrement();
    i.decrement();
    CHECK(i.value == 11);
    CHECK(engine::Integer().value == 0);
    CHECK(engine::Integer::toString(-45) == "-45");
}

TEST_CASE("pw5: CXObject::profile N 0x100fa5c0") {
    engine::Profile p;
    CHECK(engine::profile(p, nullptr, true, 5).empty());
    CHECK(engine::profile(p, "load", true, 100).empty());
    CHECK(p.toLog == 1);
    CHECK(engine::profile(p, nullptr, false, 142) == "Time spend in load: 42 ms.\n");
    CHECK(engine::profile(p, nullptr, false, 200).empty());
    CHECK(strictStops([] {
        engine::Profile q;
        std::string n(1100, 'x');
        engine::profile(q, n.c_str(), false, 0);
        engine::profile(q, nullptr, false, 1);
    }));
}

TEST_CASE("pw5: CDataBuffer, CXArray::at, the closures, the queues, CValidationQuene") {
    engine::DataBuffer d;
    d.buffer.assign(8, 0xaa);
    d.count = 4;
    d.elemSize = 2;
    CHECK(d.getMemoryUsage() == 8);
    d.start();
    ++d;
    d += 2;
    CHECK(d.getPtr() == d.getBuffer() + 6);
    --d;
    d -= 1;
    CHECK(d.getPtr() == d.getBuffer() + 2);
    d.zero();
    CHECK(d.buffer[7] == 0);
    CHECK(strictStops([] {
        engine::DataBuffer z;
        z.buffer.resize(2);
        z.count = 2;
        z.elemSize = 2;
        z.zero();
    }));
    engine::XArray x;
    CHECK(x.initial == 0x65);
    CHECK(x.factor == 0.75);
    int v = 0;
    x.items.push_back(&v);
    CHECK(x.at(0) == &v);
    CHECK(x.at(1) == nullptr);
    CHECK(strictStops([] { (void)engine::XArray().at(0); }));
    CHECK(engine::SortedVector().initial == 0x65);
    auto sa = engine::makeStringArray();
    sa.add("a");
    sa.add("a");
    CHECK(sa.getSize() == 2);
    CHECK(engine::Quene(true).lifo);
    CHECK(engine::Quene(false).arr.initial == 0x65);
    engine::Hashtable h;
    h.removeAll();
    std::string k1 = "K", k2 = "K";
    h.keys.push_back(&k1);
    CHECK(h.contains(&k1));
    CHECK_FALSE(h.contains(&k2));
    engine::ValidationEntry e1, e2;
    int o1 = 0, o2 = 0;
    e1.object = &o1;
    e2.object = &o2;
    e1.mark = e2.mark = 1;
    engine::ValidationQuene q;
    CHECK(q.getIndex(&o1) == -1);
    CHECK(q.first() == nullptr);
    q.entries = {&e1, &e2};
    CHECK(q.getIndex(&o2) == 1);
    CHECK(q.getIndex(&v) == -1);
    CHECK(q.first() == &e1);
    CHECK(q.next() == &e2);
    CHECK(q.next() == nullptr);
    CHECK(q.prev() == &e2);
    CHECK(q.prev() == &e1);
    CHECK(q.prev() == nullptr);
    q.clearMarks();
    CHECK(e1.mark == 0);
    CHECK(e2.mark == 0);
}

TEST_CASE("pw5: CXArchive's text and short string ops, isStoring, Separator, ulong") {
    objects::XArchive w;
    CHECK(w.isStoring());
    CHECK(w.GetFileHandle() == nullptr);
    w.Separator(';');
    CHECK(w.separator == ';');
    w.FWrite("ab cd");
    w.putULong(0x01020304u);
    w.writeShortString(3, "xyz");
    w.Close();
    objects::XArchive r;
    r.storing = false;
    r.data = "  ab\tcd" + w.data.substr(5);
    std::string s;
    r.FRead(s);
    CHECK(s == "ab");
    char c = 0;
    r.getChar(c);
    CHECK(c == '\t');
    r.FRead(s);
    CHECK(s.substr(0, 2) == "cd");
    objects::XArchive u;
    u.storing = false;
    u.data = w.data.substr(5);
    uint32_t v = 0;
    u.getULong(v);
    CHECK(v == 0x01020304u);
    u.readShortString(s);
    CHECK(s == "xyz");
    // a length of 0x80 or more is a negative char: ""
    objects::XArchive n;
    n.data = std::string("\x90" "abc", 4);
    n.readShortString(s);
    CHECK(s.empty());
    CHECK(strictStops([] {
        objects::XArchive e;
        std::string t;
        e.readShortString(t);
    }));
    CHECK(strictStops([] {
        objects::XArchive e;
        std::string t;
        e.FRead(t);
    }));
    CHECK(strictStops([] {
        objects::XArchive e;
        e.writeShortString(5, "ab");
    }));
    CHECK_FALSE(strictStops([] {
        objects::XArchive e;
        e.writeShortString(3, "ab");
    }));
}
