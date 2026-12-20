// TEXT / FONT runner methods, the text parser, line split and letter drawing against the dll
#include <doctest.h>

#include "engine/engine.h"
#include "engine/paths.h"
#include "formats/font.h"
#include "gfx/surface.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/misc.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <csignal>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;
using objects::Container;

namespace {

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool abortsInStrictMode(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);  // keep the FILE alive: strictCrash still prints to it
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}

// a .fnt as CSimpleFont6::Load 0x10005fdd reads it
std::string fntBytes(const std::string& letters, int cw, int h, const std::vector<int8_t>& left,
                     const std::vector<int8_t>& right, const std::vector<int8_t>& kern,
                     const std::function<uint8_t(int, int, int)>& alpha, uint16_t px, int bpp = 16) {
    int n = (int)letters.size(), w = cw * n;
    std::string d = "FNT";
    d += '\0';
    auto i32 = [&](int v) {
        for (int k = 0; k < 4; k++) d += (char)((v >> (8 * k)) & 0xff);
    };
    i32(w);
    i32(h);
    i32(bpp);
    i32(n);
    d += letters;
    for (int k = 0; k < n * n; k++) d += (char)(k < (int)kern.size() ? kern[k] : 0);
    for (int k = 0; k < n; k++) d += (char)left[k];
    for (int k = 0; k < n; k++) d += (char)right[k];
    for (int k = 0; k < w * h; k++) {
        d += (char)(px & 0xff);
        d += (char)(px >> 8);
    }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) d += (char)alpha(x / cw, x % cw, y);
    return d;
}

// font A: "abl", 5 wide cells, 6 high. a inks columns 1..3 (pixel 1,0 at half alpha), b 0..3,
// l column 2. kerning a->b is 1. pixels 0x1234
std::string fontA() {
    return fntBytes("abl", 5, 6, {1, 0, 2}, {1, 1, 2}, {0, 1, 0, 0, 0, 0, 0, 0, 0},
                    [](int cell, int col, int row) -> uint8_t {
                        if (cell == 0) return col >= 1 && col <= 3 ? (col == 1 && row == 0 ? 128 : 255) : 0;
                        if (cell == 1) return col <= 3 ? 255 : 0;
                        return col == 2 ? 255 : 0;
                    },
                    0x1234);
}

// font B: the same letters 4 wide, 7 high, no kerning
std::string fontB() {
    return fntBytes("abl", 5, 7, {0, 0, 0}, {1, 1, 1}, {},
                    [](int, int col, int) -> uint8_t { return col <= 3 ? 255 : 0; }, 0);
}

struct Saves {
    Saves() {
        auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_text";
        std::filesystem::remove_all(dir);
        platform::vfs().setSaveDir(dir.string());
        platform::vfs().put("fonts/a.fnt", fontA());
        platform::vfs().put("fonts/b.fnt", fontB());
    }
};

struct Env {
    Saves saves;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(std::vector<std::string> lines, int depth = 16) {
#ifdef BLOOMOO_GAME_DIR
        platform::vfs().mount(BLOOMOO_GAME_DIR);
#endif
        scene.setEngine(&eng);
        eng.canvas().bpp = depth;
        ctx.cont = &scene;
        std::vector<std::string> all = {"OBJECT=F", "F:TYPE=FONT", "F:DEF_T_STANDARD_10=fonts\\a.fnt",
                                        "F:DEF_T_BOLD_10=fonts\\b.fnt", "OBJECT=FB", "FB:TYPE=FONT",
                                        "FB:DEF_T_STANDARD_10=fonts\\b.fnt"};
        all.insert(all.end(), lines.begin(), lines.end());
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(all));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    template <class T> T* obj(const std::string& n) { return dynamic_cast<T*>(scene.getObject(n)); }
};

// a TEXT on font F, left/top in rect
std::vector<std::string> text(const std::string& n, const std::string& txt, const std::string& rect = "0,0,40,20",
                              const std::string& hj = "LEFT", const std::string& vj = "TOP") {
    return {"OBJECT=" + n,   n + ":TYPE=TEXT",      n + ":FONT=F",         n + ":TEXT=" + txt,
            n + ":RECT=" + rect, n + ":HJUSTIFY=" + hj, n + ":VJUSTIFY=" + vj, n + ":VISIBLE=TRUE"};
}

std::vector<std::string> operator+(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

gfx::Surface surface(int w = 40, int h = 20) {
    gfx::Surface s;
    s.resize(w, h);
    return s;
}

uint16_t at(const gfx::Surface& s, int x, int y) { return s.px[(size_t)y * s.w + x]; }

const uint16_t kHalf = gfx::blendAlpha16(0, 0xffff, 128);

}  // namespace

// ---- FONT ---------------------------------------------------------------------------------

TEST_CASE("fnt metrics: a space is as wide as 'l', kerning, the real width (0x100046b5, 0x10002707)") {
    auto f = formats::loadFnt(fontA());
    REQUIRE(f);
    CHECK(f->getLetterWidth(0, 'a') == 3);
    CHECK(f->getLetterWidth('a', 'b') == 3);  // 4 inked minus kerning 1
    CHECK(f->getLetterWidth('b', 'a') == 3);
    CHECK(f->getLetterWidth(0, ' ') == 1);    // width of 'l'
    CHECK(f->getLetterWidth('a', ' ') == 1);
    CHECK(f->getLetterWidth(0, '~') == 1);
    CHECK(f->getLetterWidth(0, 'x') == 0);
    CHECK(f->getLetterWidth(0, 0) == 0);
    CHECK(f->getRealLetterWidth('b') == 4);
    CHECK(f->getRealLetterWidth(' ') == 1);
    CHECK(f->glyphX(1) == 5);
    CHECK(f->glyphX(2) == 12);
}

TEST_CASE("fnt load converts the strip to the window depth (Load(CXString) N 0x100cdb90, Convert N 0x100b8ad0)") {
    auto one = [](uint8_t) -> uint8_t { return 255; };
    auto all = [&](int, int, int) -> uint8_t { return one(0); };
    // a 16 bit strip in a 15 bit window: pairs of pixels v & 0x1f001f | (v & 0xffc0ffc0) >> 1
    auto f = formats::loadFnt(fontA(), 15);
    REQUIRE(f);
    CHECK(f->bpp == 15);
    for (uint16_t p : f->bmp.px) CHECK(p == 0x0914);
    // the 16 bit window leaves it
    f = formats::loadFnt(fontA(), 16);
    CHECK(f->bpp == 16);
    CHECK(f->bmp.px[0] == 0x1234);
    // an odd pixel count: the last pixel is not in a pair and stays
    auto odd = fntBytes("abl", 5, 7, {0, 0, 0}, {0, 0, 0}, {}, all, 0x1234);
    f = formats::loadFnt(odd, 15);
    REQUIRE(f->bmp.px.size() == 105);
    CHECK(f->bmp.px[103] == 0x0914);
    CHECK(f->bmp.px[104] == 0x1234);
    // a 15 bit strip: to 16 in a 16 bit window, kept in a 15 bit one
    auto s15 = fntBytes("abl", 5, 6, {0, 0, 0}, {0, 0, 0}, {}, all, 0x1234, 15);
    f = formats::loadFnt(s15, 16);
    CHECK(f->bpp == 16);
    CHECK(f->bmp.px[0] == 0x2414);
    f = formats::loadFnt(s15, 15);
    CHECK(f->bpp == 15);
    CHECK(f->bmp.px[0] == 0x1234);
    // a 24 or 32 bit window takes a 15 bit strip to 16 and nothing else
    f = formats::loadFnt(s15, 32);
    CHECK(f->bpp == 16);
    CHECK(f->bmp.px[0] == 0x2414);
    f = formats::loadFnt(fontA(), 32);
    CHECK(f->bpp == 16);
    CHECK(f->bmp.px[0] == 0x1234);
    // a 32 bit strip (still 2 bytes a pixel in the file): _convert32to16 takes 3 bytes a pixel,
    // _convert32to15 is the 16 to 15 code
    auto s32 = fntBytes("abl", 5, 6, {0, 0, 0}, {0, 0, 0}, {}, all, 0x1234, 32);
    f = formats::loadFnt(s32, 16);
    CHECK(f->bpp == 16);
    CHECK(f->bmp.px[0] == 0x3086);  // bytes 34 12 34
    f = formats::loadFnt(s32, 15);
    CHECK(f->bpp == 15);
    CHECK(f->bmp.px[0] == 0x0914);
    // a depth with no conversion code (24 bit strip) stays as it is
    auto s24 = fntBytes("abl", 5, 6, {0, 0, 0}, {0, 0, 0}, {}, all, 0x1234, 24);
    f = formats::loadFnt(s24, 15);
    CHECK(f->bpp == 24);
    CHECK(f->bmp.px[0] == 0x1234);

    // the FONT of a 15 bit window draws the converted pixels (no text colour: the file's)
    Env e(text("T", "a"), 15);
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    e.run("T^SETCOLOR(0,0,0)");
    auto sf = surface();
    t->draw(sf);
    CHECK(at(sf, 1, 1) == 0x0914);
    CHECK(at(sf, 6, 1) == 0);
}

TEST_CASE("fnt load of a short file: what fread got, the rest uninitialised (CFile::Read 0x10005fe2, N 0x100cd8e0)") {
    std::string full = fontA();
    // cut after the kerning: the trims, pixels and alpha are not in the file
    std::string cut = full.substr(0, 0x14 + 3 + 9);
    auto f = formats::loadFnt(cut);
    REQUIRE(f);
    CHECK(f->letters == "abl");
    CHECK(f->w == 15);
    CHECK(f->h == 6);
    CHECK(f->kerning[1] == 1);
    CHECK(f->left == std::vector<int8_t>{0, 0, 0});  // operator new memory in the dll, 0 here
    REQUIRE(f->bmp.px.size() == 90);
    CHECK(f->bmp.px[0] == 0);
    REQUIRE(f->bmp.alpha.size() == 90);
    CHECK(f->bmp.alpha[1] == 0);
    // cut in the middle of the pixels: the part read is there
    cut = full.substr(0, 0x14 + 3 + 9 + 6 + 20);
    f = formats::loadFnt(cut);
    REQUIRE(f);
    CHECK(f->left == std::vector<int8_t>{1, 0, 2});
    CHECK(f->bmp.px[9] == 0x1234);
    CHECK(f->bmp.px[10] == 0);
    // a header cut short: the fields past the end are the stack's in the dll, 0 here
    f = formats::loadFnt(full.substr(0, 10));
    REQUIRE(f);
    CHECK(f->w == 15);
    CHECK(f->count() == 0);
    // the strict build stops on uninitialised memory; a complete file does not
    CHECK(abortsInStrictMode([&] { formats::loadFnt(full.substr(0, 0x14 + 3 + 9)); }));
    CHECK(abortsInStrictMode([&] { formats::loadFnt(full.substr(0, 10)); }));
    CHECK_FALSE(abortsInStrictMode([&] { formats::loadFnt(full); }));
}

TEST_CASE("FONT: DEF_<family>_<style>_<size>, the first is the base, get ignores case (0x1000529a, 0x10007982)") {
    Env e({});
    auto* f = e.obj<objects::Font>("F");
    REQUIRE(f);
    REQUIRE(f->fonts->fonts.size() == 2);
    CHECK(f->fonts->base == f->fonts->fonts[0].get());
    CHECK(f->fonts->fonts[0]->family == "T");
    CHECK(f->fonts->fonts[0]->style == "STANDARD");
    CHECK(f->fonts->fonts[0]->size == 10);
    CHECK(f->fonts->fonts[1]->style == "BOLD");
    CHECK(f->fonts->height() == 6);
    CHECK(f->fonts->get("t", "bold", 10) == f->fonts->fonts[1].get());
    CHECK(f->fonts->get("T", "BOLD", 11) == nullptr);
    // a file that does not load still gives a (blank) font
    Env e2({"OBJECT=FX", "FX:TYPE=FONT", "FX:DEF_X_STANDARD_9=fonts\\none.fnt"});
    auto* fx = e2.obj<objects::Font>("FX");
    REQUIRE(fx);
    REQUIRE(fx->fonts->fonts.size() == 1);
    CHECK(fx->fonts->height() == 0);
}

TEST_CASE("FONT SETCOLOR / SETSTYLE / SETFAMILY / SETSIZE / GETHEIGHT (0x10002f22, 0x10007162, 0x1000318e, 0x100030bc)") {
    Env e({});
    auto* f = e.obj<objects::Font>("F");
    REQUIRE(f);
    CHECK(e.run("F^SETCOLOR(255,0,0)").type == script::VType::None);
    CHECK(f->fonts->defColor == -2048);  // 0xf800 through a short
    CHECK(f->fonts->fonts[0]->defColor == -2048);
    CHECK(f->fonts->fonts[1]->defColor == -2048);
    CHECK(f->fonts->fonts[0]->color == 0);  // the drawing colour is not touched
    e.run("F^SETCOLOR(8,4,8)");
    CHECK(f->fonts->defColor == 0x0821);
    // the runner names are crossed: SETSTYLE sets the family and SETFAMILY the style
    CHECK(e.run("F^SETSTYLE(\"X\")").type == script::VType::None);
    CHECK(f->fonts->family == "X");
    e.run("F^SETFAMILY(\"Y\")");
    CHECK(f->fonts->style == "Y");
    e.run("F^SETSIZE(3)");
    CHECK(f->fonts->size == 3);
    // the fonts themselves keep their names
    CHECK(f->fonts->fonts[0]->family == "T");
    // GETHEIGHT has no case in run 0x100042c8: null
    CHECK(e.run("F^GETHEIGHT()").type == script::VType::None);
}

TEST_CASE("FONT SETCOLOR and TEXT SETWORDCOLOR in a 15 bit window: 555 (N 0x1005e910 / W 0x1005ed90, N 0x100974b0 / W 0x10097bd0)") {
    Env e(text("T", "ab ba", "3,2,40,20"));
    auto* f = e.obj<objects::Font>("F");
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(f);
    REQUIRE(t);
    e.eng.canvas().bpp = 15;
    e.run("F^SETCOLOR(255,0,0)");
    CHECK(f->fonts->defColor == 0x7c00);
    CHECK(f->fonts->fonts[0]->defColor == 0x7c00);
    CHECK(f->fonts->fonts[1]->defColor == 0x7c00);
    e.run("F^SETCOLOR(256,8,248)");  // r masked to 5 bits
    CHECK(f->fonts->defColor == ((1 << 5) | 31));
    e.run("T^SETWORDCOLOR(1,0,255,0)");
    CHECK(t->htLines[0]->words[1].color == 0x03e0);
    e.run("T^SETWORDCOLOR(0,256,8,248)");
    CHECK(t->htLines[0]->words[0].color == ((1 << 5) | 31));
    // the word is drawn in that value
    auto s = surface();
    t->draw(s);
    CHECK(at(s, 17, 4) == 0x03e0);  // b of ba at 16
    CHECK(at(s, 4, 4) == ((1 << 5) | 31));  // a of ab
    e.eng.canvas().bpp = 16;
    e.run("F^SETCOLOR(255,0,0)");
    CHECK(f->fonts->defColor == -2048);
    e.run("T^SETWORDCOLOR(1,0,255,0)");
    CHECK(t->htLines[0]->words[1].color == 0x07e0);
}

TEST_CASE("TEXT <COLORr,g,b> in a 15 bit window: 555 (CTextFormatCode N 0x100d2ef0 = W 0x100d2f70, addCode lst 0x100d14e0)") {
    Env e(text("T", "", "0,0,40,20"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    e.eng.canvas().bpp = 15;
    t->setText("<COLOR255,0,0>ab<COLOR256,8,248>l");
    REQUIRE(t->codes.size() >= 4);
    CHECK(t->codes[0].mode == 6);
    CHECK(t->codes[0].color == 0x7c00);
    CHECK(t->codes[2].mode == 6);
    CHECK(t->codes[2].color == ((1 << 5) | 31));  // r masked to 5 bits
    // a missing channel: nextToken of an exhausted tokenizer is "", so 0
    t->setText("<COLOR255,255>a");
    CHECK(t->codes[0].color == 0x7fe0);
    // a line starts with the text colour code, the codes after it stay (a line that starts with one loses them)
    t->setText("l<COLOR255,0,0>ab");
    REQUIRE(t->lines.size() == 1);
    CHECK(t->lines[0]->text == "<COLOR65535>l<COLOR31744>ab<COLOR>");
    auto s = surface();
    t->draw(s);
    CHECK(at(s, 0, 1) == 0xffff);  // l in the text colour
    CHECK(at(s, 4, 1) == 0x7c00);  // a at 3, drawn in the 555 red
    CHECK(at(s, 9, 1) == 0x7c00);  // b at 8
    CHECK(at(s, 30, 1) == 0);
    e.eng.canvas().bpp = 16;
    t->setText("l<COLOR255,0,0>ab");
    CHECK(t->codes[1].color == -2048);
    s.fill(0);
    t->draw(s);
    CHECK(at(s, 4, 1) == 0xf800);
}

TEST_CASE("FONT / TEXT: ONINIT handlers are taken") {
    Env e(std::vector<std::string>{"OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=F2", "F2:TYPE=FONT",
                                   "F2:ONINIT={LOG^SET([LOG+\"f\"]);}"} +
          text("T", "ab") + std::vector<std::string>{"T:ONINIT={LOG^SET([LOG+\"t\"]);}"});
    std::string log = e.scene.getObject("LOG")->value().s;
    CHECK(log.size() == 2);
    CHECK(log.find('f') != std::string::npos);
    CHECK(log.find('t') != std::string::npos);
}

// ---- parsing --------------------------------------------------------------------------------

TEST_CASE("CText6::parseText: '|' and '\\r' break, '\\n' dropped, tags (0x10005e25, 0x100030e9)") {
    Env e(text("T", ""));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    auto* f = e.obj<objects::Font>("F");
    auto modes = [&] {
        std::string m;
        for (auto& c : t->codes) m += (char)('0' + c.mode);
        return m;
    };
    e.run("T^SETTEXT(\"ab|cd\")");
    CHECK(modes() == "242");
    CHECK(t->codes[0].text == "ab");
    CHECK(t->codes[2].text == "cd");
    t->setText("x\ny");
    CHECK(modes() == "2");
    CHECK(t->codes[0].text == "xy");
    t->setText("x\ry");
    CHECK(modes() == "242");
    // a style tag toggles the font: BOLD, then STANDARD again; case does not matter
    t->setText("<b>x<B>y");
    CHECK(modes() == "1212");
    CHECK(t->codes[0].font == f->fonts->fonts[1].get());
    CHECK(t->codes[0].text == "<b>");
    CHECK(t->codes[2].font == f->fonts->fonts[0].get());
    // no such style in the collection: no code, the font stays
    t->setText("<I>x");
    CHECK(modes() == "2");
    // unknown tag: the '<' is dropped and the rest is text
    t->setText("<foo>x");
    CHECK(modes() == "2");
    CHECK(t->codes[0].text == "foo>x");
    // no closing bracket: the rest is text
    t->setText("a<b");
    CHECK(t->codes[0].text == "a<b");
    // "<...<": text up to the second '<', which is skipped
    t->setText("a<b<c>d");
    CHECK(modes() == "22");
    CHECK(t->codes[0].text == "a<b");
    CHECK(t->codes[1].text == "c>d");
    // colours: a number, or r,g,b packed 565
    t->setText("<COLOR255,0,0>r<COLOR123>s<COLOR>");
    CHECK(modes() == "62626");
    CHECK(t->codes[0].color == -2048);
    CHECK(t->codes[2].color == 123);
    CHECK(t->codes[4].color == 0);
    // edit box: E, width, name, text
    t->setText("<E,40,nm,tx>");
    CHECK(modes() == "5");
    CHECK(t->codes[0].width == 40);
    CHECK(t->codes[0].name == "nm");
    CHECK(t->codes[0].text == "tx");
}

TEST_CASE("getColoruredText / removeTag (0x1000295a, 0x10005835)") {
    CHECK(objects::colouredText("ab", 5) == "<COLOR5>ab<COLOR>");
    CHECK(objects::colouredText("<COLOR5>ab<COLOR>", 7) == "<COLOR7>ab<COLOR>");
    CHECK(objects::colouredText("<COLOR5>ab<COLOR>", 0) == "ab");
    CHECK(objects::colouredText("x<COLOR5>ab", 7) == "<COLOR7>x<COLOR5>ab<COLOR>");  // only a leading tag strips
    CHECK(objects::removeTag("x<COLORa>y<CO>z<color>", "COLOR") == "xy<CO>z<color>");
    CHECK(objects::removeTag("x<COLORa", "COLOR") == "x");  // the dll spins forever here
    CHECK(objects::packColor(255, 255, 255) == -1);
    CHECK(objects::packColor(8, 4, 8) == 0x0821);
}

// ---- lines ----------------------------------------------------------------------------------

TEST_CASE("splitMultiText: wrapping at the rect width, a null slot after every break (0x10002851)") {
    Env e(text("T", "ab ab ab", "0,0,25,20"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    // "ab" is 5 + 5, " ab" 3 + 5 + 5: the third token passes 25
    REQUIRE(t->lines.size() == 2);
    CHECK(t->lines[0]->text == "<COLOR65535>ab ab<COLOR>");
    CHECK(t->lines[1]->text == "<COLOR65535>ab<COLOR>");  // one leading space cut
    CHECK(e.run("T^GETWIDTH()").i == 23);                   // the widest line
    CHECK(e.run("T^GETHEIGHT()").i == 10);                  // 6 + 6 - (2 * 2 - 2)
    CHECK(t->htLines[0]->first == 0);
    CHECK(t->htLines[1]->first == 2);
    CHECK(e.run("T^GETNUMWORDS()").i == 3);

    // a first word wider than the rect leaves an empty line in front
    t->setJustify({0, 0, 3, 20}, objects::JLeft, objects::JTop);
    e.run("T^SETTEXT(\"ab\")");
    REQUIRE(t->lines.size() == 2);
    CHECK(t->lines[0]->text == "<COLOR65535><COLOR>");
    t->setJustify({0, 0, 40, 20}, objects::JLeft, objects::JTop);

    // a break leaves a null; nothing after the last break, so no line
    e.run("T^SETTEXT(\"ab|\")");
    REQUIRE(t->lines.size() == 2);
    CHECK(t->lines[1] == nullptr);
    CHECK(e.run("T^GETHEIGHT()").i == 4);  // 6 - 2
    e.run("T^SETTEXT(\"a||b\")");
    REQUIRE(t->lines.size() == 5);
    CHECK(t->lines[1] == nullptr);
    CHECK(t->lines[2]->text == "<COLOR65535><COLOR>");
    CHECK(t->lines[3] == nullptr);
    CHECK(e.run("T^GETHEIGHT()").i == 10);  // 3 lines of 6 - (2 * 5 - 2)

    // an open style tag opens the wrapped line again
    t->setJustify({0, 0, 15, 20}, objects::JLeft, objects::JTop);
    e.run("T^SETTEXT(\"<B>ab ab\")");
    REQUIRE(t->lines.size() == 2);
    CHECK(t->lines[1]->text == "<COLOR65535><B>ab<COLOR>");
    CHECK(e.run("T^GETWIDTH()").i == 12);  // bold a and b are 4 + 2
}

TEST_CASE("TEXT justify with a font: the block of lines in the rect (0x100066c2)") {
    Env e(text("T", "ab", "0,0,40,20", "CENTER", "CENTER") + text("R", "ab", "0,0,40,20", "RIGHT", "BOTTOM"));
    auto* t = e.obj<objects::Text>("T");
    auto* r = e.obj<objects::Text>("R");
    REQUIRE(t);
    REQUIRE(r);
    CHECK(t->width == 10);
    CHECK(t->height == 6);
    CHECK(t->posX == 15);
    CHECK(t->posY == 7);
    CHECK(r->posX == 30);
    CHECK(r->posY == 14);
}

// ---- drawing --------------------------------------------------------------------------------

TEST_CASE("TEXT draws the font's letters: inked columns, kerning, +2 spacing, alpha (0x100044f8)") {
    Env e(text("T", "ab"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    auto s = surface();
    t->draw(s);
    // a at 0..2 (strip columns 1..3), advance 5; b kerned by 1: 4..7
    CHECK(at(s, 0, 0) == kHalf);
    for (int y = 0; y < 6; y++) {
        for (int x = 0; x < 3; x++)
            if (x || y) CHECK(at(s, x, y) == 0xffff);
        CHECK(at(s, 3, y) == 0);
        for (int x = 4; x < 8; x++) CHECK(at(s, x, y) == 0xffff);
        CHECK(at(s, 8, y) == 0);
    }
    for (int x = 0; x < 10; x++) CHECK(at(s, x, 6) == 0);
    // after a line the fonts are filled with the collection's colour 0
    auto* f = e.obj<objects::Font>("F");
    CHECK(f->fonts->fonts[0]->color == 0);
    CHECK(f->fonts->fonts[0]->bmp.px[0] == 0);
}

TEST_CASE("TEXT SETCOLOR / colour codes: the line wraps its text in <COLORn>; 0 keeps the font colour") {
    Env e(text("T", "ab"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    e.run("T^SETCOLOR(255,0,0)");
    CHECK(t->color == 0xf800);
    CHECK(t->colorRaw == -2048);
    CHECK(t->text == "<COLOR-2048>ab<COLOR>");
    CHECK(t->lines[0]->text == "<COLOR-2048>ab<COLOR>");
    auto s = surface();
    t->draw(s);
    CHECK(at(s, 1, 1) == 0xf800);
    CHECK(at(s, 5, 1) == 0xf800);
    // black is no colour code: the font draws with what its pixels hold, the file's pixels
    // first, the 0 every line leaves behind afterwards
    e.run("T^SETCOLOR(0,0,0)");
    CHECK(t->lines[0]->text == "ab");
    Env e2(text("T", "ab"));
    auto* t2 = e2.obj<objects::Text>("T");
    e2.run("T^SETCOLOR(0,0,0)");
    auto s2 = surface();
    s2.fill(0x5555);
    t2->draw(s2);
    CHECK(at(s2, 1, 1) == 0x1234);
    s2.fill(0x5555);
    t2->draw(s2);
    CHECK(at(s2, 1, 1) == 0);
    // FONT SETCOLOR is the default a line starts from; the TEXT colour replaces it
    e2.run("F^SETCOLOR(255,0,0)");
    e2.run("T^SETCOLOR(255,255,255)");
    CHECK(t2->lines[0]->text == "<COLOR-1>ab<COLOR>");
}

TEST_CASE("TEXT lines: each at the text's x, height - 4 below the last (0x10005e70)") {
    Env e(text("T", "a|b"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(e.run("T^GETHEIGHT()").i == 8);
    auto s = surface();
    t->draw(s);
    CHECK(at(s, 0, 0) == kHalf);  // a at row 0
    CHECK(at(s, 3, 1) == 0);
    CHECK(at(s, 3, 2) == 0xffff);  // b (strip 5..8 at 0..3) from row 2
    CHECK(at(s, 3, 7) == 0xffff);
    CHECK(at(s, 3, 8) == 0);
}

TEST_CASE("TEXT SETOPACITY: handed to the fonts, alpha times opacity (0x10004638)") {
    Env e(text("T", "ab"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(e.run("T^SETOPACITY(128)").type == script::VType::None);
    auto s = surface();
    t->draw(s);
    CHECK(at(s, 1, 1) == gfx::blendOpacity16(0, 0xffff, (255 * 128) >> 8));
    CHECK(at(s, 0, 0) == gfx::blendOpacity16(0, 0xffff, (128 * 128) >> 8));
    CHECK(e.obj<objects::Font>("F")->fonts->fonts[0]->opacity == 0xff);  // back after the line
}

TEST_CASE("TEXT SETCLIPPING / CLEARCLIPPING: in the text's own coordinates, letters cut (0x10005c2c, 0x10005317)") {
    Env e(text("T", "ab"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(e.run("T^SETCLIPPING(0,0,6,6)").type == script::VType::None);
    CHECK(t->clip.x1 == 6);
    auto s = surface();
    t->draw(s);
    for (int x = 0; x < 3; x++) CHECK(at(s, x, 3) == 0xffff);
    // b's box 5..9 against 6 leaves one column, drawLetter widens it by one: two
    CHECK(at(s, 4, 3) == 0xffff);
    CHECK(at(s, 5, 3) == 0xffff);
    CHECK(at(s, 6, 3) == 0);
    CHECK(at(s, 7, 3) == 0);
    // b's box outside: not drawn
    e.run("T^SETCLIPPING(0,0,4,6)");
    s.fill(0);
    t->draw(s);
    CHECK(at(s, 2, 3) == 0xffff);
    CHECK(at(s, 4, 3) == 0);
    CHECK(e.run("T^CLEARCLIPPING()").type == script::VType::None);
    CHECK(t->clip.x1 == 0);
    s.fill(0);
    t->draw(s);
    CHECK(at(s, 7, 3) == 0xffff);
    // the bounding box takes the clip, moved by the position
    e.run("T^SETCLIPPING(2,1,6,4)");
    gfx::Rect b = t->boundingBox();
    CHECK(b.x0 == 2);
    CHECK(b.y0 == 1);
    CHECK(b.x1 == 6);
    CHECK(b.y1 == 4);
}

TEST_CASE("TEXT PASTE draws nothing: CGraphicsObject::redraw skips an object without pixels (0x10001933)") {
    Env e(text("T", "ab"));
    auto* t = e.obj<objects::Text>("T");
    auto s = surface();
    t->drawAt(s, 0, 0);
    for (auto p : s.px) CHECK(p == 0);
}

// ---- words ----------------------------------------------------------------------------------

TEST_CASE("TEXT word methods: index, position, width, search, colour (0x10001005 .. 0x10006ac8)") {
    Env e(text("T", "ab ba", "3,2,40,20"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(e.run("T^GETNUMWORDS()").i == 2);
    CHECK(e.run("T^GETWORDAT(0)").s == "ab");
    CHECK(e.run("T^GETWORDAT(1)").s == "ba");
    CHECK(e.run("T^GETWORDAT(2)").s == "");
    // before a redraw the ranges are not set (garbage in the dll, 0 here)
    CHECK(e.run("T^GETWORDPOSX(1)").i == 0);  // the line itself is placed by the redraw too
    CHECK(e.run("T^GETWORDPOSY(1)").i == 2);
    auto s = surface();
    t->draw(s);
    // x ranges are screen x; the position adds the text's x / y once more
    CHECK(e.run("T^GETWORDPOSX(0)").i == 6);
    CHECK(e.run("T^GETWORDPOSX(1)").i == 16);
    CHECK(e.run("T^GETWORDPOSY(0)").i == 4);
    CHECK(e.run("T^GETWORDPOSX(5)").i == -1);
    CHECK(e.run("T^GETWORDWIDTH(0)").i == 9);   // 3 .. 12
    CHECK(e.run("T^GETWORDWIDTH(1)").i == 14);  // 13 .. 27, the last word ends at x
    CHECK(e.run("T^GETWORDWIDTH(7)").i == 0);
    CHECK(e.run("T^GETWORDATXY(12,3)").i == 0);
    CHECK(e.run("T^GETWORDATXY(13,8)").i == 1);
    CHECK(e.run("T^GETWORDATXY(13,9)").i == -1);
    CHECK(e.run("T^GETWORDATXY(40,3)").i == -1);
    CHECK(e.run("T^SEARCH(\"ba\",0)").i == 1);
    CHECK(e.run("T^SEARCH(\"ab\",0)").i == 0);
    CHECK(e.run("T^SEARCH(\"ab\",1)").i == -1);  // the dll spins forever when not found
    CHECK(e.run("T^SEARCH(\"zz\",0)").i == -1);
    // SETWORDCOLOR(i, r, g, b): the word in that colour, the others as before
    CHECK(e.run("T^SETWORDCOLOR(1,255,0,0)").type == script::VType::None);
    CHECK(t->htLines[0]->words[1].color == -2048);
    s.fill(0);
    t->draw(s);
    CHECK(at(s, 4, 4) == 0xffff);   // a of ab
    CHECK(at(s, 17, 4) == 0xf800);  // b of ba at 16
    CHECK(at(s, 23, 4) == 0xf800);  // a of ba at 22
}

TEST_CASE("TEXT RECT: toVector on \", \\n\\r\", elements 0..3 unchecked (getPropertyRectValue N 0x100da1c0, getRectValue N 0x100dc1e0)") {
    // spaces split as commas do
    Env e(text("T", "a", "1 2, 30\r40"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(t->rect.x0 == 1);
    CHECK(t->rect.y0 == 2);
    CHECK(t->rect.x1 == 30);
    CHECK(t->rect.y1 == 40);
    // fewer than 4 values: the dll reads a null CXString; guarded 0 for the missing ones
    Env e2(text("T", "a", "5,6"));
    auto* t2 = e2.obj<objects::Text>("T");
    REQUIRE(t2);
    CHECK(t2->rect.x0 == 5);
    CHECK(t2->rect.y0 == 6);
    CHECK(t2->rect.x1 == 0);
    CHECK(t2->rect.y1 == 0);
    CHECK(abortsInStrictMode([] { Env s(text("T", "a", "5,6")); }));
    CHECK(abortsInStrictMode([] { Env s(text("T", "a", "")); }));
    CHECK_FALSE(abortsInStrictMode([] { Env s(text("T", "a", "0,0,40,20")); }));
    // no RECT property at all: the zero rect, no read
    CHECK_FALSE(abortsInStrictMode([] {
        Env s({"OBJECT=T", "T:TYPE=TEXT", "T:FONT=F", "T:TEXT=a", "T:VISIBLE=TRUE"});
    }));
    Env e3({"OBJECT=T", "T:TYPE=TEXT", "T:FONT=F", "T:TEXT=a"});
    CHECK(e3.obj<objects::Text>("T")->rect.x1 == 0);
}

TEST_CASE("TEXT GetBoundingBox: cut to the destiny a draw set, not to the canvas it is on (N 0x100b8d80)") {
    // "abab" is 4 letters, 3 + 2 each with the kerning: 0..19 wide, 6 high, at 10,4
    auto lines = text("T", "abab", "10,4,60,30") + std::vector<std::string>{"T:TOCANVAS=TRUE"};
    Env e(lines);
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    t->setVisible(false);
    REQUIRE(e.eng.canvas().contains(t));
    int x1 = 10 + t->width, y1 = 4 + t->height;
    // queued but never drawn: no destiny, no cut
    auto s = surface(20, 8);
    e.eng.canvas().render(s);
    CHECK(t->boundingBox().x1 == x1);
    CHECK(t->boundingBox().y1 == y1);
    // drawn once: the destiny is the 20 x 8 surface
    t->setVisible(true);
    e.eng.canvas().render(s);
    CHECK(t->boundingBox().x1 == 20);
    CHECK(t->boundingBox().y1 == 8);
    // off the canvas the destiny stays
    e.eng.canvas().remove(t);
    CHECK(t->boundingBox().x1 == 20);
    CHECK(t->boundingBox().y1 == 8);
    CHECK(t->boundingBox().x0 == 10);
}

TEST_CASE("FONT / TEXT serialize (CMC_Font::serialize N 0x1005e5b0, CMC_Text::serialize N 0x100956e0)") {
    auto str = [](const std::string& s) {
        std::string d;
        for (int i = 0; i < 4; i++) d += (char)((s.size() >> (8 * i)) & 0xff);
        return d + s;
    };
    auto i32 = [](int v) {
        std::string d;
        for (int i = 0; i < 4; i++) d += (char)(((uint32_t)v >> (8 * i)) & 0xff);
        return d;
    };
    Env e(text("T", "ab|cd", "1,2,40,20", "RIGHT", "BOTTOM") +
          std::vector<std::string>{"T:TOCANVAS=TRUE", "T:PRIORITY=7"});
    auto* f = e.obj<objects::Font>("F");
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(f);
    REQUIRE(t);
    // FONT storing: the count, then family, style, size of each
    objects::XArchive ar;
    f->serialize(ar);
    CHECK(ar.data == i32(2) + str("T") + str("STANDARD") + i32(10) + str("T") + str("BOLD") + i32(10));
    // loading: a new collection of file-less fonts with those names; a text keeps the old one
    auto old = f->fonts;
    objects::XArchive in;
    in.storing = false;
    in.data = i32(1) + str("X") + str("ITALIC") + i32(12);
    f->serialize(in);
    REQUIRE(f->fonts != old);
    REQUIRE(f->fonts->fonts.size() == 1);
    CHECK(f->fonts->fonts[0]->family == "X");
    CHECK(f->fonts->fonts[0]->style == "ITALIC");
    CHECK(f->fonts->fonts[0]->size == 12);
    CHECK(f->fonts->fonts[0]->height() == 0);  // no file
    CHECK(f->fonts->base == f->fonts->fonts[0].get());
    CHECK(t->font == old);
    // a count past the end is the stack's in the dll
    objects::XArchive sh;
    sh.storing = false;
    sh.data = "\x01";
    CHECK(abortsInStrictMode([&] { f->serialize(sh); }));
    // TEXT storing: VJUSTIFY, HJUSTIFY, RECT, PRIORITY, FONT, queued, visible, the text
    objects::XArchive at;
    t->serialize(at);
    CHECK(at.data == str("BOTTOM") + str("RIGHT") + str("1,2,40,20") + i32(7) + str("F") + std::string("\x01\x01", 2) +
                         str("ab|cd"));
    e.eng.canvas().remove(t);
    t->visible = false;
    objects::XArchive at2;
    t->serialize(at2);
    CHECK(at2.data.substr(at2.data.size() - 11, 2) == std::string("\0\0", 2));
    // loading: the five fields only, the text and its layout stay
    objects::XArchive ti;
    ti.storing = false;
    ti.data = str("TOP") + str("LEFT") + str("0,0,1,1") + i32(3) + str("FB") + std::string("\x01\x01", 2) + str("zz");
    int x = t->posX;
    t->serialize(ti);
    CHECK(t->vjustProp == "TOP");
    CHECK(t->hjustProp == "LEFT");
    CHECK(t->rectProp == "0,0,1,1");
    CHECK(t->priority == 3);
    CHECK(t->fontName == "FB");
    CHECK(t->text == "ab|cd");
    CHECK(t->posX == x);
    CHECK(t->hjust == objects::JRight);
    CHECK_FALSE(t->visible);
}

TEST_CASE("TEXT on a single font: splitText, no codes, letters 2 further apart (N 0x100c4680, 0x100d25a0, 0x100d23f0, 0x100d0520)") {
    Env e(text("T", "", "0,0,12,20"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    auto file = formats::loadFnt(fontA());
    REQUIRE(file);
    auto single = std::make_shared<objects::SimpleFont>(std::make_shared<formats::FntFile>(*file));
    CHECK_FALSE(single->isMultifont());
    CHECK(e.obj<objects::Font>("F")->fonts->isMultifont());
    e.run("T^SETCOLOR(0,0,0)");  // no colour code around the lines
    t->setFont(single);
    t->setText("ab ba");
    // parseText makes no code for a single font
    CHECK(t->codes.empty());
    // the rect is 12 wide: "ab" is 10, "ab ba" 24, so two lines of the raw words
    REQUIRE(t->lines.size() == 2);
    CHECK(t->lines[0]->text == "ab");
    CHECK(t->lines[1]->text == "ba");
    CHECK(t->htLines.empty());
    CHECK(t->lines[0]->lineLength() == 10);  // getLength(font, text): 3 + 2, 4 - 1 + 2
    CHECK(t->textLength() == 11);           // "ba": 4 + 2, 3 + 2
    // drawn letter by letter, drawLetter's advance + 2: b of the first line at 7 - 5 - 1
    auto s = surface();
    s.fill(0x5555);
    t->draw(s);
    CHECK(at(s, 0, 1) == 0x1234);   // a, inked from column 1 of its cell
    CHECK(at(s, 2, 1) == 0x1234);
    CHECK(at(s, 4, 1) == 0x5555);   // the multi font path would have b here
    CHECK(at(s, 6, 1) == 0x1234);   // b at 6 .. 9
    CHECK(at(s, 9, 1) == 0x1234);
    CHECK(at(s, 10, 1) == 0x5555);
    // the second line, 6 - 4 lower: b at 0, in the colour 0 the first line's Redraw left
    CHECK(at(s, 0, 7) == 0);
    CHECK(at(s, 4, 7) == 0x5555);
    // the text colour wraps the text in a code; its letters count for the split, so the first
    // token alone passes the width and an empty line comes first
    e.run("T^SETCOLOR(255,255,255)");
    REQUIRE(t->lines.size() == 3);
    CHECK(t->lines[0]->text == "<COLOR-1><COLOR>");
    CHECK(t->lines[1]->text == "<COLOR-1>ab<COLOR>");
}

TEST_CASE("CSimpleFont6(window, element): FILENAME, FAMILY, STYLE, SIZE (N 0x100ce9e0)") {
    Env e({});
    auto f = script::parseCnvLines({"OBJECT=X", "X:FILENAME=fonts\\a.fnt", "X:FAMILY=T", "X:STYLE=BOLD", "X:SIZE=7"});
    auto sf = objects::SimpleFont::fromElement(&e.scene, f.find("X"));
    REQUIRE(sf);
    REQUIRE(sf->fnt);
    CHECK(sf->fnt->letters == "abl");
    CHECK(sf->height() == 6);
    CHECK(sf->family == "T");
    CHECK(sf->style == "BOLD");
    CHECK(sf->size == 7);
    CHECK(sf->defColor == 0xffff);
    CHECK_FALSE(sf->isMultifont());
    // no FILENAME: no file is read
    auto g = script::parseCnvLines({"OBJECT=Y", "Y:FAMILY=Q"});
    auto sg = objects::SimpleFont::fromElement(&e.scene, g.find("Y"));
    CHECK(sg->fnt == nullptr);
    CHECK(sg->family == "Q");
    CHECK(sg->size == 0);
}

TEST_CASE("CText6::Move: a sized justify rect is justified again, else the position moves (N 0x100d1a40)") {
    objects::TextLine l;
    l.width = 4;
    l.setJustify({0, 0, 10, 10}, objects::JRight, objects::JTop);
    CHECK(l.posX == 6);
    l.move(3, 4);
    CHECK(l.rect.x0 == 3);
    CHECK(l.rect.y1 == 14);
    CHECK(l.posX == 9);
    CHECK(l.posY == 4);
    objects::TextLine m;
    m.posX = 5;
    m.rect = {2, 2, 2, 9};  // no width: CGraphicsObject::Move
    m.move(1, 2);
    CHECK(m.posX == 6);
    CHECK(m.posY == 2);
    CHECK(m.rect.x0 == 2);
}

TEST_CASE("TEXT word ranges before a Redraw are uninitialised (CText6::setText N 0x100d2c30, setFont N 0x100d2b40)") {
    Env e(text("T", "ab ba", "3,2,40,20"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    // the guarded build reads 0, the strict one stops: the dll reads heap garbage
    CHECK(e.run("T^GETWORDPOSX(1)").i == 0);
    CHECK(e.run("T^GETWORDWIDTH(0)").i == 0);
    CHECK(abortsInStrictMode([&] { e.run("T^GETWORDPOSX(1)"); }));
    CHECK(abortsInStrictMode([&] { e.run("T^GETWORDPOSY(1)"); }));
    CHECK(abortsInStrictMode([&] { e.run("T^GETWORDWIDTH(0)"); }));
    CHECK(abortsInStrictMode([&] { e.run("T^GETWORDATXY(5,3)"); }));
    // the counted words and the line's first are set by setText / splitMultiText
    CHECK_FALSE(abortsInStrictMode([&] { e.run("T^GETNUMWORDS()"); }));
    CHECK_FALSE(abortsInStrictMode([&] { e.run("T^GETWORDAT(1)"); }));
    auto s = surface();
    t->draw(s);
    CHECK_FALSE(abortsInStrictMode([&] {
        e.run("T^GETWORDPOSX(1)");
        e.run("T^GETWORDPOSY(1)");
        e.run("T^GETWORDWIDTH(0)");
        e.run("T^GETWORDATXY(5,3)");
    }));
    // a second text code of a line counts its words but draws into the same word: the last
    // word's range is never written
    Env e2(text("T", "ab<COLOR5>ba", "3,2,40,20"));
    auto* t2 = e2.obj<objects::Text>("T");
    REQUIRE(t2);
    auto s2 = surface();
    t2->draw(s2);
    CHECK(e2.run("T^GETNUMWORDS()").i == 2);
    CHECK(e2.run("T^GETWORDWIDTH(1)").i == 0);
    CHECK(abortsInStrictMode([&] { e2.run("T^GETWORDWIDTH(1)"); }));
    CHECK_FALSE(abortsInStrictMode([&] { e2.run("T^GETWORDWIDTH(0)"); }));
    // a line's setFont reads the font's default colour with no null check
    objects::TextLine l;
    CHECK(abortsInStrictMode([&] { l.setFont(nullptr); }));
    l.setFont(nullptr);
    CHECK(l.font == nullptr);
}

TEST_CASE("TEXT GETWORDAT off a code's end: the byte before the text (CText6::getWordAt N 0x100d1e40)") {
    // two text codes in a line: the count runs on, the position starts again at each code
    Env e(text("T", "ab<COLOR5>ba", "3,2,40,20"));
    CHECK(e.run("T^GETNUMWORDS()").i == 2);
    CHECK(e.run("T^GETWORDAT(0)").s == "ab");
    // word 1 is counted off the end of "ab": Find(' ', -1), then Right(-1)
    CHECK(e.run("T^GETWORDAT(1)").s == "");
    CHECK(abortsInStrictMode([&] { e.run("T^GETWORDAT(1)"); }));
    CHECK_FALSE(abortsInStrictMode([&] { e.run("T^GETWORDAT(0)"); }));
    Env e2(text("T", "ab ba", "3,2,40,20"));
    CHECK_FALSE(abortsInStrictMode([&] { e2.run("T^GETWORDAT(1)"); }));
    CHECK(e2.run("T^GETWORDAT(1)").s == "ba");
}

TEST_CASE("TEXT words over lines: indices count on from the line before") {
    Env e(text("T", "ab|ba ab"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(e.run("T^GETNUMWORDS()").i == 3);
    CHECK(e.run("T^GETWORDAT(2)").s == "ab");
    // the first line has ab at 0 < 1 and would spin forever in the dll; guarded it gives up
    CHECK(e.run("T^SEARCH(\"ab\",1)").i == 2);
    auto s = surface();
    t->draw(s);
    CHECK(e.run("T^GETWORDPOSY(1)").i == 2);  // second line at 6 - 4
    CHECK(e.run("T^GETWORDATXY(1,1)").i == 0);
    CHECK(e.run("T^GETWORDATXY(1,6)").i == 1);  // rows overlap by 4: the later line wins
}

// ---- runner -----------------------------------------------------------------------------------

TEST_CASE("TEXT SETTEXTDOUBLE: decimals cut, a STRING argument variable too (0x10005b1e)") {
    Env e(text("T", "") + std::vector<std::string>{"OBJECT=S", "S:TYPE=STRING", "S:VALUE=3.14159", "OBJECT=D",
                                                    "D:TYPE=DOUBLE", "D:VALUE=1.5"});
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(e.run("T^SETTEXTDOUBLE(S,2)").type == script::VType::None);
    CHECK(t->text == "3.14");
    CHECK(e.scene.getObject("S")->value().s == "3.14");
    e.run("T^SETTEXTDOUBLE(\"2.5\",3)");  // past the end: strncpy pads with NULs in the dll
    CHECK(t->text == "2.5");
    e.run("T^SETTEXTDOUBLE(\"7\",2)");
    CHECK(t->text == "7");
    e.run("T^SETTEXTDOUBLE(\"1.99\",-1)");
    CHECK(t->text == "1.99");
    e.run("T^SETTEXTDOUBLE(\"1.99\",0)");
    CHECK(t->text == "1.");
}

TEST_CASE("TEXT SHOW / SETPOSITION / MOVE / GETPOSITIONX/Y / GETWIDTH / GETHEIGHT / SETPRIORITY") {
    Env e(text("T", "ab") + std::vector<std::string>{"T:TOCANVAS=TRUE", "T:PRIORITY=3"});
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(e.run("T^HIDE()").type == script::VType::None);
    CHECK_FALSE(t->isVisible());
    CHECK(e.run("T^SHOW()").type == script::VType::None);
    CHECK(t->isVisible());
    CHECK(e.run("T^GETWIDTH()").i == 10);
    CHECK(e.run("T^GETHEIGHT()").i == 6);
    // setPosition 0x10005c9a: the justify rect moved, justified again
    CHECK(e.run("T^SETPOSITION(10,5)").type == script::VType::None);
    CHECK(t->rect.x0 == 10);
    CHECK(t->rect.x1 == 50);
    CHECK(t->rect.y1 == 25);
    CHECK(e.run("T^GETPOSITIONX()").i == 10);
    CHECK(e.run("T^GETPOSITIONY()").i == 5);
    // move 0x100020c2: the rect moves by dx, dy
    CHECK(e.run("T^MOVE(1,2)").type == script::VType::None);
    CHECK(t->rect.x0 == 11);
    CHECK(t->rect.y0 == 7);
    CHECK(e.run("T^GETPOSITIONX()").i == 11);
    CHECK(e.run("T^GETPOSITIONY()").i == 7);
    CHECK(e.eng.canvas().priority(t) == 3);
    CHECK(e.run("T^SETPRIORITY(7)").type == script::VType::None);
    CHECK(e.eng.canvas().priority(t) == 7);
    CHECK(e.run("T^INVALIDATE()").type == script::VType::None);
    // anything for CMC_Runner: run there, result dropped
    CHECK(e.run("T^GETNAME()").type == script::VType::None);
}

TEST_CASE("TEXT SETRECT: a graphics object's getRect or four ints, else nothing (0x100019b5)") {
    Env e(text("T", "ab") + text("T2", "ab", "5,1,40,20"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(e.run("T^SETRECT(\"T2\")").type == script::VType::None);
    CHECK(t->rect.x0 == 5);
    CHECK(t->rect.y0 == 1);
    CHECK(t->rect.x1 == 15);
    CHECK(t->rect.y1 == 7);
    CHECK(t->posX == 5);
    e.run("T^SETRECT(2,3,30,30)");
    CHECK(t->rect.x0 == 2);
    CHECK(t->posY == 3);
    e.run("T^SETRECT(9,9)");
    CHECK(t->rect.x0 == 2);
    e.run("T^SETRECT(\"NOPE\")");  // a null object in the dll
    CHECK(t->rect.x0 == 2);
}

TEST_CASE("TEXT ISNEAR: shared area in percent of the bounding box (0x10006ad2, 0x100028dd)") {
    Env e(text("T", "ab") + text("T2", "ab", "5,0,40,20") + text("E", ""));
    // T is 0,0 .. 10,6
    CHECK(e.run("T^ISNEAR(0,0,5,6,50)").b);
    CHECK_FALSE(e.run("T^ISNEAR(0,0,5,6,51)").b);
    CHECK(e.run("T^ISNEAR(20,20,30,30,0)").b);  // 0 shared, distance 0
    CHECK_FALSE(e.run("T^ISNEAR(20,20,30,30,1)").b);
    CHECK(e.run("T^ISNEAR(\"T2\",50)").b);
    CHECK_FALSE(e.run("T^ISNEAR(\"T2\",60)").b);
    CHECK_FALSE(e.run("T^ISNEAR(\"NOPE\",0)").b);
    CHECK_FALSE(e.run("E^ISNEAR(0,0,5,5,0)").b);  // empty box: 0 / 0
    // N 0x10096a10: a count other than 2 reads five parameters, missing ones past the vector
    // (guarded 0); two read the distance as parameter 4 and an object that is not there through
    CHECK(e.run("T^ISNEAR(0,0,5)").b);  // the rect 0,0,5,0 and distance 0: 0 >= 0
    CHECK(abortsInStrictMode([&] { e.run("T^ISNEAR(0,0,5)"); }));
    CHECK(abortsInStrictMode([&] { e.run("T^ISNEAR(0,0,5,6)"); }));
    CHECK(abortsInStrictMode([&] { e.run("T^ISNEAR(\"T2\",50)"); }));
    CHECK(abortsInStrictMode([&] { e.run("T^ISNEAR(\"NOPE\",0)"); }));
    CHECK_FALSE(abortsInStrictMode([&] { e.run("T^ISNEAR(0,0,5,6,50)"); }));
}

TEST_CASE("TEXT SETFONT: width from the old lines, height of the new font (0x1000184d, 0x10004872)") {
    Env e(text("T", "ab"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(e.run("T^SETFONT(\"FB\")").type == script::VType::None);
    CHECK(e.run("T^GETWIDTH()").i == 10);
    CHECK(e.run("T^GETHEIGHT()").i == 7);
    CHECK(t->lines[0]->lineLength() == 12);
    e.run("T^SETTEXT(\"ab\")");
    CHECK(e.run("T^GETWIDTH()").i == 12);
    e.run("T^SETFONT(\"NOPE\")");
    CHECK(t->font == e.obj<objects::Font>("FB")->fonts);
}

TEST_CASE("TEXT LOAD: the file through fgets, line feeds dropped by the parser (0x10005c3b, 0x10001ec9)") {
    Env e(text("T", "x"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    platform::vfs().put("txt/l.txt", "ab\r\ncd\r\n");
    CHECK(e.run("T^LOAD(\"txt/l.txt\")").type == script::VType::None);
    CHECK(t->text == "ab\n\ncd\n\n\n");
    REQUIRE(t->codes.size() == 1);
    CHECK(t->codes[0].text == "abcd");
    CHECK(e.run("T^GETWIDTH()").i == 14);  // c and d are not in the font: 2 each
    platform::vfs().put("txt/m.txt", "ab");
    e.run("T^LOAD(\"txt/m.txt\")");
    CHECK(t->text == "ab\n");
    e.run("T^LOAD(\"txt/none.txt\")");  // feof(NULL) in the dll
    CHECK(t->text == "ab\n");
}

TEST_CASE("TEXT DRAWONTO: queued on any graphics object, painted only by an IMAGE (0x10004f57, N 0x10096e20)") {
    Env e(text("T", "ab") + text("T2", "ab"));
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    CHECK(e.run("T^DRAWONTO(\"T2\")").type == script::VType::None);
    e.run("T^DRAWONTO(\"T2\",5)");
    e.run("T^DRAWONTO(\"NOPE\")");
    REQUIRE(t->drawnOnto.size() == 2);
    CHECK(t->drawnOnto[0].second == 0);
    CHECK(t->drawnOnto[1].second == 5);
    // CGraphicsObject::addObject N 0x100bc720 on any graphics object: the TEXT target queues the
    // text each time (contains never matches) and gets its backup; its Redraw paints nothing
    auto* t2 = e.obj<objects::Text>("T2");
    REQUIRE(t2);
    REQUIRE(t2->validationQueue.size() == 2);
    CHECK(t2->validationQueue[0] == static_cast<gfx::Drawable*>(t));
    CHECK(t2->hasBackup);
    auto s = surface();
    t2->draw(s);
    CHECK(at(s, 1, 1) == 0xffff);  // T2's own letters only
    // the text going away is taken out of every queue (~CGraphicsObject 0x100bd960 -> onDestroy)
    auto owned = e.scene.removeObject(t);
    owned.reset();
    CHECK(t2->validationQueue.empty());
}

#ifdef BLOOMOO_GAME_DIR
namespace {
// a queue entry that leaves a mark where it is redrawn
struct Mark : gfx::Drawable {
    int x = 0, y = 0;
    bool isVisible() const override { return true; }
    void setVisible(bool) override {}
    gfx::Rect boundingBox() const override { return {x, y, x + 1, y + 1}; }
    void draw(gfx::Surface&) override {}
    void drawAt(gfx::Surface& dst, int px, int py) override {
        if (px >= 0 && py >= 0 && px < dst.w && py < dst.h) dst.px[(size_t)py * dst.w + px] = 0x1234;
    }
};
const char* kImg = "$DANE\\GAME\\PRZYGODA\\KOLEJ\\IMGMAPA11.IMG";  // 20x15 at 0,0
}  // namespace

TEST_CASE("IMAGE validation queue: Redraw restores the pixels, then redraws each entry in order (0x100058cb, 0x10004c50)") {
    Env e(text("T", "ab") + std::vector<std::string>{"OBJECT=I", "I:TYPE=IMAGE", std::string("I:FILENAME=") + kImg,
                                                     "I:VISIBLE=TRUE"});
    auto* img = e.obj<objects::Image>("I");
    REQUIRE(img);
    REQUIRE(img->bitmap());
    auto plain = surface(40, 20);
    img->draw(plain);
    // a TEXT goes on the queue every time (the lookup never finds the wrapper), draws nothing
    e.run("T^DRAWONTO(\"I\")");
    e.run("T^DRAWONTO(\"I\",3)");
    REQUIRE(img->queue.size() == 2);
    CHECK(img->queue[0] == e.obj<objects::Text>("T"));
    auto s = surface(40, 20);
    img->draw(s);
    CHECK(s.px == plain.px);
    // an entry with pixels lands at its own position in the image's pixels, every frame from
    // the restored copy
    Mark m;
    m.x = 2;
    m.y = 3;
    img->addObject(&m);
    img->x = 5;
    s.fill(0);
    img->draw(s);
    CHECK(at(s, 7, 3) == 0x1234);
    // Redraw draws the queue into the own pixels (+0x44) after restoring them from +0x30
    CHECK(img->bitmap()->px[3 * 20 + 2] == 0x1234);
    img->removeObject(&m);
    // the text leaves the queue when it goes
    auto gone = e.scene.removeObject(e.obj<objects::Text>("T"));
    gone.reset();
    CHECK(img->queue.empty());
}

TEST_CASE("IMAGE LOAD after DRAWONTO: a new CImage, no queue and no backup (CMC_Image::load 0x10003de6)") {
    Env e(text("T", "ab") + std::vector<std::string>{"OBJECT=I", "I:TYPE=IMAGE", std::string("I:FILENAME=") + kImg,
                                                     "I:VISIBLE=TRUE"});
    auto* img = e.obj<objects::Image>("I");
    REQUIRE(img);
    Mark m;
    img->addObject(&m);
    e.run("T^DRAWONTO(\"I\")");
    REQUIRE(img->queue.size() == 2);
    e.run(std::string("I^LOAD(\"") + kImg + "\")");
    CHECK(img->queue.empty());
    auto s = surface(40, 20);
    img->draw(s);
    CHECK(at(s, 0, 0) == img->bitmap()->px[0]);  // nothing painted, nothing accumulated
}

TEST_CASE("IMAGE queue with an ANIMO: CAnimo6::redraw 0x100af330, its current frame into the image") {
    Env e(std::vector<std::string>{"OBJECT=I", "I:TYPE=IMAGE", std::string("I:FILENAME=") + kImg, "I:VISIBLE=TRUE",
                                   "OBJECT=A", "A:TYPE=ANIMO", "A:FILENAME=$COMMON\\CURSOR.ANN", "A:VISIBLE=TRUE"});
    auto* img = e.obj<objects::Image>("I");
    auto* an = e.obj<objects::Animo>("A");
    REQUIRE(img);
    REQUIRE(an);
    REQUIRE(img->bitmap());
    const formats::Bitmap b = *img->bitmap();  // a copy: the queue redraw writes the own pixels
    e.run("A^SETPOSITION(0,0)");
    auto plain = surface(40, 20);
    img->draw(plain);
    // what the dll paints: the image's pixels, the animo's frame draw into them, then the image
    gfx::Surface px;
    px.w = b.w;
    px.h = b.h;
    px.px = b.px;
    an->draw(px);
    formats::Bitmap want = b;
    want.px = px.px;
    auto expect = surface(40, 20);
    gfx::blit(expect, want, img->x, img->y, img->opacity);

    img->addObject(an);
    auto s = surface(40, 20);
    img->draw(s);
    CHECK(s.px == expect.px);
    CHECK(s.px != plain.px);  // the frame did land on the image
    CHECK(img->bitmap()->px == want.px);  // Redraw 0x100058cb paints into the own pixels (+0x44)
}
#endif

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("TEXT with arial14: width and letter pixels from the font file") {
    Env e({"OBJECT=AR", "AR:TYPE=FONT", "AR:DEF_ARIAL_STANDARD_14=$COMMON\\ARIAL14.FNT", "OBJECT=T",
           "T:TYPE=TEXT", "T:FONT=AR", "T:TEXT=Hello", "T:RECT=0,0,200,40", "T:HJUSTIFY=LEFT",
           "T:VJUSTIFY=TOP", "OBJECT=H", "H:TYPE=TEXT", "H:FONT=AR", "H:TEXT=H", "H:RECT=0,0,200,40",
           "H:HJUSTIFY=LEFT", "H:VJUSTIFY=TOP"});
    auto* t = e.obj<objects::Text>("T");
    REQUIRE(t);
    auto d = platform::vfs().read(engine::resolveFile("$COMMON\\ARIAL14.FNT", ""));
    REQUIRE(d);
    auto f = formats::loadFnt(*d);
    REQUIRE(f);
    std::string s = "Hello";
    int w = 0;
    for (size_t k = 0; k < s.size(); k++) w += f->getLetterWidth(k ? s[k - 1] : 0, s[k]) + 2;
    CHECK(e.run("T^GETWIDTH()").i == w);
    CHECK(e.run("T^GETHEIGHT()").i == 22);
    auto sf = surface(200, 40);
    e.obj<objects::Text>("H")->draw(sf);
    int h = f->find('H');
    for (int y = 0; y < f->h; y++)
        for (int x = 0; x < f->glyphWidth(h); x++) {
            uint8_t a = f->bmp.alpha[(size_t)y * f->w + f->glyphX(h) + x];
            CHECK(at(sf, x, y) == gfx::blendAlpha16(0, 0xffff, a));
        }
}
#endif
