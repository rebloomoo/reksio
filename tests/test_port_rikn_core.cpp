// port wave port-rikn: the open rows of RiKN's bloomoodll.dll, each case from
// the REA decompile or listing of N (and W where the body is shared)
#include <doctest.h>

#include "engine/ddraw.h"
#include "engine/dllmisc.h"
#include "engine/filemisc.h"
#include "engine/wavefile.h"
#include "engine/xversion.h"
#include "gfx/bicubic.h"
#include "objects/archive.h"
#include "script/xstring.h"

using namespace bloomoo;

TEST_CASE("port-rikn: CXVersion::current_version from the static initializer N 0x1018e0c0") {
    engine::XVersion* v = engine::getCurrentVersion();
    REQUIRE(v != nullptr);
    CHECK(v == engine::currentVersion());
    CHECK(v->type == 2);
    CHECK(v->major == 1);
    CHECK(v->minor == 0);
    CHECK(v->build == 9);
}

TEST_CASE("port-rikn: CXString::operator=(char*) N 0x100fc690") {
    script::XStr s = script::xOf("abc");
    CHECK(s.cap == 0x20);
    script::xAssign(s, (const char*)nullptr);
    CHECK(s.text == "abc");
    CHECK(s.len == 3);
    // below the capacity: copied in place, the capacity stays
    script::xAssign(s, "hello");
    CHECK(s.text == "hello");
    CHECK(s.len == 5);
    CHECK(s.cap == 0x20);
    // at the capacity (JGE): a new block, length + 0x20
    std::string t(0x20, 'x');
    script::xAssign(s, t.c_str());
    CHECK(s.len == 0x20);
    CHECK(s.cap == 0x40);
    // shorter again: the capacity is kept
    script::xAssign(s, "");
    CHECK(s.len == 0);
    CHECK(s.cap == 0x40);
}

TEST_CASE("port-rikn: CColor(r, g, b) N 0x100b1ee0 and Set(short, model) N 0x100b2050") {
    engine::DllColor c(0x11, 0x22, 0x33);
    CHECK(c.pixel == 0x33221100u);
    CHECK(c.model == 4);
    c.Set((int16_t)-2, 7);
    CHECK(c.pixel == 0xfffffffeu);
    CHECK(c.model == 7);
    engine::DllColor d = c;
    CHECK(d.pixel == c.pixel);
    CHECK(d.model == 7);
}

TEST_CASE("port-rikn: CDirectDrawSurface GetDirectDrawSurfaceInterface / applyToRestore") {
    engine::DdSurfaceParts p;
    CHECK(p.getDirectDrawSurfaceInterface() == nullptr);
    int o = 0;
    p.applyToRestore(&o);
    CHECK(p.getApplied() == &o);
}

TEST_CASE("port-rikn: CXArchive::operator>>(char**) N 0x100f0490") {
    objects::XArchive a;
    a.storing = false;
    a.data = std::string("\x03\x00\x00\x00" "abcX", 8);
    std::vector<char> out;
    a.getCharArray(out);
    REQUIRE(out.size() == 4);
    CHECK(std::string(out.data()) == "abc");
    CHECK(a.pos == 7);
}

TEST_CASE("port-rikn: CXString's dead members (N 0x1000ef90 .. 0x100fee00)") {
    script::XStr z = script::xSized(10);
    CHECK(z.len == 1);
    CHECK(z.cap == 10);
    script::XStr s = script::xOf("abc");
    CHECK(script::xLastChar(s) == 'c');
    CHECK(script::xGetAt(s, 1) == 'b');
    CHECK(script::xIsString(s));
    CHECK_FALSE(script::xIsString(script::xOf("")));
    CHECK(script::xIsLower(s));
    CHECK_FALSE(script::xIsUpper(s));
    CHECK(script::xIsUpper(script::xOf("A\xa5Z")));
    script::xFillWith(s, 'q', 4);
    CHECK(s.text == "qqqq");
    CHECK(s.len == 4);
    CHECK(s.cap == 0x20);
    script::xFormat(s, "%d-%d", 3, 4);
    CHECK(s.text == "3-4");
    script::xFormat(s, "<%s|%d|%s>", script::xOf("a"), 5, script::xOf("b"));
    CHECK(s.text == "<a|5|b>");
    int x = -1, y = -1;
    script::xToPoint(script::xOf("12,34"), x, y);
    CHECK(x == 12);
    CHECK(y == 34);
    script::xToPoint(script::xOf("7"), x, y);
    CHECK(x == 7);
    CHECK(y == 0);
    CHECK(script::xToLong(script::xOf("-55x")) == -55);
    // replaceOnce drops the bytes before start, replaces the first match only
    script::XStr r = script::xOf("abcabc");
    script::xReplaceOnce(r, script::xOf("bc"), script::xOf("X"), 1);
    CHECK(r.text == "Xabc");
    r = script::xOf("hello");
    script::xReplaceOnce(r, script::xOf("zz"), script::xOf("X"), 0);
    CHECK(r.text == "hello");
    // removeTag: the tag up to its '>' goes, other tags stay
    script::XStr t = script::xOf("a<b>c<i>d");
    script::xRemoveTag(t, script::xOf("b"));
    CHECK(t.text == "ac<i>d");
}

TEST_CASE("port-rikn: bicubicTap N 0x100bf410 sums a, b, then c, then d (the listing's FADDP order)") {
    // values where the association changes the double result: 1e16 + 1 - 1e16
    const float w[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const float a[4] = {1e16f, 1e16f, 1e16f, 1e16f}, b[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const float c[4] = {-1e16f, -1e16f, -1e16f, -1e16f}, d[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    float out[4];
    gfx::bicubicTap(w, a, b, c, d, out);
    double s = ((double)1e16f + 1.0) + (double)-1e16f;
    s = s + 1.0;
    for (float o : out) CHECK(o == (float)s);
}

TEST_CASE("port-rikn: the bicubic helpers N 0x100bf4d0 / 0x100bfb80 / 0x100bfc70") {
    CHECK(gfx::bicubicIndex(4, 3, -2, 1) == 16);
    CHECK(gfx::bicubicIndex(4, 3, 9, 9) == (size_t)(4 * 2 + 3) * 4);
    CHECK(gfx::bicubicIndex(4, 3, 1, -5) == 4);
    const uint16_t px[1] = {(uint16_t)(31 << 11 | 63 << 5 | 31)};
    const uint8_t al[1] = {255};
    float f[4];
    gfx::bicubicPixel565(1, 1, px, nullptr, 5, 5, f);
    CHECK(f[0] == 1.0f);
    CHECK(f[2] == 1.0f);
    CHECK(f[3] == 1.0f);
    // t = 0 gives the pixel back: red is c2 unscaled (1), blue 31 * c2 * c0 (31), green 63
    uint16_t o = 0;
    uint8_t oa = 0;
    gfx::bicubicSample565(1, 1, px, al, 0, 0, 0.0f, 0.0f, &o, &oa);
    CHECK(o == (uint16_t)(1 << 11 | 63 << 5 | 31));
    CHECK(oa == 255);
    float w[4];
    gfx::bicubicWeights(0.0f, w);
    CHECK(w[0] == 0.0f);
    CHECK(w[1] == 1.0f);
    CHECK(w[2] == 0.0f);
    CHECK(w[3] == 0.0f);
}

TEST_CASE("port-rikn: the DirectX SDK wave helpers N 0x100ef510 .. 0x100eff80 on the refusing mmio") {
    uintptr_t h = 7;
    uint8_t* wfx = (uint8_t*)1;
    engine::MmChunk riff;
    CHECK(engine::waveOpenFile("x.wav", &h, &wfx, &riff) == 0xe100);
    CHECK(h == 0);
    CHECK(wfx == nullptr);
    uint32_t size = 5;
    uint8_t* data = (uint8_t*)1;
    CHECK(engine::waveLoadFile("x.wav", &size, &wfx, &data) == 0xe100);
    CHECK(size == 0);
    CHECK(data == nullptr);
    // WaveWriteFile: the byte at pchNext stored and incremented, the pointer never moves
    uint8_t buf[4] = {0, 0, 0, 0};
    engine::MmInfo info;
    info.next = buf;
    info.endWrite = buf + 4;
    const uint8_t src[3] = {10, 20, 30};
    uint32_t wrote = 0;
    engine::MmChunk ck;
    CHECK(engine::waveWriteFile(1, 3, src, &ck, &wrote, &info) == 0);
    CHECK(wrote == 3);
    CHECK(buf[0] == 31);
    CHECK(buf[1] == 0);
    CHECK(info.next == buf);
    uintptr_t none = 0;
    CHECK(engine::waveCloseWriteFile(&none, &ck, &riff, &info, 0) == 0);
}

TEST_CASE("port-rikn: CFile::getBigFileIfc / getBigFileHandle N 0x100f60c0 / 0x100f60a0") {
    CHECK(engine::getBigFileIfc() == nullptr);
    CHECK(engine::getBigFileHandle() == nullptr);
}
