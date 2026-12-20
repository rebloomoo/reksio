// nemo.exe's launcher side: cursors from its resources, the window procedure's double click,
// WM_ACTIVATEAPP, the command line switches and the title
#include <doctest.h>

#include "audio/mixer.h"
#include "engine/engine.h"
#include "formats/cursor.h"
#include "formats/peres.h"
#include "platform/cursor.h"
#include "platform/launcher.h"
#include "platform/vfs.h"

#include <filesystem>
#include <map>
#include <fstream>
#include <sstream>

using namespace bloomoo;

namespace {

void put16(std::string& s, uint16_t v) {
    s += (char)(v & 0xff);
    s += (char)(v >> 8);
}
void put32(std::string& s, uint32_t v) {
    for (int i = 0; i < 4; i++) s += (char)(v >> (8 * i));
}

// a RT_CURSOR body: LOCALHEADER hotspot, BITMAPINFOHEADER (height doubled), colour table,
// xor rows and and rows, both bottom-up
std::string cursorRes(int hx, int hy, int w, int h, int bpp, const std::vector<uint32_t>& pal,
                      const std::string& xorBits, const std::string& andBits) {
    std::string s;
    put16(s, (uint16_t)hx);
    put16(s, (uint16_t)hy);
    put32(s, 40);
    put32(s, (uint32_t)w);
    put32(s, (uint32_t)(h * 2));
    put16(s, 1);
    put16(s, (uint16_t)bpp);
    put32(s, 0);
    put32(s, 0);
    put32(s, 0);
    put32(s, 0);
    put32(s, (uint32_t)pal.size());
    put32(s, 0);
    for (uint32_t c : pal) put32(s, c);
    return s + xorBits + andBits;
}

const uint8_t* px(const formats::CursorImage& c, int x, int y) { return &c.rgba[((size_t)y * c.w + x) * 4]; }

struct Listener : engine::MouseListener {
    std::string log;
    bool onClick(int b, int x, int y) override {
        log += "c" + std::to_string(x);
        return false;
    }
    bool onDblClick(int x, int y) override {
        log += "d" + std::to_string(x);
        return false;
    }
};

std::string slurp(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

}

TEST_CASE("cursor resource 1 bpp: and 0 xor 0 black, 0/1 white, 1/0 clear, 1/1 (invert) black") {
    // 8x2, a row is 4 bytes for both masks; the bottom row comes first
    std::string xr, ar;
    // bottom row (y = 1): xor 0xf0, and 0x0f
    xr += std::string("\xf0\0\0\0", 4);
    ar += std::string("\x0f\0\0\0", 4);
    // top row (y = 0): xor 0x33, and 0x55
    std::string top = std::string("\x33\0\0\0", 4), topA = std::string("\x55\0\0\0", 4);
    std::string res = cursorRes(3, 1, 8, 2, 1, {0x000000, 0xffffff}, xr + top, ar + topA);
    auto c = formats::decodeCursorResource((const uint8_t*)res.data(), res.size());
    REQUIRE(c);
    CHECK(c->w == 8);
    CHECK(c->h == 2);
    CHECK(c->hotX == 3);
    CHECK(c->hotY == 1);
    // top row: xor 00110011, and 01010101
    // x0: a0 x0 black, x1: a1 x0 clear, x2: a0 x1 white, x3: a1 x1 invert
    CHECK(px(*c, 0, 0)[3] == 255);
    CHECK(px(*c, 0, 0)[0] == 0);
    CHECK(px(*c, 1, 0)[3] == 0);
    CHECK(px(*c, 2, 0)[0] == 255);
    CHECK(px(*c, 2, 0)[3] == 255);
    CHECK(px(*c, 3, 0)[0] == 0);
    CHECK(px(*c, 3, 0)[3] == 255);
    // bottom row: xor 11110000, and 00001111: white x4 then clear x4
    for (int x = 0; x < 4; x++) CHECK(px(*c, x, 1)[1] == 255);
    for (int x = 4; x < 8; x++) CHECK(px(*c, x, 1)[3] == 0);
}

TEST_CASE("cursor resource 4 / 8 / 32 bpp") {
    // 2x1 at 4 bpp: indices 1 and 2, high nibble first
    {
        std::string res = cursorRes(0, 0, 2, 1, 4, {0, 0x0000ff, 0x00ff00}, std::string("\x12\0\0\0", 4),
                                    std::string("\0\0\0\0", 4));
        auto c = formats::decodeCursorResource((const uint8_t*)res.data(), res.size());
        REQUIRE(c);
        CHECK(px(*c, 0, 0)[2] == 255);  // 0x0000ff is blue in a RGBQUAD
        CHECK(px(*c, 1, 0)[1] == 255);
    }
    // 1x1 at 8 bpp, index 1 red, the mask clear
    {
        std::string res = cursorRes(0, 0, 1, 1, 8, {0, 0xff0000}, std::string("\x01\0\0\0", 4),
                                    std::string("\0\0\0\0", 4));
        auto c = formats::decodeCursorResource((const uint8_t*)res.data(), res.size());
        REQUIRE(c);
        CHECK(px(*c, 0, 0)[0] == 255);
        CHECK(px(*c, 0, 0)[3] == 255);
    }
    // 32 bpp with alpha: the mask is not used
    {
        std::string bgra = std::string("\x10\x20\x30\x80", 4);
        std::string res = cursorRes(0, 0, 1, 1, 32, {}, bgra, std::string("\x80\0\0\0", 4));
        auto c = formats::decodeCursorResource((const uint8_t*)res.data(), res.size());
        REQUIRE(c);
        CHECK(px(*c, 0, 0)[0] == 0x30);
        CHECK(px(*c, 0, 0)[2] == 0x10);
        CHECK(px(*c, 0, 0)[3] == 0x80);
    }
    // compressed or odd heights are refused
    std::string bad = cursorRes(0, 0, 1, 1, 8, {0}, std::string(4, '\0'), std::string(4, '\0'));
    bad[4 + 16] = 1;  // biCompression
    CHECK(!formats::decodeCursorResource((const uint8_t*)bad.data(), bad.size()));
}

TEST_CASE("cursors.dat round trip, and the handle -> group id map of the window") {
    formats::CursorImage a;
    a.id = 104;
    a.w = 2;
    a.h = 1;
    a.hotX = 1;
    a.rgba = {1, 2, 3, 4, 5, 6, 7, 8};
    auto back = formats::unpackCursors(formats::packCursors({a}));
    REQUIRE(back.size() == 1);
    CHECK(back[0].id == 104);
    CHECK(back[0].hotX == 1);
    CHECK(back[0].rgba == a.rgba);
    CHECK(formats::unpackCursors("nope").empty());
    // FUN_00407380: 103 -> +0x5c active, 105 -> +0x60 wait, 104 -> the ctor's +0x58 main
    CHECK(platform::CursorSet::groupFor(engine::CursorMain) == 104);
    CHECK(platform::CursorSet::groupFor(engine::CursorActive) == 103);
    CHECK(platform::CursorSet::groupFor(engine::CursorWait) == 105);
    platform::CursorSet s;
    s.setImages({a});
    CHECK(s.has(104));
    CHECK(!s.has(103));
    // a whole factor, at most 128 pixels wide
    CHECK(platform::cursorFactor(0.4f, 32) == 1);
    CHECK(platform::cursorFactor(2.6f, 32) == 3);
    CHECK(platform::cursorFactor(9.0f, 32) == 4);
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("nemo.exe cursors: four 32x32 monochrome groups, all with the hotspot at 0,0") {
    std::string exe = slurp(std::string(BLOOMOO_GAME_DIR) + "/nemo.exe");
    if (exe.empty()) return;
    // the resource helper: RT_CURSOR 1..4 of 308 bytes, the groups 103 104 105 217
    auto raw = formats::peResources(exe, 1);
    CHECK(raw.size() == 4);
    for (auto& [id, d] : raw) CHECK(d.size() == 308);
    CHECK(formats::peResource(exe, 12, 217));
    CHECK(!formats::peResource(exe, 12, 218));
    CHECK(formats::peResources("MZ", 1).empty());
    auto cs = formats::loadPeCursors(exe);
    REQUIRE(cs.size() == 4);
    std::map<int, const formats::CursorImage*> by;
    for (auto& c : cs) by[c.id] = &c;
    for (int id : {103, 104, 105, 217}) {
        REQUIRE(by.count(id));
        CHECK(by[id]->w == 32);
        CHECK(by[id]->h == 32);
        CHECK(by[id]->hotX == 0);
        CHECK(by[id]->hotY == 0);
    }
    // 104 (RT_CURSOR 2): the arrow, black outline, white inside
    const auto& arrow = *by[104];
    CHECK(px(arrow, 0, 0)[3] == 255);
    CHECK(px(arrow, 0, 0)[0] == 0);
    CHECK(px(arrow, 1, 0)[3] == 0);
    CHECK(px(arrow, 1, 2)[0] == 255);
    CHECK(px(arrow, 31, 31)[3] == 0);
    // 105 (RT_CURSOR 1): the hourglass, a black bar of 18 on top
    for (int x = 0; x < 18; x++) CHECK(px(*by[105], x, 0)[3] == 255);
    CHECK(px(*by[105], 18, 0)[3] == 0);
    // 217 (RT_CURSOR 4) is empty, and nothing loads it
    bool any = false;
    for (int i = 3; i < 32 * 32 * 4; i += 4) any |= by[217]->rgba[i] != 0;
    CHECK(!any);
}
#endif

TEST_CASE("double click: CS_DBLCLKS turns the second press of a pair into WM_LBUTTONDBLCLK") {
    CHECK(!platform::isLButtonDblClk(0, 1));
    CHECK(platform::isLButtonDblClk(0, 2));
    CHECK(!platform::isLButtonDblClk(0, 3));
    CHECK(platform::isLButtonDblClk(0, 4));
    // 0x206 / 0x209 are left to DefWindowProc
    CHECK(!platform::isLButtonDblClk(1, 2));
    CHECK(!platform::isLButtonDblClk(2, 2));
}

TEST_CASE("double click: the window procedure's OnLButtonDblClk before the pass that flushes the press") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    auto& in = eng.input();
    Listener l;
    in.addMouseListener(&l, 5);
    in.mouseMoved(7, 7);
    in.mouseButton(0, true);
    in.postLButtonDblClk(7, 7);
    // nothing reaches the listeners before the next pass
    CHECK(l.log == "");
    // Runtime::frame: dispatch, then CWindow::Tick's flush
    in.dispatchMessages();
    in.flush(eng.canvas());
    CHECK(l.log == "d7c7");
    // delivered once
    in.dispatchMessages();
    CHECK(l.log == "d7c7");
    // MOUSE^DISABLE (+0x2a): OnLButtonDblClk 0x10101640 returns at once
    in.mouseEnabled = false;
    in.postLButtonDblClk(3, 3);
    in.dispatchMessages();
    CHECK(l.log == "d7c7");
    in.mouseEnabled = true;
    // not active (+0xc4 == 0): the window procedure does not pass it on
    in.onActivateApp(false);
    in.postLButtonDblClk(4, 4);
    in.dispatchMessages();
    CHECK(l.log == "d7c7");
    in.removeMouseListener(&l);
}

TEST_CASE("the loop's sleep: the game options box at 8 ms, never the background's 100 on top (9 fps in the esc box)") {
    // the box up holds the game as an inactive window does: 8 ms a frame, not 108
    CHECK(platform::loopSleepMs(true, 0, true) == 8);
    CHECK(platform::loopSleepMs(true, 0, false) == 8);
    // behind another window: nemo.exe's Sleep(100)
    CHECK(platform::loopSleepMs(false, 0, true) == platform::kInactiveSleepMs);
    CHECK(platform::loopSleepMs(false, 0, false) == 0);
    // BLOOMOO_FRAMEMS (checks): its frame over the background's sleep, the box's 8 ms before it as ever
    CHECK(platform::loopSleepMs(false, 16, true) == 16);
    CHECK(platform::loopSleepMs(true, 16, true) == 24);
}

TEST_CASE("WM_ACTIVATEAPP: OnActivateApp 0x10101b20 releases the clip rect and puts it back") {
    engine::ManualClock clk;
    engine::Engine eng(&clk);
    auto& in = eng.input();
    CHECK(in.appActive);  // nemo.exe calls OnActivateApp(TRUE) after the ctor
    in.setClipRect({10, 10, 100, 100});
    CHECK(in.clipOn);
    // off: CMC_Mouse::reset(false), the statics kept
    CHECK(in.onActivateApp(false) == 0);
    CHECK(!in.appActive);
    CHECK(!in.clipOn);
    CHECK(in.mouseClip.x1 == 100);
    // the same state again does nothing
    in.clipCursor(&in.mouseClip);
    in.onActivateApp(false);
    CHECK(in.clipOn);
    in.clipCursor(nullptr);
    // on: CMC_Mouse::restore
    in.onActivateApp(true);
    CHECK(in.clipOn);
    CHECK(in.clip.x0 == 10);
    // SETCLIPRECT(0,0,0,0) is reset(true): nothing to restore afterwards
    in.mouseReset(true);
    in.onActivateApp(false);
    in.onActivateApp(true);
    CHECK(!in.clipOn);
    // restore with an empty width or height: ClipCursor(NULL)
    in.mouseClip = {5, 5, 5, 50};
    in.clipCursor(&in.mouseClip);
    in.mouseRestore();
    CHECK(!in.clipOn);
}

TEST_CASE("sound focus: buffers without DSBCAPS_GLOBALFOCUS go quiet but keep playing") {
    audio::Mixer m;
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 44100;
    p->samples.assign(8, 1000);
    int id = m.play(p, 0, 0, false);
    m.setMuted(true);
    int16_t out[8];
    m.mix(out, 4);
    for (int16_t s : out) CHECK(s == 0);
    CHECK(m.position(id) == 4);
    m.setMuted(false);
    m.mix(out, 2);
    CHECK(out[0] == 1000);
}

TEST_CASE("command line: CCommandLine6::findToken 0x100181c0, '-' or '/' and the exact name") {
    using platform::hasToken;
    CHECK(hasToken({"-window"}, "window"));
    CHECK(hasToken({"x", "/window"}, "window"));
    CHECK(!hasToken({"window"}, "window"));
    CHECK(!hasToken({"-Window"}, "window"));
    CHECK(!hasToken({"--window"}, "window"));
    auto o = platform::launchOptions({"-window", "/noframe"});
    CHECK(o.window);
    CHECK(o.noFrame);
    CHECK(o.w == 800);
    CHECK(o.h == 600);
    auto d = platform::launchOptions({"--data", "x"});
    CHECK(!d.window);
    CHECK(!d.noFrame);
    // windowed unless asked (owner's choice, the exe would go fullscreen here)
    CHECK(!d.fullscreen);
    CHECK(platform::launchOptions({"-fullscreen"}).fullscreen);
    CHECK(!platform::launchOptions({"-fullscreen", "-window"}).fullscreen);
}

#ifdef BLOOMOO_GAME_DIR
TEST_CASE("title: Bloomoo.ini [MAIN] TITLE, AidemMedia when unset") {
    if (!std::filesystem::exists(std::string(BLOOMOO_GAME_DIR) + "/bloomoo.ini")) return;
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    CHECK(platform::windowTitle() == "Aidem Media");
}
#endif
