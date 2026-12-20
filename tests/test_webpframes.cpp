// assetpack's lossless webp copies of img and ann files (formats/webpframes.h): they must load
// to exactly what the originals give, field for field and pixel for pixel
#include <doctest.h>

#include "engine/resources.h"
#include "platform/vfs.h"
#include "formats/ann.h"
#include "formats/image.h"
#include "formats/webpframes.h"
#include "tools/assetpack/recode.h"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>

using namespace bloomoo::formats;
using bloomoo::assetpack::recode;
using bloomoo::assetpack::sameDecode;

namespace {

std::string slurp(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

struct Buf {
    std::string s;
    Buf& u8(int v) { s += (char)v; return *this; }
    Buf& u16(int v) { u8(v & 0xff); return u8((v >> 8) & 0xff); }
    Buf& u32(uint32_t v) { u16(v & 0xffff); return u16(v >> 16); }
    Buf& str(const std::string& t) { s += t; return *this; }
    Buf& zeros(size_t n) { s.append(n, '\0'); return *this; }
};

// every 16 bit value, an alpha ramp with colour under alpha 0
std::string pixels(int w, int h, uint32_t seed) {
    Buf b;
    for (int i = 0; i < w * h; i++) b.u16((int)((i * 2654435761u + seed) >> 7) & 0xffff);
    return b.s;
}

std::string alphas(int w, int h) {
    std::string a;
    for (int i = 0; i < w * h; i++) a += (char)(i % 3 == 0 ? 0 : (i * 37) & 0xff);
    return a;
}

std::string pik(int w, int h, int bpp, const std::string& px, const std::string& alpha) {
    Buf b;
    b.str(std::string("PIK\0", 4)).u32(w).u32(h).u32(bpp).u32(0).u32(0).u32(0).u32((uint32_t)alpha.size());
    b.u32((uint32_t)-5).u32(11);
    return b.s + px + alpha;
}

// NVP, two events, three images: 5x3 with alpha, 0x0, 4x7 without alpha
std::string nvp() {
    Buf b;
    b.str(std::string("NVP\0", 4)).u16(3).u16(16).u16(2);
    b.zeros(0x17 - 10).u32(12).u32(0x00123456).u8(0x80).u16(0x55);
    b.zeros(0x2c - b.s.size());
    b.u32(3).str(std::string("ab\0", 3)).u32(2).str("cd");
    for (int e = 0; e < 2; e++) {
        Buf ev;
        ev.str(e ? "go" : "stand").zeros(0x20 - (e ? 2 : 5)).u16(2);
        ev.zeros(0x43 - ev.s.size());
        b.str(ev.s).u16(0).u16(2);
        for (int f = 0; f < 2; f++) {
            Buf fr;
            fr.u32(f == 0).u32(0).u16(5 + f).u16(-6).u32(0xffffffff).u32(f).u32(0).u8(0xf0).u8(0).u32(7);
            b.str(fr.s);
            if (f == 0) b.u32(3).str(std::string("IN\0", 3));
            if (f == 1) b.u32(4).str("s.wv");
        }
    }
    int dims[3][2] = {{5, 3}, {0, 0}, {4, 7}};
    std::string payload;
    for (int i = 0; i < 3; i++) {
        int w = dims[i][0], h = dims[i][1];
        std::string px = pixels(w, h, (uint32_t)i), al = i == 0 ? alphas(w, h) : "";
        Buf ih;
        ih.u16(w).u16(h).u16(-3 + i).u16(4 * i).u16(0).u32((uint32_t)px.size()).u16(4);
        ih.u32(1).u32(2).u32(3).u32((uint32_t)al.size());
        ih.zeros(0x34 - ih.s.size());
        b.str(ih.s);
        payload += px + al;
    }
    return b.s + payload;
}

struct Frame {
    int w, h, x, y;
    std::string px, alpha;
};

// NVP, one event over all the frames
std::string nvpOf(const std::vector<Frame>& fs) {
    Buf b;
    b.str(std::string("NVP\0", 4)).u16((int)fs.size()).u16(16).u16(1);
    b.zeros(0x17 - 10).u32(12).u32(0x00123456).u8(0x80).u16(0x55);
    b.zeros(0x2c - b.s.size());
    b.u32(0).u32(0);
    Buf ev;
    ev.str("play").zeros(0x20 - 4).u16((int)fs.size());
    ev.zeros(0x43 - ev.s.size());
    b.str(ev.s);
    for (size_t i = 0; i < fs.size(); i++) b.u16((int)i);
    for (size_t i = 0; i < fs.size(); i++) b.u32(0).u32(0).u16(0).u16(0).u32(0).u32(0).u32(0).u8(0xff).u8(0).u32(0);
    std::string payload;
    for (auto& f : fs) {
        Buf ih;
        ih.u16(f.w).u16(f.h).u16(f.x).u16(f.y).u16(0).u32((uint32_t)f.px.size()).u16(4);
        ih.u32(0).u32(0).u32(0).u32((uint32_t)f.alpha.size());
        ih.zeros(0x34 - ih.s.size());
        b.str(ih.s);
        payload += f.px + f.alpha;
    }
    return b.s + payload;
}

// a busy picture (noise a key frame cannot squeeze) with a square of another colour at sx, sy
Frame scene(int w, int h, int x, int y, int sx, int sy, bool alpha, uint32_t seed = 7) {
    Frame f{w, h, x, y, "", ""};
    Buf px;
    for (int v = 0; v < h; v++)
        for (int u = 0; u < w; u++) {
            // the noise is fixed to the picture's place, not the frame's corner
            uint32_t gu = (uint32_t)(u + x), gv = (uint32_t)(v + y);
            uint32_t n = ((gu * 73856093u) ^ (gv * 19349663u) ^ seed) * 2654435761u;
            bool sq = u >= sx && u < sx + 6 && v >= sy && v < sy + 5;
            px.u16(sq ? 0xf81f : (int)(n >> 16));
            if (alpha) f.alpha += (char)(sq ? 0xff : (n >> 8) & 0xff);
        }
    f.px = px.s;
    return f;
}

std::vector<std::filesystem::path> gameImages() {
    std::vector<std::filesystem::path> v;
    for (auto& e : std::filesystem::recursive_directory_iterator(BLOOMOO_GAME_DIR))
        if (e.is_regular_file()) {
            std::ifstream f(e.path(), std::ios::binary);
            std::string head(64, '\0');
            f.read(head.data(), 64);
            head.resize((size_t)f.gcount());
            if (bloomoo::assetpack::imageKind(head) != bloomoo::assetpack::Kind::None) v.push_back(e.path());
        }
    return v;
}

}

TEST_CASE("webp img: same header, pixels, alpha and the colour under alpha 0") {
    std::string orig = pik(13, 5, 16, pixels(13, 5, 1), alphas(13, 5));
    auto w = recode(orig, 0);
    REQUIRE(w.has_value());
    CHECK(isWebpImg(*w));
    auto a = loadImg(orig), b = loadImg(*w);
    REQUIRE(b.has_value());
    CHECK(b->x == -5);
    CHECK(b->y == 11);
    CHECK(b->packed.compression == a->packed.compression);
    CHECK(b->bmp.px == a->bmp.px);
    CHECK(b->bmp.alpha == a->bmp.alpha);
    CHECK(sameDecode(orig, *w));
}

TEST_CASE("webp img: no alpha stays without, 15 bit files keep the dll's conversion") {
    std::string orig = pik(6, 6, 16, pixels(6, 6, 2), "");
    auto w = recode(orig, 0);
    REQUIRE(w.has_value());
    CHECK(!loadImg(*w)->bmp.hasAlpha());
    CHECK(sameDecode(orig, *w));
    // bpp 2 is 15 bit: _convert15to16 runs on the original, the copy holds its result
    std::string o15 = pik(7, 3, 2, pixels(7, 3, 3), "");
    auto w15 = recode(o15, 0);
    REQUIRE(w15.has_value());
    CHECK(loadImg(*w15)->packed.bpp == 15);
    CHECK(loadImg(*w15)->bmp.px == loadImg(o15)->bmp.px);
}

TEST_CASE("webp ann: metadata byte for byte, frames of their own sizes, an empty frame") {
    std::string orig = nvp();
    auto a = loadAnn(orig);
    REQUIRE(a.has_value());
    REQUIRE(a->consumed == orig.size());
    auto w = recode(orig, 0);
    REQUIRE(w.has_value());
    CHECK(isWebpAnn(*w));
    auto b = loadAnn(*w);
    REQUIRE(b.has_value());
    CHECK(b->consumed == orig.size());
    REQUIRE(b->images.size() == 3);
    CHECK(b->images[0].x == -3);
    CHECK(b->images[2].y == 8);
    CHECK(b->images[0].packed.webpFlags == (kWebpFrameAlpha | kWebpFramePixels));
    CHECK(b->images[1].packed.webpFlags == 0);
    CHECK(b->images[2].packed.webpFlags == kWebpFramePixels);
    CHECK(decodePixels(b->images[1].packed).px.empty());
    CHECK(decodePixels(b->images[2].packed).px == decodePixels(a->images[2].packed).px);
    CHECK(b->events[1].frames[1].sound == "s.wv");
    CHECK(b->events[0].frames[0].dy == -6);
    CHECK(sameDecode(orig, *w));
}

TEST_CASE("webp ann: a cut or broken copy does not load") {
    auto w = recode(nvp(), 0);
    REQUIRE(w.has_value());
    CHECK(!loadAnn(w->substr(0, w->size() - 9)).has_value());
    CHECK(!loadAnn(w->substr(0, 40)).has_value());
    std::string bad = *w;
    bad[bad.size() - 30] ^= 0x55;
    // a flipped bit in the pixels either fails to load or decodes to something else
    auto b = loadAnn(bad);
    if (b) CHECK(!sameDecode(nvp(), bad));
    CHECK(!recode("not an image").has_value());
}

TEST_CASE("webp ann: frames like an earlier one kept once, frames that move a little as patches") {
    // a square walking over a busy picture; frame 4 and 7 are frame 1 again, frame 5 starts further
    // left, frame 6 has no alpha, frame 8 is a picture of its own
    std::vector<Frame> fs;
    for (int i = 0; i < 4; i++) fs.push_back(scene(40, 30, 10, 20, 3 + 2 * i, 4 + i, true));
    fs.push_back(fs[1]);
    fs.push_back(scene(40, 30, 7, 20, 20, 10, true));
    fs.push_back(scene(40, 30, 10, 20, 25, 12, false));
    fs.push_back(fs[1]);
    fs.push_back(scene(40, 30, 10, 20, 3, 3, true, 99));
    std::string orig = nvpOf(fs);
    auto a = loadAnn(orig);
    REQUIRE(a.has_value());
    REQUIRE(a->consumed == orig.size());
    auto w = recode(orig, 0);
    REQUIRE(w.has_value());
    CHECK(sameDecode(orig, *w));
    auto b = loadAnn(*w);
    REQUIRE(b.has_value());
    auto& im = b->images;
    CHECK(im[0].packed.webpMode == kWebpKey);
    CHECK(im[4].packed.webpMode == kWebpSame);
    CHECK(im[4].packed.webpBase == 1);
    CHECK(im[7].packed.webpMode == kWebpSame);
    CHECK(im[8].packed.webpMode == kWebpKey);
    for (int i : {1, 2, 3, 5, 6}) {
        CHECK_MESSAGE(im[i].packed.webpMode == kWebpDelta, i);
        CHECK_MESSAGE(!im[i].packed.webpPatches.empty(), i);
    }
    // lined up by the origins: frame 5 starts from the earlier picture 3 pixels to its left
    CHECK(im[5].packed.webpDx == -3);
    CHECK(w->size() < orig.size());
    CHECK(*recode(orig, 0) == *w);
    // what the original gives, frame by frame: all in order, each one alone (its chain decoded
    // from nothing), and through the engine's per frame cache asked for back to front
    auto want = decodeAnnImages(*a);
    auto got = decodeAnnImages(*b);
    auto engineAnn = std::make_shared<bloomoo::engine::AnnData>();
    engineAnn->file = *b;
    for (size_t i = 0; i < want.size(); i++) {
        CHECK_MESSAGE(got[i].px == want[i].px, i);
        CHECK_MESSAGE(got[i].alpha == want[i].alpha, i);
        Bitmap alone = decodeAnnImage(*b, i);
        CHECK_MESSAGE(alone.px == want[i].px, i);
        CHECK_MESSAGE(alone.alpha == want[i].alpha, i);
    }
    for (size_t i = want.size(); i-- > 0;) {
        auto& e = engineAnn->image((int)i);
        CHECK_MESSAGE(e.px == want[i].px, i);
        CHECK_MESSAGE(e.alpha == want[i].alpha, i);
    }
    // a frame the same as an earlier one is that frame's bitmap
    CHECK(&engineAnn->image(4) == &engineAnn->image(1));
    CHECK(!engineAnn->image(6).hasAlpha());
}

TEST_CASE("webp ann: a long run of small changes keeps its chains short") {
    std::vector<Frame> fs;
    for (int i = 0; i < 40; i++) fs.push_back(scene(32, 24, 0, 0, i % 26, (i * 7) % 19, true));
    std::string orig = nvpOf(fs);
    auto w = recode(orig, 0);
    REQUIRE(w.has_value());
    CHECK(sameDecode(orig, *w));
    auto m = bloomoo::assetpack::annModes(*w);
    CHECK(m.chain <= bloomoo::assetpack::kMaxChain);
    CHECK(m.delta > 20);
    CHECK(m.key >= 1);
    // an older copy's key frames are taken as they are: the same copy again
    auto again = recode(orig, 0, &*w);
    REQUIRE(again.has_value());
    CHECK(*again == *w);
}

TEST_CASE("webp ann: a frame built on a later one, or on itself, does not load") {
    std::vector<Frame> fs = {scene(20, 10, 0, 0, 1, 1, true), scene(20, 10, 0, 0, 1, 1, true)};
    std::string orig = nvpOf(fs);
    auto w = recode(orig, 0);
    REQUIRE(w.has_value());
    REQUIRE(loadAnn(*w)->images[1].packed.webpMode == kWebpSame);
    // the table after the metadata: frame 0 flags, mode; frame 1 flags, mode, u16 base
    size_t at = 16 + rd32le((const uint8_t*)w->data() + 12) + 4;
    REQUIRE((uint8_t)(*w)[at + 3] == kWebpSame);
    REQUIRE((uint8_t)(*w)[at + 4] == 0);
    std::string bad = *w;
    bad[at + 4] = 1;
    CHECK(!loadAnn(bad).has_value());
    bad[at + 4] = 2;
    CHECK(!loadAnn(bad).has_value());
}

TEST_CASE("webp: a patch's difference wraps channel by channel") {
    for (uint32_t a = 0; a < 0x10000; a += 977)
        for (uint32_t b = 0; b < 0x10000; b += 1231)
            CHECK(webpAdd565((uint16_t)b, webpSub565((uint16_t)a, (uint16_t)b)) == a);
    CHECK(webpAdd565(0xffff, 0x0821) == 0x0000);
    CHECK(webpSub565(0x0000, 0x0821) == 0xffff);
}

TEST_CASE("webp: rle without alpha keeps the strict mode crash flag") {
    // comp 4 without alpha: CRLECompression::__decompresschar with nothing, the dll dies there
    Buf b;
    b.str(std::string("PIK\0", 4)).u32(1).u32(1).u32(16).u32(0).u32(0).u32(CompRle).u32(0).u32(0).u32(0);
    b.u8(0x81).u16(0x1234);
    auto w = recode(b.s, 0);
    REQUIRE(w.has_value());
    CHECK((loadImg(*w)->packed.webpFlags & kWebpFrameRleNoAlpha) != 0);
    CHECK(loadImg(*w)->bmp.px == loadImg(b.s)->bmp.px);
}

// the whole game, every frame of every img and ann (found by content, whatever the name),
// through the packer at its fastest setting: the shipped -z 9 copies are checked the same way
// by assetpack as it writes them, and by assetpack --verify over a packed folder
TEST_CASE("webp: every img and ann of the game comes back bit for bit") {
    auto files = gameImages();
    CHECK(files.size() == 1279);
    std::atomic<size_t> next{0}, ok{0}, frames{0};
    std::mutex mu;
    std::vector<std::string> bad;
    auto work = [&] {
        for (size_t i; (i = next++) < files.size();) {
            std::string orig = slurp(files[i].string());
            auto w = recode(orig, 0);
            std::string why = "not converted";
            if (w && sameDecode(orig, *w, &why)) {
                ok++;
                if (auto a = loadAnn(*w)) frames += a->images.size();
                else frames++;
                continue;
            }
            std::lock_guard<std::mutex> lk(mu);
            bad.push_back(files[i].string() + ": " + why);
        }
    };
    std::vector<std::thread> pool;
    for (unsigned i = 0; i < std::max(2u, std::thread::hardware_concurrency()); i++) pool.emplace_back(work);
    for (auto& t : pool) t.join();
    for (auto& b : bad) FAIL_CHECK(b);
    CHECK(ok == files.size());
    CHECK(frames == 14801);
}

// assetpack keeps a file once when several paths come out the same: index.txt names that one
// copy for all of them
TEST_CASE("vfs: paths stored as one copy read the same") {
    namespace fs = std::filesystem;
    fs::path dir = fs::temp_directory_path() / "bloomoo_alias_test";
    fs::remove_all(dir);
    fs::create_directories(dir / "dane/a");
    std::ofstream(dir / "dane/a/x.ann", std::ios::binary) << "same bytes";
    std::ofstream(dir / "index.txt") << "dane/a/x.ann\tdane/a/x.ann\t10\n"
                                        "dane/b/y.ann\tdane/a/x.ann\t10\n";
    REQUIRE(bloomoo::platform::vfs().mount(dir.string()));
    CHECK(bloomoo::platform::vfs().exists("DANE\\B\\Y.ANN"));
    CHECK(bloomoo::platform::vfs().read("dane/b/y.ann") == std::optional<std::string>("same bytes"));
    CHECK(bloomoo::platform::vfs().read("dane/a/x.ann") == std::optional<std::string>("same bytes"));
    CHECK(bloomoo::platform::vfs().list("dane/b") == std::vector<std::string>{"y.ann"});
    REQUIRE(bloomoo::platform::vfs().mount(BLOOMOO_GAME_DIR));
    fs::remove_all(dir);
}
