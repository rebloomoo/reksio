// the JPEG decoder of both bloomoo.dlls (src/formats/jpeg.cpp), on streams written here by hand:
// the markers as the dll's read_markers N 0x10135620 reads them and entropy coded data from a
// small writer that follows the decoder's bit reader (jpeg_fill_bit_buffer N 0x10138520: most
// significant bit first, a 0 stuffed after each 0xff, 1 bits to the byte end before a marker)
#include <doctest.h>

#include <csignal>
#include <cstring>
#include <filesystem>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "formats/image.h"
#include "formats/jpeg.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/image.h"
#include "platform/vfs.h"

using namespace bloomoo;

namespace {

bool abortsStrict(const std::function<void()>& fn) {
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

struct Bits {
    std::string out;
    uint32_t acc = 0;
    int n = 0;
    void put(uint32_t code, int len) {
        for (int i = len - 1; i >= 0; i--) {
            acc = (acc << 1) | ((code >> i) & 1);
            if (++n == 8) {
                out.push_back((char)acc);
                if ((acc & 0xff) == 0xff) out.push_back('\0');
                acc = 0;
                n = 0;
            }
        }
    }
    void flush() {
        while (n) put(1, 1);
    }
};

// the DC table: symbols 0..11, each a 4 bit code (its own value); the AC table: one symbol,
// 0x00 (EOB), the code 0
void putDC(Bits& b, int diff) {
    int a = diff < 0 ? -diff : diff;
    int s = 0;
    while (a) {
        s++;
        a >>= 1;
    }
    b.put((uint32_t)s, 4);
    if (s) b.put((uint32_t)(diff < 0 ? diff + (1 << s) - 1 : diff) & ((1u << s) - 1), s);
}
void putEOB(Bits& b) { b.put(0, 1); }

std::string marker(int m, const std::string& body) {
    std::string s = {(char)0xff, (char)m};
    int len = (int)body.size() + 2;
    s.push_back((char)(len >> 8));
    s.push_back((char)len);
    return s + body;
}
std::string dqt(int q) { return marker(0xdb, std::string(1, '\0') + std::string(64, (char)q)); }
std::string dhtDC() {
    std::string b(1, '\0');
    std::string bits(16, '\0');
    bits[3] = 12;
    b += bits;
    for (int i = 0; i < 12; i++) b.push_back((char)i);
    return marker(0xc4, b);
}
std::string dhtAC() {
    std::string b(1, '\x10');
    std::string bits(16, '\0');
    bits[0] = 1;
    b += bits;
    b.push_back('\0');
    return marker(0xc4, b);
}
// SOF0 / SOF2: comps as (id, hv)
std::string sof(int m, int w, int h, const std::vector<std::pair<int, int>>& comps) {
    std::string b = {8, (char)(h >> 8), (char)h, (char)(w >> 8), (char)w, (char)comps.size()};
    for (auto& c : comps) b += std::string{(char)c.first, (char)c.second, 0};
    return marker(m, b);
}
std::string sos(const std::vector<int>& ids, int ss, int se, int ah, int al) {
    std::string b(1, (char)ids.size());
    for (int id : ids) b += std::string{(char)id, 0};
    b += std::string{(char)ss, (char)se, (char)((ah << 4) | al)};
    return marker(0xda, b);
}
const std::string kSOI = "\xff\xd8";
const std::string kEOI = "\xff\xd9";

uint16_t rgb565(int r, int g, int b) { return (uint16_t)(((((r >> 3) << 6) | (g >> 2)) << 5) | (b >> 3)); }
uint16_t px(const formats::JpegImage& j, int i) { return (uint16_t)(j.pixels[(size_t)i * 2] | (j.pixels[(size_t)i * 2 + 1] << 8)); }

}  // namespace

TEST_CASE("JPEG baseline gray: DC only blocks, the IDCT's DC path, 3 bytes a pixel from a 1 byte row") {
    // jpeg_idct_islow N 0x1013d520: a DC only block is range[((dc * q << 2) + 16 >> 5) & 0x3ff];
    // JPEG::decompress N 0x100c2e50 takes 3 bytes a pixel from the scanline whatever its components
    Bits b;
    putDC(b, 576);  // (576 * 4 + 16) >> 5 = 72: 128 + 72 = 200
    putEOB(b);
    putDC(b, -624 - 576);  // -624: 128 - 78 = 50
    putEOB(b);
    b.flush();
    std::string f = kSOI + dqt(1) + sof(0xc0, 16, 8, {{1, 0x11}}) + dhtDC() + dhtAC() + sos({1}, 0, 63, 0, 0) + b.out + kEOI;
    auto j = formats::jpegDecompress(f, 16);
    REQUIRE_FALSE(j.failed);
    REQUIRE(j.width == 16);
    REQUIRE(j.height == 8);
    // the row: 8 x 200, 8 x 50, then 32 zero bytes (the new[] the dll leaves as it was)
    std::vector<int> row(48, 0);
    for (int i = 0; i < 8; i++) row[(size_t)i] = 200, row[(size_t)i + 8] = 50;
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 16; x++)
            CHECK(px(j, y * 16 + x) == rgb565(row[(size_t)x * 3], row[(size_t)x * 3 + 1], row[(size_t)x * 3 + 2]));
    // 15 bit: 555
    auto j15 = formats::jpegDecompress(f, 15);
    CHECK(px(j15, 0) == (uint16_t)(((25 << 5) | 25) << 5 | 25));
}

TEST_CASE("JPEG baseline YCbCr 4:2:0: the context rows, fancy h2v2 upsampling, the YCC table") {
    // ids 1, 2, 3 without JFIF / Adobe: YCbCr (default_decompress_parms N 0x10132980), out RGB;
    // jinit_upsampler N 0x1013a650 picks h2v2 fancy 0x1013a510 for a chroma 2 wide or more, and
    // the main controller its context rows (0x10136f00)
    Bits b;
    for (int m = 0; m < 4; m++) {  // 32 x 32: 2 x 2 MCUs of 4 Y, 1 Cb, 1 Cr
        for (int y = 0; y < 4; y++) {
            putDC(b, m == 0 && y == 0 ? 576 : 0);
            putEOB(b);
        }
        putDC(b, 0);
        putEOB(b);
        putDC(b, 0);
        putEOB(b);
    }
    b.flush();
    std::string f = kSOI + dqt(1) + sof(0xc0, 32, 32, {{1, 0x22}, {2, 0x11}, {3, 0x11}}) + dhtDC() + dhtAC() +
                    sos({1, 2, 3}, 0, 63, 0, 0) + b.out + kEOI;
    auto j = formats::jpegDecompress(f, 16);
    REQUIRE_FALSE(j.failed);
    REQUIRE(j.width == 32);
    // Y 200, Cb = Cr = 128: CrR, CbB 0, (CbG + CrG) >> 16 = 0 (build_ycc_rgb_table N 0x1013a840)
    for (int i = 0; i < 32 * 32; i++) CHECK(px(j, i) == rgb565(200, 200, 200));
}

TEST_CASE("JPEG restart intervals: RST markers reset the DC predictors") {
    // get_dri N 0x10134b70, read_restart_marker N 0x101359a0, process_restart N 0x10138740
    Bits b;
    putDC(b, 576);
    putEOB(b);
    b.flush();
    std::string d = b.out + "\xff\xd0";
    Bits c;
    putDC(c, -624);  // from 0 again, not from 576
    putEOB(c);
    c.flush();
    d += c.out;
    std::string dri = marker(0xdd, std::string{0, 1});
    std::string f = kSOI + dqt(1) + dri + sof(0xc0, 16, 8, {{1, 0x11}}) + dhtDC() + dhtAC() + sos({1}, 0, 63, 0, 0) + d + kEOI;
    auto j = formats::jpegDecompress(f, 16);
    REQUIRE_FALSE(j.failed);
    // the gray row read as triplets: pixel 4 is bytes 12..14, all of the second block
    CHECK(px(j, 0) == rgb565(200, 200, 200));
    CHECK(px(j, 4) == rgb565(50, 50, 50));
}

TEST_CASE("JPEG progressive: DC first and refine, AC first with an EOB, block smoothing on DC only data") {
    // jinit_phuff_decoder N 0x10139a00: decode_mcu_DC_first 0x10138e10 stores the DC << Al,
    // decode_mcu_DC_refine 0x101392a0 ors in 1 << Al, decode_mcu_AC_first 0x10139050; the whole
    // file is read before the output (jpeg_start_decompress N 0x10132780), decompress_smooth_data
    // 0x10137a40 runs while coef_bits 1..5 are not 0 (smoothing_ok 0x101378e0)
    auto file = [](bool refineBit, bool acScan) {
        std::string f = kSOI + dqt(16) + sof(0xc2, 8, 8, {{1, 0x11}}) + dhtDC() + dhtAC();
        Bits a;
        putDC(a, 18);  // stored 18 << 1 = 36
        a.flush();
        f += sos({1}, 0, 0, 0, 1) + a.out;
        Bits r;
        r.put(refineBit ? 1 : 0, 1);
        r.flush();
        f += sos({1}, 0, 0, 1, 0) + r.out;
        if (acScan) {
            Bits ac;
            putEOB(ac);  // r = 0: EOBRUN 1 - 1
            ac.flush();
            f += sos({1}, 1, 63, 0, 0) + ac.out;
        }
        return f + kEOI;
    };
    // q 16: (dc * 16 * 4 + 16) >> 5 = 2 * dc: 36 -> 200, 37 -> 202
    for (bool ac : {false, true}) {
        auto j0 = formats::jpegDecompress(file(false, ac), 16);
        auto j1 = formats::jpegDecompress(file(true, ac), 16);
        REQUIRE_FALSE(j0.failed);
        REQUIRE_FALSE(j1.failed);
        CHECK(px(j0, 0) == rgb565(200, 200, 200));
        CHECK(px(j1, 0) == rgb565(202, 202, 202));
    }
}

TEST_CASE("JPEG errors: error_exit returns into a destroyed decoder in the dll; here the decode stops") {
    // error_exit N 0x10132f60 (output_message, jpeg_destroy, return); first_marker N 0x10135570
    // on a file without SOI, get_sof's "empty image" on a zero height
    auto bad = formats::jpegDecompress("not a jpeg at all", 16);
    CHECK(bad.failed);
    auto empty = formats::jpegDecompress("", 16);  // fill_input_buffer: JERR_INPUT_EMPTY
    CHECK(empty.failed);
    std::string f = kSOI + dqt(1) + sof(0xc0, 8, 0, {{1, 0x11}}) + kEOI;
    CHECK(formats::jpegDecompress(f, 16).failed);
    CHECK(abortsStrict([] { formats::loadJpegFile(std::string("nope"), 16); }));
    CHECK(abortsStrict([] { formats::loadJpegFile(std::nullopt, 16); }));
    // a truncated stream: the source manager inserts an EOI, the rest of the data is zero
    Bits b;
    putDC(b, 576);
    putEOB(b);
    b.flush();
    std::string t = kSOI + dqt(1) + sof(0xc0, 16, 8, {{1, 0x11}}) + dhtDC() + dhtAC() + sos({1}, 0, 63, 0, 0) + b.out;
    auto tj = formats::jpegDecompress(t, 16);
    CHECK_FALSE(tj.failed);
    CHECK(px(tj, 0) == rgb565(200, 200, 200));
}

TEST_CASE("an IMAGE named for the JPEG decoder and a compression 5 .img decode") {
    // CImage::Load(CXString, bool) N 0x100c1bb0: RiKN's endsWith(".IMG") fails for "J.JPG" ->
    // CImage::load N 0x100c1aa0; DeCompress N 0x100bae80 case 5 with +0xbc the JPEG's size. both
    // unreachable in RiKN/RiKwA (Image family)
    Bits b;
    putDC(b, 576);
    putEOB(b);
    b.flush();
    std::string f = kSOI + dqt(1) + sof(0xc0, 8, 8, {{1, 0x11}}) + dhtDC() + dhtAC() + sos({1}, 0, 63, 0, 0) + b.out + kEOI;
    platform::vfs().setSaveDir((std::filesystem::temp_directory_path() / "bloomoo_test_covjpeg").string());
    REQUIRE(platform::vfs().put("covjpg/J.JPG", f));
    objects::Container scene{nullptr, "S", objects::TScene};
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    scene.setEngine(&eng);
    objects::Image im(&scene, nullptr);
    im.load("covjpg/J.JPG");
    REQUIRE(im.bitmap());
    CHECK(im.bitmap()->w == 8);
    CHECK(im.bitmap()->px[0] == rgb565(200, 200, 200));
    CHECK_FALSE(im.bitmap()->hasAlpha());
    // a PIK file of compression 5: the header's size stays, the pixels are the JPEG's
    std::string pik(0x28, '\0');
    auto put = [&](int at, uint32_t v) {
        for (int i = 0; i < 4; i++) pik[(size_t)at + (size_t)i] = (char)(v >> (8 * i));
    };
    std::memcpy(&pik[0], "PIK", 3);
    put(4, 8);
    put(8, 8);
    put(0xc, 4);  // 16 bit
    put(0x10, (uint32_t)f.size());
    put(0x18, 5);
    auto img = formats::loadCImage(pik + f);
    REQUIRE(img);
    CHECK(img->compression == 0);
    CHECK(img->bmp.px[0] == rgb565(200, 200, 200));
    // +0xbc past the payload: fwrite reads the heap
    put(0x10, (uint32_t)f.size() + 10);
    CHECK(abortsStrict([&] { formats::loadCImage(pik + f); }));
}
