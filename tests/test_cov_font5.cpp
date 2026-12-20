// the ann fonts: CSimpleFont6::create with its offsets and kerning, CFont5, the application's
// default font. none is reached in RiKN or RiKwA (export table only)
#include <doctest.h>

#include "engine/engine.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "formats/font.h"
#include "gfx/surface.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/font5.h"
#include "objects/misc.h"
#include "platform/vfs.h"
#include "script/cnv.h"

#include <csignal>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;

namespace {

bool abortsInStrictMode(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}

formats::Bitmap alphaBmp(int w, int h, std::initializer_list<std::pair<int, int>> set) {
    formats::Bitmap b;
    b.w = w;
    b.h = h;
    b.px.assign((size_t)w * h, 0);
    b.alpha.assign((size_t)w * h, 0);
    for (auto [x, y] : set) b.alpha[(size_t)y * w + x] = 0xff;
    return b;
}

// two 4 x 5 frames, event 0's records named "A" and "B". A's alpha at (1,1) (1,2) (1,3) (2,1),
// B's at (1,2) (1,3); every pixel of A 0x1234, of B 0x5678, the borders 0x0f0f
std::shared_ptr<engine::AnnData> letterAnn(bool names = true) {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    auto img = [&](uint16_t v, std::initializer_list<std::pair<int, int>> set) {
        formats::AnnImage im;
        im.w = 4;
        im.h = 5;
        im.packed.w = 4;
        im.packed.h = 5;
        im.packed.alpha.assign(20, 0);
        for (int y = 0; y < 5; y++)
            for (int x = 0; x < 4; x++) {
                uint16_t p = (x == 0 || x == 3 || y == 0 || y == 4) ? 0x0f0f : v;
                im.packed.data.push_back((uint8_t)(p & 0xff));
                im.packed.data.push_back((uint8_t)(p >> 8));
            }
        for (auto [x, y] : set) im.packed.alpha[(size_t)y * 4 + x] = 0xff;
        // the corners, which CFont5::load clears
        for (int k : {0, 3, 16, 19}) im.packed.alpha[(size_t)k] = 0x80;
        d->file.images.push_back(im);
    };
    img(0x1234, {{1, 1}, {1, 2}, {1, 3}, {2, 1}});
    img(0x5678, {{1, 2}, {1, 3}});
    formats::AnnEvent e;
    e.name = "E";
    e.raw.assign(0x43, 0);
    e.raw[0x36] = 0xff;
    for (int i = 0; i < 2; i++) {
        e.imageIndex.push_back(i);
        formats::AnnFrameRef f;
        if (names) {
            f.namePtr = 1;
            f.name = i ? "B" : "A";
        }
        e.frames.push_back(f);
    }
    d->file.events.push_back(e);
    return d;
}

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    std::shared_ptr<engine::AnnData> keep;  // the resources hold it weakly
    explicit Env(std::shared_ptr<engine::AnnData> d) : keep(d) {
        scene.setEngine(&eng);
        engine::Resources::Prepared p;
        p.anns.push_back({engine::resolveFile("L.ANN", scene.fileDir()), d});
        eng.resources().adopt(p);
    }
};

int i32At(const std::string& d, size_t o) {
    return (int)((uint8_t)d[o] | ((uint8_t)d[o + 1] << 8) | ((uint8_t)d[o + 2] << 16) | ((uint32_t)(uint8_t)d[o + 3] << 24));
}

}  // namespace

TEST_CASE("CSimpleFont6::getLeftOffset N 0x100cdd40 / getRightOffset N 0x100cde10: the empty alpha columns") {
    auto b = alphaBmp(5, 3, {{2, 1}, {3, 0}});
    CHECK(objects::SimpleFont::getLeftOffset(b) == 2);
    CHECK(objects::SimpleFont::getRightOffset(b) == 1);
    auto e = alphaBmp(3, 2, {});
    CHECK(objects::SimpleFont::getLeftOffset(e) == 3);
    CHECK(objects::SimpleFont::getRightOffset(e) == 3);
    formats::Bitmap z;
    CHECK(objects::SimpleFont::getLeftOffset(z) == 0);
    CHECK(objects::SimpleFont::getRightOffset(z) == 0);
    // no alpha: the dll reads through +0xb0 null
    formats::Bitmap na;
    na.w = 2;
    na.h = 2;
    CHECK(abortsInStrictMode([&] { objects::SimpleFont::getLeftOffset(na); }));
}

TEST_CASE("CSimpleFont6::getKerning N 0x100ce2a0: columns of a from its right trim, rows up to the width, fb at its left trim") {
    // a: alpha only at (0, 0); b: at (0, 1). trims 0: cols 3, 2, 1 see p = [0, 2, 0, 0] and count;
    // col 0 sees [1, 2, 0, 0]: 1 then 2 ends with the count + 1
    auto a = alphaBmp(4, 4, {{0, 0}});
    auto b = alphaBmp(4, 4, {{0, 1}});
    std::vector<int8_t> l{0, 0}, r{0, 0};
    CHECK(objects::SimpleFont::getKerning(0, a, 1, b, l, r) == 4);
    // a 3 (both) ends at once with the count so far
    auto c = alphaBmp(4, 4, {{3, 1}});
    auto d = alphaBmp(4, 4, {{0, 1}});
    CHECK(objects::SimpleFont::getKerning(0, c, 1, d, l, r) == 0);
    // nothing anywhere: every column counts
    auto e = alphaBmp(4, 4, {});
    CHECK(objects::SimpleFont::getKerning(0, e, 1, e, l, r) == 4);
    // the trims shorten the walk: right 1, left 2 leaves col 2 only
    std::vector<int8_t> l2{2, 0}, r2{1, 0};
    CHECK(objects::SimpleFont::getKerning(0, e, 1, e, l2, r2) == 1);
    // the rows run to the width: a 4 x 2 frame is read past its alpha
    auto wide = alphaBmp(4, 2, {});
    CHECK(abortsInStrictMode([&] { objects::SimpleFont::getKerning(0, wide, 1, wide, l, r); }));
}

TEST_CASE("CSimpleFont6::create N 0x100ced00: the strip from the ann's frames, the .fnt written, +0x168 kept") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_font5_create";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    Env env(letterAnn());
    objects::SimpleFont f;
    f.create(&env.scene, "L.ANN", "OUT.FNT");
    REQUIRE(f.fnt);
    // no font loaded before: +0x168 is the ctor's 0, so no letter is found afterwards
    CHECK(f.fnt->count() == 0);
    CHECK(f.findLetter('A') == -1);
    CHECK(f.fnt->letters == "AB");
    CHECK(f.width() == 8);
    CHECK(f.fnt->h == 5);
    // A: left 1 (col 0 cleared), right 1; B: left 1, right 2
    CHECK(f.fnt->left == std::vector<int8_t>{1, 1});
    CHECK(f.fnt->right == std::vector<int8_t>{1, 2});
    // kerning -(k - 1): A A 0 -> 1; A B: col 2 sees A at row 1, B at rows 2, 3: 1 then 2 -> 1 -> 0;
    // B A and B B: a 3 at once -> 1
    CHECK(f.fnt->kerning == std::vector<int8_t>{1, 0, 1, 1});
    // the borders zeroed, the inside copied; B at x 4
    auto px = [&](int x, int y) { return f.bmp.px[(size_t)y * 8 + x]; };
    CHECK(px(0, 2) == 0);
    CHECK(px(3, 2) == 0);
    CHECK(px(1, 0) == 0);
    CHECK(px(1, 4) == 0);
    CHECK(px(1, 2) == 0x1234);
    CHECK(px(5, 2) == 0x5678);
    CHECK(f.bmp.alpha[(size_t)1 * 8 + 1] == 0xff);
    CHECK(f.bmp.alpha[0] == 0);
    auto out = platform::vfs().read(engine::resolveFile("OUT.FNT", env.scene.fileDir()));
    REQUIRE(out);
    const std::string& d = *out;
    REQUIRE(d.size() == 0x14 + 2 + 4 + 2 + 2 + 8 * 5 * 3);
    CHECK(d.substr(0, 4) == std::string("FNT\0", 4));
    CHECK(i32At(d, 4) == 8);
    CHECK(i32At(d, 8) == 5);
    CHECK(i32At(d, 12) == 16);
    CHECK(i32At(d, 16) == 2);
    CHECK(d.substr(0x14, 2) == "AB");
    // read back as CSimpleFont6::Load does
    auto back = formats::loadFnt(d);
    REQUIRE(back);
    CHECK(back->count() == 2);
    CHECK(back->kerning == f.fnt->kerning);
    CHECK(back->bmp.px == f.bmp.px);
    std::filesystem::remove_all(dir);
}

TEST_CASE("CSimpleFont6::create: a font of 3 letters keeps 3, past the 2 new ones the heap") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_font5_create3";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    Env env(letterAnn());
    auto old = std::make_shared<formats::FntFile>();
    old->letters = "xyz";
    old->kerning.assign(9, 0);
    old->left.assign(3, 0);
    old->right.assign(3, 0);
    objects::SimpleFont f(old);
    f.create(&env.scene, "L.ANN", "OUT.FNT");
    CHECK(f.fnt->count() == 3);
    CHECK(f.findLetter('A') == 0);
    CHECK(f.findLetter('B') == 1);
    // a record without a name: the dll reads its letter through null
    Env env2(letterAnn(false));
    CHECK(abortsInStrictMode([&] {
        objects::SimpleFont g;
        g.create(&env2.scene, "L.ANN", "OUT2.FNT");
    }));
    std::filesystem::remove_all(dir);
}

TEST_CASE("CFont5 N 0x100b3440..0x100b3960: the letters from event 0's names, the corners cleared, sizes, draws") {
    Env env(letterAnn());
    objects::Font5 f(&env.scene, std::string("L.ANN"));
    CHECK(f.fileName().empty());
    CHECK(f.letters() == "AB");
    REQUIRE(f.animo());
    // the four alpha corners cleared, the rest as loaded
    const formats::Bitmap* a = f.animo()->imageBitmap(0);
    REQUIRE(a);
    for (int k : {0, 3, 16, 19}) CHECK(a->alpha[(size_t)k] == 0);
    CHECK(a->alpha[5] == 0xff);
    CHECK(f.getAlphabetHeight() == 5);
    CHECK(f.getLetterSize('B') == std::pair<int, int>{4, 5});
    CHECK(f.getLetterSize('C') == std::pair<int, int>{0, 0});
    CHECK(f.getLetterSize('\0') == std::pair<int, int>{0, 0});
    CHECK(f.getLetterWidth('A') == 4);
    CHECK(f.getLetterHeight('A') == 5);
    // ' ' is 'A''s width without the spacing
    CHECK(f.getLengthInPixels("AB A", 1) == 5 + 5 + 4 + 5);
    CHECK(f.getLengthInPixels("CC", 2) == 4);
    gfx::Surface s;
    s.resize(16, 16);
    f.setDestiny(&s);
    CHECK(f.drawLetter(6, 7, 'B') == 4);
    // B's alpha at (1, 2), (1, 3): drawn at the position given
    CHECK(s.px[(size_t)(7 + 2) * 16 + 7] == 0x5678);
    CHECK(s.px[(size_t)(7 + 3) * 16 + 7] == 0x5678);
    CHECK(s.px[(size_t)(7 + 1) * 16 + 7] == 0);
    CHECK(f.drawLetter(0, 0, 'Q') == 0);
    // +0x38 never set: the dll's SetDestiny reads it uninitialised
    CHECK(abortsInStrictMode([&] {
        objects::Font5 g(&env.scene, std::string("L.ANN"));
        g.drawLetter(0, 0, 'A');
    }));
    // the element ctor takes FILENAME into +0x14
    script::CnvElement e;
    e.name = "F";
    e.props.push_back({"FILENAME", "L.ANN"});
    objects::Font5 h(&env.scene, &e);
    CHECK(h.fileName() == "L.ANN");
    CHECK(h.letters() == "AB");
    // the plain ctor: no animo until a load
    objects::Font5 p(&env.scene);
    CHECK(p.animo() == nullptr);
    CHECK(p.load("L.ANN"));
    CHECK(p.letters() == "AB");
}

TEST_CASE("CApplication::setDefaultFont N 0x10017d40 / getDefaultFont N 0x10017d50: +0x28, 0 from the ctor") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    CHECK(eng.getDefaultFont() == nullptr);
    objects::Font5 f(nullptr);
    eng.setDefaultFont(&f);
    CHECK(eng.getDefaultFont() == &f);
}

TEST_CASE("CSimpleFont6 copy ctor N 0x10026ff0 / operator= N 0x100270c0: one strip for both, the second delete stops strict") {
    auto f = std::make_shared<formats::FntFile>();
    f->letters = "a";
    f->bmp.w = 2;
    f->bmp.h = 1;
    f->bmp.px = {1, 2};
    {
        objects::SimpleFont a(f);
        a.family = "T";
        a.size = 9;
        objects::SimpleFont b(a);
        CHECK(b.fnt == a.fnt);
        CHECK(b.family == "T");
        CHECK(b.size == 9);
        // setColor of the copy fills the original's strip too (one +0x44), +0x194 is its own
        b.setColor(7);
        CHECK(a.bmp.px == std::vector<uint16_t>{7, 7});
        CHECK(b.color == 7);
        CHECK(a.color == 0);
        objects::SimpleFont c;
        c = a;
        c.setColor(5);
        CHECK(a.bmp.px == std::vector<uint16_t>{5, 5});
        CHECK(b.bmp.px == std::vector<uint16_t>{5, 5});
        // the scope's end deletes the strip three times: a stop only in the strict build
    }
    // both destructors flush the same strip
    CHECK(abortsInStrictMode([&] {
        objects::SimpleFont a(f);
        { objects::SimpleFont b(a); }
    }));
    // no copy: one delete
    CHECK_FALSE(abortsInStrictMode([&] { objects::SimpleFont a(f); }));
}

TEST_CASE("CFontCollection copy ctor N 0x10027220 / operator= N 0x10027280: the font list shared, deleted twice") {
    objects::FontCollection a;
    a.addFont(std::make_unique<objects::SimpleFont>());
    objects::FontCollection b(a);
    CHECK(b.base == a.base);
    b.addFont(std::make_unique<objects::SimpleFont>());
    // one +0x198 vector
    CHECK(a.fonts.size() == 2);
    // the second ~CFontCollection deletes the fonts again
    CHECK(abortsInStrictMode([&] {
        objects::FontCollection x;
        x.addFont(std::make_unique<objects::SimpleFont>());
        { objects::FontCollection y(x); }
    }));
    objects::FontCollection c;
    c = a;
    CHECK(c.fonts.size() == 2);
    CHECK(c.base == a.base);
}

TEST_CASE("CTextFormatCode copy N 0x100c3e80 / operator= N 0x100c3f00: the strings deep, the font pointer shared") {
    objects::SimpleFont f;
    objects::TextCode a;
    a.mode = 1;
    a.text = "x";
    a.font = &f;
    a.width = 3;
    a.name = "n";
    a.color = 4;
    objects::TextCode b(a);
    a.text = "y";
    CHECK(b.text == "x");
    CHECK(b.font == &f);
    CHECK(b.width == 3);
    CHECK(b.name == "n");
    CHECK(b.color == 4);
    objects::TextCode c;
    c = b;
    CHECK(c.mode == 1);
    CHECK(c.font == &f);
}
