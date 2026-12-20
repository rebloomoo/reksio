// port wave 1: dll engine functions no script of RiKN or RiKwA reaches, ported 1:1
#include <doctest.h>

#include "engine/game.h"
#include "engine/xversion.h"
#include "formats/ann.h"
#include "formats/compression.h"
#include "formats/image.h"
#include "gfx/xrect.h"
#include "objects/behaviour.h"
#include "script/cnv.h"
#include "script/xstring.h"

#include <csignal>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace bloomoo;
using namespace bloomoo::formats;

namespace {
#ifndef _WIN32
bool abortsStrict(const std::function<void()>& fn) {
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
#endif

struct Guarded {
    bool was = objects::strictMode();
    Guarded() { objects::strictMode() = false; }
    ~Guarded() { objects::strictMode() = was; }
};

void p16(std::string& s, int v) {
    s += (char)(v & 0xff);
    s += (char)((v >> 8) & 0xff);
}
void p32(std::string& s, uint32_t v) {
    p16(s, (int)(v & 0xffff));
    p16(s, (int)(v >> 16));
}
// the old layout's 0xc byte header
std::string oldHeader(const char* magic, int images, int bppFlag) {
    std::string s(magic, 3);
    s += 'X';  // the 4th byte, zeroed by the loader
    p16(s, images);
    p16(s, bppFlag);
    s.resize(0xc, '\0');
    return s;
}
// a PIK (type 1) frame header: u32 size, u32 alpha, i16 w, x, h, y, ?, bpp flag
std::string pikFrame(int w, int x, int h, int y, uint32_t size, uint32_t alpha) {
    std::string s;
    p32(s, size);
    p32(s, alpha);
    p16(s, w);
    p16(s, x);
    p16(s, h);
    p16(s, y);
    p16(s, 0);
    p16(s, 4);
    return s;
}
}

TEST_CASE("CAnimo::Load(CFile*) 0x100abe30: PIK, the old layout with EXT and no SEQ / POS") {
    Guarded g;
    std::string f = oldHeader("PIK", 2, 4);
    f += "EXT";
    p32(f, 0x1234);  // read and dropped
    p32(f, 7);
    f += std::string("abcdef\0", 7);
    p32(f, 2);
    f += "XY";  // no nul: the stack buffer still holds the author's tail
    f += pikFrame(2, 5, 2, 6, 8, 0);
    f += pikFrame(1, -1, 1, -2, 2, 0);
    f += std::string("\x01\x00\x02\x00\x03\x00\x04\x00", 8);
    f += std::string("\x05\x00", 2);
    auto a = loadAnn(f);
    REQUIRE(a.has_value());
    CHECK(a->layout == AnnLayout::Old);
    CHECK(a->author == "abcdef");
    CHECK(a->description == "XYcdef");
    CHECK(a->bpp == 16);
    REQUIRE(a->images.size() == 2);
    CHECK(a->images[0].w == 2);
    CHECK(a->images[0].h == 2);
    CHECK(a->images[0].x == 5);
    CHECK(a->images[0].y == 6);
    CHECK(a->images[1].x == -1);
    CHECK(a->images[1].y == -2);
    CHECK(a->images[0].packed.compression == 0);
    CHECK(a->images[0].packed.convertFirst);
    CHECK(a->images[0].packed.convert);
    CHECK(a->animoCompression == 0);
    CHECK(a->usesPriorCompression);
    auto b = decodeAnnImage(*a, 0);
    REQUIRE(b.px.size() == 4);
    CHECK(b.px[0] == 1);
    CHECK(b.px[3] == 4);
    // three "standard" events over the two images, the third reversed; +0x1e0 null (no POS)
    REQUIRE(a->events.size() == 3);
    CHECK(a->events[0].name == "standard");
    CHECK(a->events[0].imageIndex == std::vector<int>{0, 1});
    CHECK(a->events[2].imageIndex == std::vector<int>{1, 0});
    CHECK(a->events[0].raw[0x2e] == 0xf);
    CHECK(a->events[0].opacity() == 0xff);
    CHECK(a->events[1].frames.empty());
    CHECK(!a->events[1].refGarbage(0));
    // PIK keeps the animo's +0xc4: an animo loaded with compression 2 takes its frames as lzo
    // and skips the conversion
    auto c = loadAnn(f, 2);
    REQUIRE(c.has_value());
    CHECK(c->animoCompression == 2);
    CHECK(c->images[0].packed.compression == 2);
    CHECK(!c->images[0].packed.convert);
}

TEST_CASE("CAnimo::Load(CFile*) 0x100abe30: PI2 with SEQ and POS, ReadChunk's tables") {
    Guarded g;
    std::string f = oldHeader("PI2", 1, 2);
    // no EXT: the tag is read and seeked back
    f += "SEQ";
    p32(f, 0);  // count 0
    f += "POS";
    // PI2's frame: the 0x20 byte header, count 4: [0] the size, [3] the alpha size
    p16(f, 2);
    p16(f, 3);
    p16(f, 2);
    p16(f, 4);
    p16(f, 0);
    p16(f, 2);  // flag 2: 15 bits
    p32(f, 4);
    p32(f, 8);
    p32(f, 0);
    p32(f, 0);
    p32(f, 4);
    f += std::string(8, '\x11');
    f += std::string(4, '\x22');
    auto a = loadAnn(f);
    REQUIRE(a.has_value());
    CHECK(a->magic == "PI2");
    CHECK(a->animoCompression == 1);
    CHECK(!a->usesPriorCompression);
    REQUIRE(a->images.size() == 1);
    CHECK(a->images[0].packed.compression == 1);
    CHECK(a->images[0].packed.bpp == 15);
    CHECK(!a->images[0].packed.convert);
    CHECK(a->images[0].packed.data.size() == 8);
    CHECK(a->images[0].packed.alpha.size() == 4);
    // SEQ made +0x21c 1, POS's +0x1e0 has one entry holding a 0 ref array: event 0's refs are
    // past that array, events 1 and 2 past the table
    CHECK(a->events[0].refGarbage(0));
    CHECK(a->events[1].refsPastBlock);
    CHECK(a->events[2].refGarbage(0));
#ifndef _WIN32
    CHECK(abortsStrict([&] {
        std::string s = oldHeader("PIK", 0, 4);
        s += "SEQ";
        p32(s, 1);
        p32(s, 0);
        p32(s, 0);
        loadAnn(s);
    }));
#endif
}

TEST_CASE("CAnimo::ReadChunk 0x100ab9c0 POS: one ref array of the SEQ count, at index 0") {
    Guarded g;
    std::string f = oldHeader("PIK", 3, 4);
    f += "SEQ";
    p32(f, 2);
    f += std::string(8, '\0');  // count * 4 bytes, read past the count * 2 block (guarded)
    f += "POS";
    for (int i = 0; i < 2; i++) {
        std::string r;
        p16(r, 10 + i);
        p16(r, 0x7777);
        p16(r, -3 - i);
        p16(r, 0x7777);
        r += (char)(0x40 + i);
        r.resize(0x21, '\x55');
        f += r;
    }
    for (int i = 0; i < 3; i++) f += pikFrame(1, 0, 1, 0, 2, 0);
    f += std::string(6, '\0');
    auto a = loadAnn(f);
    REQUIRE(a.has_value());
    REQUIRE(a->events[0].frames.size() == 2);
    CHECK(a->events[0].frames[1].dx == 11);
    CHECK(a->events[0].frames[1].dy == -4);
    CHECK(a->events[0].frames[1].opacity == 0x41);
    CHECK(a->events[0].frames[0].unk0c == 0);
    CHECK(!a->events[0].refGarbage(1));
    CHECK(a->events[0].refGarbage(2));
}

TEST_CASE("CFrame::Load 0x100a73b0: PI3 frames read no header and no pixels") {
    Guarded g;
    std::string f = oldHeader("PI3", 2, 4);
    f += "EXT";
    p32(f, 0);
    p32(f, 0);
    p32(f, 0);
    f += "SEQ";
    p32(f, 0);
    f += "POS";
    auto a = loadAnn(f);
    REQUIRE(a.has_value());
    CHECK(a->images.size() == 2);
    CHECK(a->images[1].packed.compression == 2);
    CHECK(a->images[1].packed.data.empty());
    CHECK(a->images[1].w == 0);
    // any other magic is type 0: nothing read either, +0xc4 the one before
    std::string o = oldHeader("ZZZ", 1, 4);
    auto b = loadAnn(o, 4);
    REQUIRE(b.has_value());
    CHECK(b->images[0].packed.compression == 4);
#ifndef _WIN32
    CHECK(abortsStrict([] { loadAnn(oldHeader("PIK", -1, 4) + "xxxxxxxxx"); }));
    // a tag read at the end compares what the stack held
    CHECK(abortsStrict([] { loadAnn(oldHeader("PIK", 0, 4)); }));
    CHECK(!abortsStrict([] { loadAnn(oldHeader("PIK", 0, 4) + "xxxxxxxxx"); }));
    CHECK(abortsStrict([] {
        std::string s = oldHeader("PIK", 0, 4);
        s += "EXT";
        p32(s, 0);
        p32(s, 0x101);
        s += std::string(0x101, 'a');
        loadAnn(s);
    }));
#endif
}

TEST_CASE("CAnimo::LoadNew 0x100ac4f0: PAK") {
    Guarded g;
    std::string h("PAK\x07", 4);
    p16(h, 1);
    h += "me";
    h += '\0';
    h.resize(0x86, '\0');
    h += "about";
    h.resize(0x186, '\0');
    p16(h, 0);  // bpp 0 is 15
    p16(h, 1);  // one event
    h.resize(0x197, '\0');
    std::string ev("go\0", 3);
    ev.resize(0x20, '\0');
    p16(ev, 1);
    p16(ev, 5);
    p16(ev, 0);
    p16(ev, 7);
    ev.resize(0x28, '\0');
    std::string f = h + ev;
    p16(f, 0);  // the index array
    p16(f, 3);
    p16(f, -2);
    f += std::string(6, '\x66');
    // the NV+ frame header: w h x y comp size count
    p16(f, 2);
    p16(f, 2);
    p16(f, 1);
    p16(f, 1);
    p16(f, 0);
    p32(f, 8);
    p16(f, 0);
    f.resize(f.size() + 0x10, '\0');
    // 15 bit pixels: 0x7fff white
    for (int i = 0; i < 4; i++) p16(f, 0x7fff);
    auto a = loadAnn(f);
    REQUIRE(a.has_value());
    CHECK(a->layout == AnnLayout::Pak);
    CHECK(a->author == "me");
    CHECK(a->description == "about");
    CHECK(a->bpp == 15);
    REQUIRE(a->events.size() == 1);
    CHECK(a->events[0].name == "go");
    CHECK(a->events[0].loopStart() == 5);
    CHECK(a->events[0].loopEnd() == 5);
    CHECK(a->events[0].loopCount() == 7);
    CHECK(a->events[0].opacity() == 0xff);
    REQUIRE(a->events[0].frames.size() == 1);
    CHECK(a->events[0].frames[0].dx == 3);
    CHECK(a->events[0].frames[0].dy == -2);
    CHECK(a->events[0].frames[0].unk0c == 0xffffffffu);
    REQUIRE(a->images.size() == 1);
    // CAnimo::Convert: 15 to 16 bits on the loaded data
    auto b = decodeAnnImage(*a, 0);
    REQUIRE(b.px.size() == 4);
    CHECK(b.px[0] == 0xff9f);  // formats::convert15to16, the dll's
    // no events: three "standard" ones with an unwritten +0x1e0
    std::string h2 = h;
    h2[0x188] = 0;
    auto c = loadAnn(h2.substr(0, 0x197) + f.substr(0x197 + 0x28 + 2 + 10));
    REQUIRE(c.has_value());
    REQUIRE(c->events.size() == 3);
    CHECK(c->events[0].imageIndex == std::vector<int>{0});
    CHECK(c->events[0].refsPastBlock);
}

TEST_CASE("CRLECompression::__compress 0x100f48e0 / __compresschar 0x100f4b10") {
    Guarded g;
    std::vector<uint8_t> in;
    auto u = [&](int v) {
        in.push_back((uint8_t)v);
        in.push_back((uint8_t)(v >> 8));
    };
    for (int i = 0; i < 4; i++) u(0x1234);
    u(0x0505);
    auto o = rleCompress16(in, (int)in.size());
    CHECK(o == std::vector<uint8_t>{0x84, 0x34, 0x12, 0x01, 0x05, 0x05});
    CHECK(rleDecompress16(o.data(), o.size(), in.size()) == in);
    // a full literal starts a run at a unit unlike the next: four of the first one go out
    in.clear();
    for (int i = 1; i <= 127; i++) u(i);
    u(200);
    u(201);
    u(200);
    u(200);
    o = rleCompress16(in, (int)in.size());
    auto back = rleDecompress16(o.data(), o.size(), in.size());
    CHECK(back[127 * 2] == 200);
    CHECK(back[128 * 2] == 200);  // 201 in the input
    // the bytes
    std::vector<uint8_t> c{7, 7, 7, 7, 7, 1, 2};
    auto oc = rleCompress8(c, (int)c.size());
    CHECK(oc == std::vector<uint8_t>{0x85, 7, 2, 1, 2});
    CHECK(rleDecompress8(oc.data(), oc.size(), c.size()) == c);
}

TEST_CASE("CAnimo::Save 0x100a85d0, Save3 0x100aa9b0, CFrame::SaveHeaderNew 0x100a79d0, Save 0x100a7c90") {
    Guarded g;
    CHECK(animoSaveOld(3, 16, 1) == std::string("PI2\0\x03\x00\x04\x00\0\0\0\0", 12));
    CHECK(animoSaveOld(1, 15, 0).substr(0, 4) == std::string("PIK\0", 4));
    CHECK(animoSaveOld(1, 24, 5).substr(0, 8) == std::string("PI3\0\x01\x00\x08\x00", 8));
    AnnSaveAnimo a;
    a.bpp = 16;
    a.fps = 12;
    a.flags = 0x300;
    a.transparency = 0x5;
    a.opacity = 0x80;
    a.author = "au";
    a.description = "de";
    AnnEvent e;
    e.raw.assign(0x43, 0);
    std::memcpy(e.raw.data(), "walk", 5);
    e.raw[0x20] = 1;
    e.imageIndex = {0};
    AnnFrameRef r;
    r.namePtr = 1;
    r.name = "f0";
    r.dx = 4;
    r.dy = -1;
    e.frames = {r};
    a.events = {e};
    AnnSaveFrame fr;
    fr.w = 2;
    fr.h = 2;
    fr.x = 7;
    fr.y = 8;
    fr.data = {1, 0, 1, 0, 1, 0, 1, 0};
    a.frames = {fr};
    std::string s = animoSave3(a, 0);
    auto l = loadAnn(s);
    REQUIRE(l.has_value());
    CHECK(l->magic == "NVP");
    CHECK(l->fps == 12);
    CHECK(l->headerFlags == 0x305);
    CHECK(l->opacity == 0x80);
    CHECK(l->author == "au");
    REQUIRE(l->events.size() == 1);
    CHECK(l->events[0].name == "walk");
    REQUIRE(l->events[0].frames.size() == 1);
    CHECK(l->events[0].frames[0].name == "f0");
    CHECK(l->events[0].frames[0].dx == 4);
    REQUIRE(l->images.size() == 1);
    CHECK(l->images[0].x == 7);
    CHECK(l->images[0].packed.data.size() == 8);
    // compression 4: the RLE of the pixels, the header's compression and size
    AnnSaveAnimo b = a;
    std::string s4 = animoSave3(b, 4);
    CHECK(b.frames[0].compression == 4);
    CHECK(b.frames[0].data == std::vector<uint8_t>{0x84, 1, 0});
    auto l4 = loadAnn(s4);
    REQUIRE(l4.has_value());
    CHECK(l4->images[0].packed.compression == 4);
    CHECK(decodeAnnImage(*l4, 0).px == std::vector<uint16_t>{1, 1, 1, 1});
    // an alpha with no dwords: SaveHeaderNew makes +0x90 4 and +0xa0 h * w
    AnnSaveFrame al = fr;
    al.hasAlpha = true;
    al.alpha = {9, 9, 9, 9};
    std::string hd = frameSaveHeaderNew(al, 0);
    CHECK(hd.size() == 0x34);
    CHECK(al.count90 == 4);
    CHECK(al.alphaSize() == 4);
    CHECK((uint8_t)hd[0xe] == 4);
    CHECK((uint8_t)hd[0x1c] == 4);
    // CFrame::Save: only compression 1 with an alpha size writes, the pixels by +0xb8
    al.sizeB8 = 8;
    CHECK(frameSave(al, 1).size() == 12);
    CHECK(frameSave(al, 0).empty());
    CHECK(realBpp(0x100) == 2);
    CHECK(flagBpp(15) == 2);
}

TEST_CASE("Difference 8B: CXRect's operators and setters ignore their argument, CXString += double appends nothing") {
    gfx::Rect r{1, 2, 3, 4};
    gfx::Rect o{10, 20, 30, 40};
    auto same = [&](const gfx::Rect& x) { return x.x0 == 1 && x.y0 == 2 && x.x1 == 3 && x.y1 == 4; };
    CHECK(same(gfx::xrect::plus(r, gfx::xrect::Size{5, 5})));
    CHECK(same(gfx::xrect::plus(r, o)));
    CHECK(same(gfx::xrect::minus(r, o)));
    CHECK(same(gfx::xrect::intersect(r, o)));
    CHECK(same(gfx::xrect::unite(r, o)));
    gfx::xrect::set(r, 7, 7, 9, 9);
    gfx::xrect::set(r, gfx::xrect::Point{5, 5}, gfx::xrect::Size{1, 1});
    gfx::xrect::plusAssign(r, o);
    gfx::xrect::uniteAssign(r, o);
    CHECK(same(r));
    script::XStr s = script::xOf("ab");
    CHECK(&script::xAppendDouble(s, 1.5) == &s);
    CHECK(s.text == "ab");
}

TEST_CASE("Difference 8D: operator!=(char*, CXString&) 0x100fd710 answers true for equal texts") {
    CHECK(script::xNotEqual("abc", script::xOf("abc")));
    CHECK(!script::xNotEqual("abc", script::xOf("abd")));
}

TEST_CASE("Difference 8C: CXVersion::toString 0x10103610 prints the CXString's vtable bytes, length and capacity") {
    Guarded g;
    std::string was = engine::game().key;
    engine::XVersion v{2, 1, 2, 3};
    REQUIRE(engine::setGame("rikn"));
    CHECK(v.toString() == "\xde\x2c.7.32.0");
    v.type = 1;
    CHECK(v.toString() == "\xde\x2c.1.32.0");
    v.type = 9;
    CHECK(v.toString() == "\xde\x2c.0.32.0");
    REQUIRE(engine::setGame("rikwa"));
    v.type = 3;
    CHECK(v.toString() == "\x06\x2d.11.32.0");
    engine::setGame(was);
#ifndef _WIN32
    CHECK(abortsStrict([&] { v.toString(); }));
#endif
}

TEST_CASE("CMElement's dead property methods: setProperty, removeProperty, hasProperty, getPropertySizeValue") {
    Guarded g;
    auto f = script::parseCnvLines({"OBJECT=E", "E:TYPE=IMAGE", "E:SIZE=3,4", "E:SIZE=9,9", "E:lower=1"});
    script::CnvElement* e = f.find("E");
    REQUIRE(e);
    // the first of the name
    CHECK(e->getSize("SIZE") == std::pair<int, int>{3, 4});
    CHECK(e->getSize("NONE") == std::pair<int, int>{0, 0});
    e->setProperty("SIZE", "5,6");
    CHECK(e->getSize("SIZE") == std::pair<int, int>{5, 6});
    e->setProperty("NONE", "1");
    CHECK(!e->isPropertyAvailable("NONE"));
    e->removeProperty("SIZE");
    CHECK(e->getSize("SIZE") == std::pair<int, int>{9, 9});
    e->removeProperty("NONE");
    // hasProperty upper cases the name it is given, not the stored ones
    CHECK(e->hasProperty("type"));
    CHECK(!e->hasProperty("lower"));
    CHECK(e->isPropertyAvailable("lower"));
    e->setName("F");
    CHECK(e->name == "F");
#ifndef _WIN32
    CHECK(abortsStrict([&] { e->setProperty("SIZE", "7"); e->getSize("SIZE"); }));
#endif
}
