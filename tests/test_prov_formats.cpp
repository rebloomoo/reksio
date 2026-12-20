// file formats: cases taken from the decompiled branches
#include <doctest.h>

#include "formats/ann.h"
#include "formats/compression.h"
#include "formats/font.h"
#include "formats/image.h"
#include "formats/textcoder.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace bloomoo::formats;

namespace {

struct Buf {
    std::string s;
    Buf& u8(int v) { s += (char)v; return *this; }
    Buf& u16(int v) { u8(v & 0xff); return u8((v >> 8) & 0xff); }
    Buf& u32(uint32_t v) { u16(v & 0xffff); return u16(v >> 16); }
    Buf& str(const std::string& t) { s += t; return *this; }
    Buf& zeros(size_t n) { s.append(n, '\0'); return *this; }
};

// PIK header: magic, w, h, bpp, +0x10, +0x14, comp, alpha size, x, y
std::string pik(int w, int h, int bpp, uint32_t f10, int comp, const std::string& px, const std::string& alpha,
                const char* magic = "PIK") {
    Buf b;
    b.str(std::string(magic, 4));
    b.u32(w).u32(h).u32(bpp).u32(f10).u32(0).u32(comp).u32((uint32_t)alpha.size()).u32(7).u32(9);
    return b.s + px + alpha;
}

// one event, one frame, one image ann
std::string ann(const char* magic, bool nvPlus) {
    Buf b;
    b.str(std::string(magic, 4)).u16(1).u16(16).u16(1);
    b.zeros(0x17 - 10).u32(12).u32(0x00123456).u8(0x80).u16(0x55);
    b.zeros(0x2c - b.s.size());
    b.u32(3).str(std::string("ab\0", 3)).u32(2).str("cd");
    // event
    Buf ev;
    ev.str("ev").zeros(0x20 - 2).u16(1);
    ev.zeros(0x43 - ev.s.size());
    b.str(ev.s).u16(0);
    // frame record: name and sound present
    Buf fr;
    fr.u32(1).u32(0).u16(5).u16(6).u32(0xffffffff).u32(1).u32(0).u8(0xff).u8(0).u32(0);
    b.str(fr.s).u32(3).str(std::string("IN\0", 3)).u32(4).str("s.wv");
    // image header
    Buf ih;
    ih.u16(2).u16(1).u16(3).u16(4).u16(0).u32(4).u16(4).u32(0).u32(0).u32(0).u32(2);
    ih.zeros((nvPlus ? 0x20 : 0x34) - ih.s.size());
    b.str(ih.s);
    b.u16(0x1234).u16(0x5678).u8(0x10).u8(0x20);
    return b.s;
}

// FNT header: magic, w, h, bpp, n, letters, kerning, left, right, pixels, alpha
std::string fnt(const char* magic) {
    Buf b;
    b.str(std::string(magic, 4)).u32(4).u32(1).u32(16).u32(2).str("la");
    b.zeros(4);              // kerning
    b.u8(0).u8(0);           // left trims (+0x15c)
    b.u8(1).u8(0);           // right trims (+0x160)
    b.zeros(4 * 1 * 2).zeros(4);
    return b.s;
}

}

// ---- CTextFileReader / CTextCoder ----

TEST_CASE("CTextFileReader::getLine past the end gives an empty line") {
    // 0x100021b2: pos >= size - 1 skips the scan, strncpy of 0 bytes, pos still moves on
    TextFileReader r("A\n");
    CHECK(r.getLine() == "A");
    CHECK(r.eof());
    CHECK(r.getLine() == "");
    CHECK(r.getLine() == "");
    TextFileReader e("");
    CHECK(e.eof());
    CHECK(e.getLine() == "");
}

TEST_CASE("CTextFileReader::getLine never scans the last byte") {
    TextFileReader r("ab\r\nzz");
    CHECK(r.getLine() == "ab");
    CHECK(r.getLine() == "z");
    CHECK(r.eof());
}

TEST_CASE("CTextCoder::getLine returns the physical line when no <E> is left") {
    // 0x10003918: the same local holds the line read from the file, "<E>" not found sets
    // done and hands that line back undecoded ('C' - getOffset(0) = 'B')
    std::string data = "{<C:1>}\r\nC<E>\r\nzz";
    TextCoder tc(data);
    REQUIRE(tc.isCoded());
    CHECK(tc.cycle() == 1);
    CHECK(tc.getLine() == "B");
    CHECK(!tc.eof());
    CHECK(tc.getLine() == "z");
    CHECK(tc.eof());
    auto lines = readTextLines(data);
    REQUIRE(lines.size() == 2);
    CHECK(lines[1] == "z");
}

TEST_CASE("CTextCoder::getLine with done set still reads on a cycle boundary") {
    std::string data = "{<C:1>}\r\nC<E>\r\nxy\r\nqq\r\n";
    TextCoder tc(data);
    CHECK(tc.getLine() == "B");
    CHECK(tc.getLine() == "xy");  // no <E>: done, raw line
    CHECK(tc.eof());
    CHECK(tc.getLine() == "qq");  // done, linesRead 1 % 1 == 0 reads again
}

TEST_CASE("CTextCoder::init cycle is atoi between ':' and '>'") {
    TextCoder a("{<C:12>}\r\n");
    CHECK(a.cycle() == 12);
    TextCoder d("{<D:3>}\r\n");
    CHECK(d.isCoded());
    CHECK(d.cycle() == 3);
    TextCoder n("{<c:3>}\r\nX\r\n");
    CHECK(!n.isCoded());
    CHECK(n.getLine() == "{<c:3>}");
}

TEST_CASE("CTextCoder key cycles across lines and wraps at cycle - 1") {
    // offsets 1 -1 2 for keys 0 1 2, cycle 3 wraps the key after each third char
    std::vector<std::string> lines = {"AAAA", "AA"};
    auto enc = encodeText(lines, 3);
    auto dec = readTextLines(enc);
    REQUIRE(dec.size() >= 2);
    CHECK(dec[0] == "AAAA");
    CHECK(dec[1] == "AA");
    CHECK(enc.substr(9, 4) == "B@CB");
}

// ---- CSimpleFont6 ----

TEST_CASE("CSimpleFont6::Load does not check the magic") {
    auto f = loadFnt(fnt("XXX"));
    REQUIRE(f.has_value());
    CHECK(f->count() == 2);
    CHECK(f->letters == "la");
}

TEST_CASE("CSimpleFont6::getLetterWidth measures a space as 'l'") {
    // 0x100046b5: ' ' -> getLetterWidth(0, 'l') through the vtable, not a caller value
    auto f = loadFnt(fnt("FNT"));
    REQUIRE(f.has_value());
    CHECK(f->cellWidth() == 2);
    CHECK(f->letterWidth(0, 'l') == 1);   // 2 - right 1 - left 0
    CHECK(f->letterWidth(0, ' ') == 1);
    CHECK(f->letterWidth(0, ' ', 5) == 1);
    CHECK(f->letterWidth(0, 'a') == 2);
    CHECK(f->letterWidth(0, '~') == 1);
    CHECK(f->letterWidth(0, 'q') == 0);
    CHECK(f->letterWidth(0, 0) == 0);
    CHECK(f->realLetterWidth(' ') == 1);
    CHECK(f->realLetterWidth('a') == 2);
    CHECK(f->realLetterWidth('~') == 1);
    CHECK(f->realLetterWidth(0) == 0);
}

// ---- CImage::Load ----

TEST_CASE("CImage::Load takes the pixel size from the file length") {
    // 0x10006122: size = length - alpha - 0x28, the +0x10 field is only for jpeg
    std::string px = Buf().u16(0x1111).u16(0x2222).u16(0x3333).u16(0x4444).s;
    auto img = loadImg(pik(2, 2, 16, 0, 0, px, ""));
    REQUIRE(img.has_value());
    CHECK(img->packed.compression == 0);
    CHECK(img->bmp.px == std::vector<uint16_t>{0x1111, 0x2222, 0x3333, 0x4444});
    CHECK(img->x == 7);
    CHECK(img->y == 9);
}

TEST_CASE("CImage::Load compares 4 magic bytes") {
    std::string px = Buf().u16(1).u16(2).s;
    CHECK(!loadImg(pik(1, 2, 16, 4, 0, px, "", "PIKX")).has_value());
    CHECK(!loadImg(pik(1, 2, 16, 4, 0, px, "", "NVI")).has_value());
    CHECK(loadImg(pik(1, 2, 16, 4, 0, px, "")).has_value());
}

TEST_CASE("CImage::Load raw size mismatch with comp 0 means lzo") {
    // 3 bytes for a 1x1 16 bit image: not __get_data_size, compression becomes 2
    auto img = loadImg(pik(1, 1, 16, 3, 0, "abc", ""));
    REQUIRE(img.has_value());
    CHECK(img->packed.compression == CompLzo);
}

TEST_CASE("CImage::Load maps bpp codes 2 4 8") {
    std::string px = Buf().u16(0x7fff).u16(0).s;
    CHECK(loadImg(pik(1, 2, 2, 0, 0, px, ""))->packed.bpp == 15);
    CHECK(loadImg(pik(1, 2, 4, 0, 0, px, ""))->packed.bpp == 16);
    CHECK(dataSize(3, 2, 24) == 18);
    CHECK(dataSize(3, 2, 32) == 24);
    CHECK(dataSize(3, 2, 8) == 6);
    CHECK(dataSize(3, 2, 20) == 6);
}

// ---- Convert / _convert15to16 ----

TEST_CASE("Convert leaves 15 bit images of 3 pixels or less alone") {
    // 0x10005bf0: the 15 -> 16 path needs w*h > 3
    std::string px = Buf().u16(0x7fff).u16(0x7fff).s;
    auto img = loadImg(pik(1, 2, 15, 0, 0, px, ""));
    REQUIRE(img.has_value());
    CHECK(img->bmp.px == std::vector<uint16_t>{0x7fff, 0x7fff});
    std::string px4 = Buf().u16(0x7fff).u16(0x7fff).u16(0x7fff).u16(0x7fff).s;
    auto big = loadImg(pik(2, 2, 15, 0, 0, px4, ""));
    REQUIRE(big.has_value());
    CHECK(big->bmp.px[0] == 0xff9f);
}

TEST_CASE("_convert15to16 carries bit 15 of the low pixel into the high one") {
    std::vector<uint16_t> px = {0x8000, 0x0000, 0x0001};
    convert15to16(px);
    CHECK(px[0] == 0x0000);
    CHECK(px[1] == 0x0001);
    CHECK(px[2] == 0x0001);  // odd last pixel untouched
}

TEST_CASE("Convert runs on the rle stream, which stays packed") {
    // 15 bit, comp 4: Convert(16) sees the rle stream; no DeCompressRLE2 on a CImage's load
    // (Image family), so the bitmap holds the converted stream and
    // the alpha its packed bytes. stream: literal record of 4 pixels
    std::vector<uint8_t> s = {0x04, 0x00, 0x7c, 0x1f, 0x00, 0xe0, 0x03, 0x00, 0x00};
    std::string alpha = "\x84\xff";
    auto img = loadImg(pik(2, 2, 15, 0, CompRle, std::string(s.begin(), s.end()), alpha));
    REQUIRE(img.has_value());
    std::vector<uint8_t> c = s;
    for (int i = 0; i < 2; i++) {
        uint32_t v;
        std::memcpy(&v, c.data() + 4 * i, 4);
        v = (v & 0x1f001fu) | ((v & 0xffc0ffc0u) << 1);
        std::memcpy(c.data() + 4 * i, &v, 4);
    }
    std::vector<uint16_t> wpx(4);
    for (int i = 0; i < 4; i++) wpx[i] = (uint16_t)(c[2 * i] | (c[2 * i + 1] << 8));
    CHECK(img->bmp.px == wpx);
    CHECK(img->compression == CompRle);
    CHECK(img->bmp.alpha == std::vector<uint8_t>{0x84, 0xff, 0, 0});
}

// ---- CRLECompression ----

TEST_CASE("rle stops once it wrote outBytes or more") {
    // 0x10004f07: run of 3 pixels with room for 2, the loop ends after the record
    std::vector<uint8_t> in = {0x83, 0x34, 0x12, 0x01, 0x99, 0x99};
    auto o = rleDecompress16(in.data(), in.size(), 4);
    CHECK(o == std::vector<uint8_t>{0x34, 0x12, 0x34, 0x12});
    // zero count records make no progress but go on
    std::vector<uint8_t> z = {0x00, 0x80, 0x55, 0x55, 0x81, 0x01, 0x02};
    CHECK(rleDecompress16(z.data(), z.size(), 2) == std::vector<uint8_t>{0x01, 0x02});
    std::vector<uint8_t> a = {0x00, 0x82, 7, 0x01, 8};
    CHECK(rleDecompress8(a.data(), a.size(), 3) == std::vector<uint8_t>{7, 7, 8});
}

// ---- lzo (FUN_1012eb40) ----

TEST_CASE("lzo m3 overlapping copy and m4 end") {
    // literal 'a', then m3 (t = 0x20 | len-2) of 5 bytes from 1 back, then end
    std::vector<uint8_t> in = {0x11 + 1, 'a', 0x20 | 3, 0x00, 0x00, 0x11, 0, 0};
    std::vector<uint8_t> out;
    size_t used = 0;
    REQUIRE(lzo1xDecompress(in.data(), in.size(), out, &used));
    CHECK(std::string(out.begin(), out.end()) == "aaaaaa");
    CHECK(used == in.size());
}

TEST_CASE("lzo trailing literals after a match come from the low bits of ip[-2]") {
    // "abcd", m2 len 3 dist 4 whose distance byte... t & 3 of the m2 byte = 1 trailing literal
    std::vector<uint8_t> in = {0x11 + 4, 'a', 'b', 'c', 'd', 0x4d, 0x00, 'x', 0x11, 0, 0};
    std::vector<uint8_t> out;
    REQUIRE(lzo1xDecompress(in.data(), in.size(), out));
    CHECK(std::string(out.begin(), out.end()) == "abcdabcx");
}

TEST_CASE("lzo refuses a back reference before the output start") {
    std::vector<uint8_t> in = {0x11 + 1, 'a', 0x4c, 0x05, 0x11, 0, 0};
    std::vector<uint8_t> out;
    CHECK(!lzo1xDecompress(in.data(), in.size(), out));
}

// ---- CAnimo::Load / Load3 / CFrame headers ----

TEST_CASE("CAnimo::Load sends only NVI NV+ NVP to Load3") {
    CHECK(loadAnn(ann("NVP", false))->layout == AnnLayout::Nvp);
    CHECK(loadAnn(ann("NVI", false))->layout == AnnLayout::Nvp);
    // any other magic is the old layout (portwave1), PAK LoadNew's
    auto x = loadAnn(ann("NVX", false));
    CHECK((!x || x->layout == AnnLayout::Old));
    auto p = loadAnn(ann("PAK", false));
    CHECK((!p || p->layout == AnnLayout::Pak));
}

TEST_CASE("Load3 NVP layout") {
    auto d = ann("NVP", false);
    auto a = loadAnn(d);
    REQUIRE(a.has_value());
    CHECK(a->consumed == d.size());
    CHECK(a->author == "ab");
    CHECK(a->description == "cd");
    CHECK(a->fps == 12);
    CHECK(a->transparency() == 0x56);
    CHECK(a->opacity == 0x80);
    CHECK(a->word248 == 0x55);
    CHECK(a->animoFlags() == (0x123400u | 0x200000u));
    REQUIRE(a->events.size() == 1);
    auto& f = a->events[0].frames.at(0);
    CHECK(f.name == "IN");
    CHECK(f.sound == "s.wv");
    CHECK(f.dx == 5);
    CHECK(f.dy == 6);
    REQUIRE(a->images.size() == 1);
    CHECK(a->images[0].x == 3);
    CHECK(a->images[0].y == 4);
    CHECK(a->images[0].packed.alpha.size() == 2);
    auto b = decodePixels(a->images[0].packed);
    CHECK(b.px == std::vector<uint16_t>{0x1234, 0x5678});
    CHECK(b.alpha == std::vector<uint8_t>{0x10, 0x20});
}

TEST_CASE("Load3 NV+ frames use the 0x20 byte LoadHeaderNew") {
    auto d = ann("NV+", true);
    auto a = loadAnn(d);
    REQUIRE(a.has_value());
    CHECK(a->consumed == d.size());
    REQUIRE(a->images.size() == 1);
    CHECK(a->images[0].w == 2);
    CHECK(a->images[0].x == 3);
    CHECK(a->images[0].extra[3] == 2);
    CHECK((a->animoFlags() & 0x200000) != 0);
}

TEST_CASE("Load3 sets 0x200000 only for NV+ and NVP") {
    auto a = loadAnn(ann("NVI", false));
    REQUIRE(a.has_value());
    CHECK((a->animoFlags() & 0x200000) == 0);
}

#ifdef BLOOMOO_GAME_DIR
namespace fs = std::filesystem;

TEST_CASE("every img ann fnt of the game loads with the dll layouts") {
    int imgs = 0, anns = 0, fnts = 0;
    for (auto& e : fs::recursive_directory_iterator(BLOOMOO_GAME_DIR)) {
        if (!e.is_regular_file()) continue;
        auto x = e.path().extension().string();
        for (auto& c : x) c = (char)tolower(c);
        if (x != ".img" && x != ".ann" && x != ".fnt") continue;
        std::ifstream f(e.path(), std::ios::binary);
        std::ostringstream ss;
        ss << f.rdbuf();
        auto d = ss.str();
        if (x == ".img") {
            auto i = loadImg(d);
            REQUIRE_MESSAGE(i.has_value(), e.path().string());
            CHECK(i->bmp.px.size() == (size_t)i->packed.w * i->packed.h);
            imgs++;
        } else if (x == ".ann") {
            auto a = loadAnn(d);
            REQUIRE_MESSAGE(a.has_value(), e.path().string());
            CHECK_MESSAGE(a->consumed == d.size(), e.path().string());
            CHECK((a->animoFlags() & 0x200000) != 0);
            for (auto& im : a->images) {
                auto b = decodePixels(im.packed);
                CHECK(b.px.size() == (size_t)im.w * im.h);
                CHECK(b.alpha.size() == (size_t)im.w * im.h);
            }
            anns++;
        } else {
            REQUIRE(loadFnt(d).has_value());
            fnts++;
        }
    }
    CHECK(imgs == 300);
    CHECK(anns == 979);
    CHECK(fnts == 1);
}
#endif
