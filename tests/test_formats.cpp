#include <doctest.h>

#include "formats/ann.h"
#include "formats/compression.h"
#include "formats/font.h"
#include "formats/image.h"
#include "platform/vfs.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace bloomoo::formats;

static std::string slurp(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

TEST_CASE("lzo literal only stream") {
    // 0x11+n literals, then end marker 0x11 0 0
    std::vector<uint8_t> in = {0x11 + 5, 'h', 'e', 'l', 'l', 'o', 0x11, 0, 0};
    std::vector<uint8_t> out;
    size_t used = 0;
    REQUIRE(lzo1xDecompress(in.data(), in.size(), out, &used));
    CHECK(std::string(out.begin(), out.end()) == "hello");
    CHECK(used == in.size());
}

TEST_CASE("lzo back reference") {
    // "abcd" literals, then an M2 match of len 3 dist 4 (t=64|(1<<5)... ) then eof
    // m2: t >= 64: len = (t>>5)-1+2, dist = 1 + ((t>>2)&7) + (next<<3)
    // len 3 -> (t>>5)=2, dist 4 -> (t>>2)&7 = 3, next 0 => t = 0x40|0x0c = 0x4c
    std::vector<uint8_t> in = {0x11 + 4, 'a', 'b', 'c', 'd', 0x4c, 0x00, 0x11, 0, 0};
    std::vector<uint8_t> out;
    REQUIRE(lzo1xDecompress(in.data(), in.size(), out));
    CHECK(std::string(out.begin(), out.end()) == "abcdabc");
}

TEST_CASE("rle 16 and 8") {
    std::vector<uint8_t> in = {0x82, 0x34, 0x12, 0x01, 0x78, 0x56};
    auto o = rleDecompress16(in.data(), in.size(), 6);
    CHECK(o == std::vector<uint8_t>{0x34, 0x12, 0x34, 0x12, 0x78, 0x56});
    std::vector<uint8_t> a = {0x83, 9, 0x02, 1, 2};
    auto o8 = rleDecompress8(a.data(), a.size(), 5);
    CHECK(o8 == std::vector<uint8_t>{9, 9, 9, 1, 2});
}

TEST_CASE("15 to 16 bit conversion drops the low green bit") {
    std::vector<uint16_t> px = {0x7fff, 0x0021};
    convert15to16(px);
    // r 0x1f -> bits 11-15, g 0x1f -> 0x3c, b kept
    CHECK(px[0] == (uint16_t)((0x1f << 11) | (0x3c << 5) | 0x1f));
    CHECK(px[1] == (uint16_t)(0x0001));
}

#ifdef BLOOMOO_GAME_DIR
namespace fs = std::filesystem;

static std::vector<std::string> gameFiles(const std::string& ext) {
    std::vector<std::string> v;
    for (auto& e : fs::recursive_directory_iterator(BLOOMOO_GAME_DIR)) {
        if (!e.is_regular_file()) continue;
        auto x = e.path().extension().string();
        for (auto& c : x) c = (char)tolower(c);
        if (x == ext) v.push_back(e.path().string());
    }
    return v;
}

TEST_CASE("every img in the game decodes cleanly") {
    auto files = gameFiles(".img");
    CHECK(files.size() == 300);
    int lzoChecked = 0;
    for (auto& p : files) {
        auto d = slurp(p);
        auto img = loadImg(d);
        REQUIRE_MESSAGE(img.has_value(), p);
        CHECK(img->bmp.px.size() == (size_t)img->bmp.w * img->bmp.h);
        if (img->packed.compression == CompLzo) {
            auto& pk = img->packed.data;
            std::vector<uint8_t> out;
            size_t used = 0;
            uint32_t want = pk[0] | (pk[1] << 8) | (pk[2] << 16) | (pk[3] << 24);
            uint32_t csz = pk[4] | (pk[5] << 8) | (pk[6] << 16) | (pk[7] << 24);
            bool ok = lzo1xDecompress(pk.data() + 8, pk.size() - 8, out, &used);
            CHECK_MESSAGE(ok, p);
            CHECK_MESSAGE(out.size() == want, p);
            CHECK_MESSAGE(used == csz, p);
            lzoChecked++;
        }
    }
    CHECK(lzoChecked > 250);
}

TEST_CASE("cursor ann layout") {
    auto a = loadAnn(slurp(std::string(BLOOMOO_GAME_DIR) + "/common/cursor.ann"));
    REQUIRE(a.has_value());
    CHECK(a->magic == "NVP");
    CHECK(a->images.size() == 4);
    CHECK(a->events.size() == 4);
    CHECK(a->events[0].name == "std");
    CHECK(a->events[3].name == "busy");
    CHECK(a->events[0].frames[0].name == "IN");
    CHECK(a->images[0].w == 27);
    CHECK(a->images[0].h == 28);
    CHECK(a->author == "Piotr Maciejewski");
    CHECK(a->consumed == 5697);
}

TEST_CASE("every ann in the game parses exactly and decodes") {
    auto files = gameFiles(".ann");
    CHECK(files.size() == 979);
    for (auto& p : files) {
        auto d = slurp(p);
        auto a = loadAnn(d);
        REQUIRE_MESSAGE(a.has_value(), p);
        CHECK_MESSAGE(a->consumed == d.size(), p);
        for (auto& im : a->images) {
            auto b = decodePixels(im.packed);
            CHECK(b.px.size() == (size_t)im.w * im.h);
            if (im.compression == CompLzoRle) {
                // the lzo stage must expand to exactly the declared size
                auto& pk = im.packed.data;
                std::vector<uint8_t> out;
                size_t used = 0;
                uint32_t want = pk[0] | (pk[1] << 8) | (pk[2] << 16) | (pk[3] << 24);
                bool ok = lzo1xDecompress(pk.data() + 8, pk.size() - 8, out, &used);
                if (!ok || out.size() != want) FAIL_CHECK(p);
            }
        }
    }
}

TEST_CASE("arial14 font") {
    auto f = loadFnt(slurp(std::string(BLOOMOO_GAME_DIR) + "/common/arial14.fnt"));
    REQUIRE(f.has_value());
    CHECK(f->count() == 118);
    CHECK(f->w == 2124);
    CHECK(f->h == 22);
    CHECK(f->cellWidth() == 18);
    CHECK(f->find('1') == 0);
    CHECK(f->find('@') == f->find('<'));
    CHECK(f->letterWidth(0, ' ', 5) == f->letterWidth(0, 'l'));
    CHECK(f->letterWidth(0, '~', 5) == 1);
    CHECK(f->letterWidth(0, 'a', 5) > 0);
}
#endif

TEST_CASE("imgPixels: the size from the header, nothing decoded") {
    std::string h(0x28, '\0');
    std::memcpy(&h[0], "PIK", 4);
    h[4] = 0x40, h[5] = 0x1f;  // 8000
    h[8] = 0xe8, h[9] = 0x03;  // 1000
    CHECK(bloomoo::formats::imgPixels(h) == 8000000);
    CHECK(bloomoo::formats::imgPixels("nope") == 0);
    CHECK(bloomoo::formats::imgPixels(std::string(0x28, 'x')) == 0);
}
