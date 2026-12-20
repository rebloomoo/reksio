// provenance audit of the canvas, the blitters and the sound buffer model, each case built
// from the decompiled branches
#include <doctest.h>

#include "audio/mixer.h"
#include "audio/pcm.h"
#include "engine/game.h"
#include "engine/music.h"
#include "engine/sound.h"
#include "engine/timers.h"
#include "gfx/canvas.h"
#include "objects/behaviour.h"

#include <cstdlib>

using namespace bloomoo;

namespace {

struct Box : gfx::Drawable {
    int x = 0, y = 0, w = 1, h = 1;
    uint16_t c = 1;
    bool vis = true;
    std::vector<uint8_t> alpha;  // w*h, empty: none
    bool isVisible() const override { return vis; }
    void setVisible(bool v) override { vis = v; }
    gfx::Rect boundingBox() const override { return {x, y, x + w, y + h}; }
    void draw(gfx::Surface& d) override { drawAt(d, x, y); }
    void drawAt(gfx::Surface& d, int px, int py) override {
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++)
                if (px + i >= 0 && py + j >= 0 && px + i < d.w && py + j < d.h) d.px[(size_t)(py + j) * d.w + px + i] = c;
    }
    bool hasAlpha() const override { return !alpha.empty(); }
    uint8_t alphaAt(int sx, int sy) const override { return alpha[(size_t)(sy - y) * w + (sx - x)]; }
};

// a w x h bitmap whose pixel is 100 + y * 10 + x
formats::Bitmap numbered(int w, int h) {
    formats::Bitmap b;
    b.w = w;
    b.h = h;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) b.px.push_back((uint16_t)(100 + y * 10 + x));
    return b;
}

gfx::Surface screenOf(const gfx::Canvas& c, uint16_t fill = 7) {
    gfx::Surface s;
    s.resize(c.width, c.height);
    s.fill(fill);
    return s;
}

struct StrictScope {
    bool was = objects::strictMode();
    explicit StrictScope(bool on) { objects::strictMode() = on; }
    ~StrictScope() { objects::strictMode() = was; }
};

struct ManualClock : engine::Clock {
    uint32_t t = 1000;
    uint32_t now() const override { return t; }
};

// one second of a constant mono tone at the mixer's rate
std::shared_ptr<audio::Pcm> tone(int16_t v = 10000, int rate = 44100) {
    auto p = std::make_shared<audio::Pcm>();
    p->rate = rate;
    p->channels = 1;
    p->samples.assign((size_t)rate, v);
    return p;
}

int16_t firstSample(audio::Mixer& m) {
    int16_t out[8] = {};
    m.mix(out, 4);
    return out[0];
}

}  // namespace

// ---- CRefreshScreen list --------------------------------------------------------------

TEST_CASE("colorChannelFilter masks with the dll's masks and keeps alpha") {
    formats::Bitmap b;
    b.w = 2; b.h = 1;
    b.px = {0xffff, 0x1234};
    b.alpha = {7, 9};
    formats::Bitmap r = gfx::colorChannelFilter(b, "R");
    CHECK(r.px[0] == 0xf800);
    CHECK(r.px[1] == 0x1000);
    CHECK(r.alpha == b.alpha);
    // 0x7c0, not 0x7e0: green's low bit goes
    CHECK(gfx::colorChannelFilter(b, "G").px[0] == 0x07c0);
    CHECK(gfx::colorChannelFilter(b, "B").px[0] == 0x001f);
    CHECK(gfx::colorChannelFilter(b, "RGB").px[0] == 0xffdf);
    CHECK(gfx::colorChannelFilter(b, "").px[0] == 0);
}

TEST_CASE("prov render: CValidationQuene::add puts a new entry after its equals (0x10001eb0, compare 0x100cb960)") {
    gfx::Canvas c;
    Box a, b, d, e;
    c.put(&a, 5);
    c.put(&b, 1);
    c.put(&d, 5);
    c.put(&e, 3);
    c.put(&a, 0);  // already there: ignored, priority kept
    REQUIRE(c.items().size() == 4);
    CHECK(c.items()[0].d == &b);
    CHECK(c.items()[1].d == &e);
    CHECK(c.items()[2].d == &a);
    CHECK(c.items()[3].d == &d);
    c.setPriority(&a, 5);  // SetPriority 0x10004444: removed and added again, behind d
    CHECK(c.items()[3].d == &a);
    c.setPriority(nullptr, 1);
    Box z;
    c.setPriority(&z, 1);  // not on the canvas: nothing
    CHECK(!c.contains(&z));
    CHECK(c.priority(&z) == -1);
    c.remove(&e);
    CHECK(c.items().size() == 3);
    c.remove(nullptr);
}

TEST_CASE("prov render: getGraphicsAt window, visibility, alpha and ties (0x10004624 body 0x100cc190)") {
    gfx::Canvas c;
    Box lo, hi1, hi2;
    lo.w = hi1.w = hi2.w = 4;
    lo.h = hi1.h = hi2.h = 4;
    c.put(&lo, 1);
    c.put(&hi1, 7);
    c.put(&hi2, 7);
    CHECK(c.graphicsAt(1, 1, false, -1, -1, false) == &hi2);  // >= keeps the last of equals
    CHECK(c.graphicsAt(4, 1, false, -1, -1, false) == nullptr);  // x1 is outside (IsInRect)
    CHECK(c.graphicsAt(1, 1, false, -1, 6, false) == &lo);
    CHECK(c.graphicsAt(1, 1, false, 8, -1, false) == nullptr);
    CHECK(c.graphicsAt(1, 1, false, -5, -5, false) == &hi2);  // any negative bound is open
    hi2.vis = false;
    CHECK(c.graphicsAt(1, 1, false, -1, -1, false) == &hi2);
    CHECK(c.graphicsAt(1, 1, true, -1, -1, false) == &hi1);
    hi1.alpha.assign(16, 0);
    hi1.alpha[5] = 1;
    CHECK(c.graphicsAt(0, 0, true, -1, -1, false) == &lo);
    CHECK(c.graphicsAt(1, 1, true, -1, -1, false) == &hi1);
    CHECK(c.graphicsAt(0, 0, true, -1, -1, true) == &hi1);
    // a priority below -1 never wins against the -1 start
    gfx::Canvas n;
    Box m;
    n.put(&m, -2);
    CHECK(n.graphicsAt(0, 0, false, -1, -1, false) == nullptr);
}

TEST_CASE("riu CRefreshScreen::getGraphicsAt 0x1008c640: IsInRect 0x10089b10 -> 0x10089ae0 takes the right and bottom edges") {
    // riu S53_0_PLAT1's ANIMOPOTWORY GADA_1: GETGRAPHICSAT(ANIMOPIOTRUS^GETCENTERX(), [GETCENTERY()+5], TRUE, 50, 50,
    // TRUE) found ANIMOZASLONA_6 with the point on its bottom edge (y 131, the box 43..131) in the dll
    gfx::Canvas c;
    Box z;
    z.x = 600;
    z.y = 43;
    z.w = 120;
    z.h = 88;
    c.put(&z, 50);
    CHECK(c.graphicsAt(675, 131, true, 50, 50, true) == nullptr);  // the other games' JGE: the edge is outside
    const engine::GameProfile* was = engine::swapGame(&engine::gameRiu);
    CHECK(c.graphicsAt(675, 131, true, 50, 50, true) == &z);
    CHECK(c.graphicsAt(720, 43, true, 50, 50, true) == &z);
    CHECK(c.graphicsAt(721, 43, true, 50, 50, true) == nullptr);
    CHECK(c.graphicsAt(675, 132, true, 50, 50, true) == nullptr);
    CHECK(c.graphicsAt(599, 43, true, 50, 50, true) == nullptr);
    engine::swapGame(was);
}

// ---- background -----------------------------------------------------------------------

TEST_CASE("prov render: an image background is drawn at its file position into its own surface (0x1000523b)") {
    gfx::Canvas c;
    c.width = 4;
    c.height = 4;
    auto b = numbered(3, 3);
    c.setBackground(b, 1, 2);
    CHECK(c.backgroundX() == 0);
    CHECK(c.backgroundY() == 0);
    gfx::Surface* s = c.background();
    REQUIRE(s);
    REQUIRE(s->w == 3);
    REQUIRE(s->h == 3);
    CHECK(s->px[0] == 0);                // above / left of the image: a new surface
    CHECK(s->px[2 * 3 + 1] == b.px[0]);  // the image's top left at 1,2
    CHECK(s->px[2 * 3 + 2] == b.px[1]);
    CHECK(s->px[1 * 3 + 2] == 0);
}

TEST_CASE("prov render: a graphics object background is a snapshot, the object still draws itself (0x1000523b)") {
    gfx::Canvas c;
    c.width = 4;
    c.height = 2;
    Box o;
    o.w = 4;
    o.h = 2;
    o.c = 9;
    c.put(&o, 0);
    c.setBackgroundObject(&o);
    o.c = 5;
    o.x = 2;  // moved and recoloured after the snapshot
    auto s = screenOf(c);
    c.render(s);
    CHECK(s.px == std::vector<uint16_t>{9, 9, 5, 5, 9, 9, 5, 5});
}

TEST_CASE("prov render: a blank background is CColor(7,7,7) over the screen in mode 0 (0x10004291)") {
    gfx::Canvas c;
    c.width = 3;
    c.height = 2;
    c.blankBackground();
    CHECK(c.scrollMode() == 0);
    auto s = screenOf(c);
    c.render(s);
    for (auto p : s.px) CHECK(p == 0x0020);
}

TEST_CASE("prov render: no background keeps the mode and the last frame; SETBKGPOS without one is ignored") {
    gfx::Canvas c;
    c.width = 2;
    c.height = 2;
    c.setBackground(numbered(5, 2));
    CHECK(c.scrollMode() == 1);  // same height
    c.clearBackground();
    CHECK(c.scrollMode() == 1);  // SetBackground(null) leaves +0x20 alone
    c.setBackgroundPos(5, 5);    // the dll calls through a null background here
    c.moveBackground(1, 1);
    CHECK(c.backgroundX() == 0);
    CHECK(c.backgroundY() == 0);
    auto s = screenOf(c, 3);
    c.render(s);
    for (auto p : s.px) CHECK(p == 3);
}

TEST_CASE("prov render: Redraw takes the position modulo the size, writes it back, then upgrades mode 0 (0x100049d0)") {
    gfx::Canvas c;
    c.width = 4;
    c.height = 4;
    c.setBackground(numbered(6, 2));  // neither size matches: mode 0
    REQUIRE(c.scrollMode() == 0);
    c.setBackgroundPos(6, 0);  // 6 % 6 == 0: stays mode 0
    auto s = screenOf(c);
    c.render(s);
    CHECK(c.backgroundX() == 0);
    CHECK(c.scrollMode() == 0);
    c.setBackgroundPos(-1, -5);
    c.render(s);
    CHECK(c.backgroundX() == 5);
    CHECK(c.backgroundY() == 1);
    CHECK(c.scrollMode() == 1);  // x first
}

TEST_CASE("prov render: a background smaller than the screen is centred by Blt (0x1000196a)") {
    gfx::Canvas c;
    c.width = 4;
    c.height = 4;
    auto b = numbered(2, 2);
    c.setBackground(b);
    REQUIRE(c.scrollMode() == 0);
    auto s = screenOf(c);
    c.render(s);
    CHECK(s.px[0] == 7);
    CHECK(s.px[1 * 4 + 1] == b.px[0]);
    CHECK(s.px[1 * 4 + 2] == b.px[1]);
    CHECK(s.px[2 * 4 + 1] == b.px[2]);
    CHECK(s.px[3 * 4 + 3] == 7);
}

TEST_CASE("prov render: mode 1 wrap, the wrapped part ignores the y offset (0x100ca564)") {
    gfx::Canvas c;
    c.width = 2;
    c.height = 2;
    auto b = numbered(4, 2);
    c.setBackground(b);
    REQUIRE(c.scrollMode() == 1);
    c.setBackgroundPos(3, 1);
    auto s = screenOf(c);
    c.render(s);
    CHECK(s.px[0] == b.px[1 * 4 + 3]);  // first part: rows from py, drawn at the region top
    CHECK(s.px[1] == b.px[0 * 4 + 0]);  // second part: the region itself, no py
    CHECK(s.px[2] == 7);                // the first part's bottom strip is not drawn
    CHECK(s.px[3] == b.px[1 * 4 + 0]);
}

TEST_CASE("prov render: mode 2 wrap blits the rest at the wrapped y (0x100ca83d)") {
    gfx::Canvas c;
    c.width = 2;
    c.height = 2;
    auto b = numbered(2, 3);
    c.setBackground(b);
    REQUIRE(c.scrollMode() == 2);  // same width
    c.setBackgroundPos(0, 2);
    auto s = screenOf(c);
    c.render(s);
    CHECK(s.px[0] == b.px[2 * 2 + 0]);
    CHECK(s.px[1] == b.px[2 * 2 + 1]);
    CHECK(s.px[2] == b.px[0]);
    CHECK(s.px[3] == b.px[1]);
}

TEST_CASE("prov render: mode 3 x wrap only, the left part keeps rows from 0..sh (0x100cac12)") {
    gfx::Canvas c;
    c.width = 2;
    c.height = 2;
    auto b = numbered(3, 3);
    c.setBackground(b);
    REQUIRE(c.scrollMode() == 3);
    c.setBackgroundPos(2, 1);
    auto s = screenOf(c);
    c.render(s);
    CHECK(s.px[0] == b.px[1 * 3 + 2]);
    CHECK(s.px[1] == b.px[0 * 3 + 0]);
    CHECK(s.px[2] == 7);
    CHECK(s.px[3] == b.px[1 * 3 + 0]);
}

TEST_CASE("prov render: mode 3 wrapping both ways draws nothing, guards or not (0x100cad50, 0x100caf51)") {
    gfx::Canvas c;
    c.width = 2;
    c.height = 2;
    auto b = numbered(3, 3);
    c.setBackground(b);
    c.setBackgroundPos(2, 2);
    for (bool strict : {true, false}) {
        StrictScope st(strict);
        auto s = screenOf(c);
        c.render(s);
        CHECK(s.px == std::vector<uint16_t>{7, 7, 7, 7});
    }
}

namespace {
// CBackgroundManager::Redraw N 0x100ca340 / W 0x100ca3c0 (the same code) for one region: the
// background numbered(bw, bh) at (x, y), a screen of sw x sh, a destination of sw x dh
std::vector<uint16_t> redrawOnce(int sw, int sh, int bw, int bh, int x, int y, const gfx::Rect* region = nullptr,
                                 int dh = -1, int* mode = nullptr) {
    gfx::Canvas c;
    c.width = sw;
    c.height = sh;
    c.setBackground(numbered(bw, bh));
    c.setBackgroundPos(x, y);
    gfx::Surface s;
    s.resize(sw, dh < 0 ? sh : dh);
    s.fill(7);
    c.drawBackground(s, region);
    if (mode) *mode = c.scrollMode();
    return s.px;
}
using px = std::vector<uint16_t>;
}

TEST_CASE("prov render: Redraw, every mode and branch pixel by pixel (N 0x100ca340, W 0x100ca3c0)") {
    int mode = -1;
    // mode 0 (0x100cab38): {px, py, px + sw, py + sh} common with the region moved by the
    // position, blitted at the region's corner; the source is clipped to the bitmap
    gfx::Rect right{1, 0, 3, 2};
    CHECK(redrawOnce(3, 2, 2, 3, 0, 0, &right, -1, &mode) == px{7, 101, 7, 7, 111, 7});
    CHECK(mode == 0);
    // mode 0 with an offset turns into mode 1 first (0x100ca47e) and draws as mode 1: here
    // px 1 > bw - sw = -1, so the wrap path, whose second part repeats column 1
    CHECK(redrawOnce(3, 2, 2, 3, 1, 0, nullptr, -1, &mode) == px{101, 100, 101, 111, 110, 111});
    CHECK(mode == 1);
    // mode 1 (0x100ca564), no wrap: {px, 0, px + sw, sh}, so the y offset cuts the bottom
    CHECK(redrawOnce(2, 2, 4, 2, 1, 1, nullptr, -1, &mode) == px{111, 112, 7, 7});
    CHECK(mode == 1);
    // mode 1 wrap (0x100ca63c): {px, 0, bw, sh}, then {0, 0, px - bw + sw, sh} against the
    // region minus (bw - px, 0), drawn at its x0 + bw - px, the region's y0
    CHECK(redrawOnce(2, 2, 4, 2, 3, 1) == px{113, 100, 7, 110});
    // mode 2 (0x100ca83d), no wrap: {0, py, sw, py + sh}, the x offset cuts the right
    CHECK(redrawOnce(2, 2, 2, 4, 1, 1, nullptr, -1, &mode) == px{111, 7, 121, 7});
    CHECK(mode == 2);
    // mode 2 wrap (0x100ca928): {0, py, sw, bh}, then {0, 0, sw, py - bh + sh} at y0 + bh - py
    CHECK(redrawOnce(2, 2, 2, 4, 0, 3) == px{130, 131, 100, 101});
    // mode 3 (0x100cac12), no wrap
    CHECK(redrawOnce(2, 2, 4, 4, 1, 2, nullptr, -1, &mode) == px{121, 122, 131, 132});
    CHECK(mode == 3);
    // mode 3, x wrap only (0x100cad56)
    CHECK(redrawOnce(2, 2, 4, 4, 3, 1) == px{113, 100, 7, 110});
    // mode 3, y wrap only (0x100caf78)
    CHECK(redrawOnce(2, 2, 4, 4, 1, 3) == px{131, 7, 100, 101});
    // mode 3, both: nothing
    CHECK(redrawOnce(2, 2, 4, 4, 3, 3) == px{7, 7, 7, 7});
    // the y tests take the destination's Height (vtable 0xc8 at 0x100cac2f): a 2 x 3 destination
    // wraps at py 2 where the screen's height would not; the empty second part is skipped
    CHECK(redrawOnce(2, 2, 4, 4, 0, 2, nullptr, 3) == px{120, 121, 130, 131, 7, 7});
    // a negative position is wrapped into the size first (0x100ca424, 0x100ca42e)
    CHECK(redrawOnce(2, 2, 4, 4, -1, -2) == redrawOnce(2, 2, 4, 4, 3, 2));
}

TEST_CASE("prov render: a refresh region blits only its part (Redraw region list)") {
    gfx::Canvas c;
    c.width = 4;
    c.height = 2;
    auto b = numbered(4, 2);
    c.setBackground(b);
    auto s = screenOf(c);
    gfx::Rect r{1, 0, 3, 1};
    c.drawBackground(s, &r);
    CHECK(s.px == std::vector<uint16_t>{7, b.px[1], b.px[2], 7, 7, 7, 7, 7});
}

// ---- CSound4 buffer model -------------------------------------------------------------

TEST_CASE("prov sound: Load gives a new buffer at full volume, the stored volume stays (0x10003634)") {
    ManualClock clk;
    audio::Mixer m;
    engine::SoundPlayer p(clk, &m, nullptr);
    p.setData(tone());
    p.setVolume(-2000);
    p.play();
    CHECK(firstSample(m) == 1000);
    p.setData(tone());
    CHECK(p.volume() == -2000);
    CHECK(p.bufferVolume() == 0);
    p.play();
    CHECK(firstSample(m) == 10000);
}

TEST_CASE("prov sound: SetVolume outside -10000..0 leaves the buffer, the value is stored (DSERR_INVALIDPARAM)") {
    ManualClock clk;
    audio::Mixer m;
    engine::SoundPlayer p(clk, &m, nullptr);
    p.setData(tone());
    p.setVolume(-2000);
    p.setVolume(800);
    CHECK(p.volume() == 800);
    CHECK(p.bufferVolume() == -2000);
    p.play();
    CHECK(firstSample(m) == 1000);
}

TEST_CASE("prov sound: SetFrequency(0) is the file's rate again (DSBFREQUENCY_ORIGINAL)") {
    ManualClock clk;
    audio::Mixer m;
    engine::SoundPlayer p(clk, &m, nullptr);
    p.setData(tone());
    p.setFrequency(88200);
    p.play();  // voice 1
    p.setFrequency(0);
    int16_t out[20] = {};
    m.mix(out, 10);
    CHECK(m.position(1) == 10);
    CHECK(p.bufferFrequency() == 44100);
    p.setFrequency(50);  // below DSBFREQUENCY_MIN: refused
    CHECK(p.bufferFrequency() == 44100);
    CHECK(p.frequency() == 50);
}

TEST_CASE("prov sound: a new rate while playing changes the remaining length, not the elapsed part") {
    ManualClock clk;
    engine::SoundPlayer p(clk, nullptr, nullptr);
    p.setData(tone());  // 1000 ms
    p.play();
    clk.t += 500;
    p.setFrequency(88200);
    CHECK(p.isPlaying());
    clk.t += 240;
    CHECK(p.isPlaying());
    clk.t += 20;
    CHECK(!p.isPlaying());
}

TEST_CASE("prov sound: GetStatus plays to the last frame, not to the length in whole ms (IsPlaying N 0x100eda90, W 0x100edb10)") {
    // KRET_IN02.WAV: 231921 frames at 22050 Hz, 10517.96 ms. the cursor at 10517 ms is at frame
    // 231899, so the buffer still plays there (the original's WAV1 ONFINISHED in CUTSCENKI one pass
    // later than a cut down 10517 ms length said)
    ManualClock clk;
    engine::SoundManager mgr;
    engine::SoundPlayer p(clk, nullptr, &mgr);
    int finished = 0;
    p.notify = [&](int c) { finished += c == 3; };
    auto d = std::make_shared<audio::Pcm>();
    d->rate = 22050;
    d->samples.assign(231921, 0);
    p.setData(d);
    p.play();
    clk.t += 10517;
    CHECK(p.isPlaying());
    mgr.domodal();
    CHECK(finished == 0);
    clk.t += 1;
    CHECK(!p.isPlaying());
    mgr.domodal();
    CHECK(finished == 1);
}

TEST_CASE("prov sound: Load keeps the state, so a paused sound resumes into the new data (0x10003634)") {
    ManualClock clk;
    engine::SoundManager mgr;
    engine::SoundPlayer p(clk, nullptr, &mgr);
    std::vector<int> got;
    p.notify = [&](int c) { got.push_back(c); };
    p.setData(tone());
    p.play();
    clk.t += 100;
    p.pause();
    p.setData(tone());
    CHECK(p.isPaused());
    p.resume();
    CHECK(got == std::vector<int>{1, 4});
    CHECK(p.isPlaying());
}

TEST_CASE("prov sound: SetFileName defers the buffer to Play, a volume set before it is lost (0x10001b5e, 0x10005bf5)") {
    ManualClock clk;
    audio::Mixer m;
    engine::SoundPlayer p(clk, &m, nullptr);
    p.setFile(tone());
    CHECK(!p.hasBuffer());
    p.setVolume(-2000);
    p.play();
    CHECK(p.hasBuffer());
    CHECK(p.volume() == -2000);
    CHECK(firstSample(m) == 10000);
}

TEST_CASE("prov sound: FLUSHAFTERPLAYED releases the buffer when the finish is seen (OnWAVFinished 0x100064f1)") {
    ManualClock clk;
    engine::SoundManager mgr;
    engine::SoundPlayer p(clk, nullptr, &mgr);
    int finished = 0;
    p.notify = [&](int c) { finished += c == 3; };
    p.setFlushAfterPlayed(true);
    p.setData(tone());
    p.setVolume(-300);
    p.play();
    clk.t += 1001;
    mgr.domodal();
    CHECK(finished == 1);
    CHECK(!p.hasBuffer());
    p.play();  // loaded again, at full volume
    CHECK(p.hasBuffer());
    CHECK(p.bufferVolume() == 0);
}

TEST_CASE("prov sound: CSoundManager pause / resume reach the playing / paused ones (0x100057c7, 0x100014e7)") {
    ManualClock clk;
    engine::SoundManager mgr;
    engine::SoundPlayer a(clk, nullptr, &mgr), b(clk, nullptr, &mgr);
    a.setData(tone());
    b.setData(tone());
    a.play();
    mgr.pause();
    CHECK(a.isPaused());
    CHECK(!b.isPaused());
    mgr.resume();
    CHECK(!a.isPaused());
    CHECK(a.isPlaying());
    CHECK(!b.isPlaying());
}

TEST_CASE("prov sound: domodal finishes active sounds that are neither paused nor playing (0x10003f08)") {
    ManualClock clk;
    engine::SoundManager mgr;
    engine::SoundPlayer p(clk, nullptr, &mgr);
    int fin = 0;
    p.notify = [&](int c) { fin += c == 3; };
    p.setData(tone());
    mgr.domodal();
    CHECK(fin == 0);  // never played: not active
    p.play();
    p.pause();
    mgr.domodal();
    CHECK(fin == 0);  // paused
    p.stop(true);
    mgr.domodal();
    CHECK(fin == 1);
    mgr.domodal();
    CHECK(fin == 1);  // active dropped
}

// ---- CSndStream ---------------------------------------------------------------------

TEST_CASE("prov music: CSndStream::setVolume is refused outside -10000..0, getVolume reads the buffer (0x10002211)") {
    ManualClock clk;
    engine::MusicStream ms(tone(), clk, nullptr);
    REQUIRE(ms.opened());
    ms.setVolume(-500);
    ms.setVolume(100);
    CHECK(ms.volume() == -500);
    engine::MusicStream none(nullptr, clk, nullptr);
    none.setVolume(-500);  // no buffer
    CHECK(none.volume() == 0);
}

TEST_CASE("prov music: the strict fill reads the same ring when the file covers the buffer (0x100ed0c0)") {
    ManualClock clk;
    auto src = tone(1);
    src->samples.resize(src->samples.size() * 2);  // 2 s, longer than the 1.2 s buffer
    for (size_t i = 0; i < src->samples.size(); i++) src->samples[i] = (int16_t)(i * 7);
    engine::MusicStream guarded(src, clk, nullptr);
    std::vector<int16_t> want = guarded.ring();
    StrictScope st(true);
    engine::MusicStream strict(src, clk, nullptr);
    CHECK(strict.ring() == want);
    CHECK(strict.sourcePos() == guarded.sourcePos());
}

// ---- 565 blitters -----------------------------------------------------------------------

namespace {
// the mul table of __initialize_mul_array 0x10006073, built the way the dll builds it
const std::vector<int16_t>& mulTable() {
    static std::vector<int16_t> t = [] {
        std::vector<int16_t> v(0x20000);
        size_t i = 0;
        for (int16_t row = -0x100; row < 0x100; row++) {
            int16_t acc = 0;
            for (int a = 0; a < 0x100; a++) {
                v[i++] = acc;
                acc = (int16_t)(acc + row);
            }
        }
        return v;
    }();
    return t;
}
uint16_t lookup(unsigned s, unsigned d, unsigned a) {
    return (uint16_t)mulTable()[(size_t)(uint16_t)(s + 0x100 - d) * 0x100 + a];
}
// __copy_alpha16 0x10001249, one pixel, literally
uint16_t dllAlpha16(uint16_t d, uint16_t s, uint8_t a) {
    if (a == 0) return d;
    if (a == 0xff) return s;
    uint16_t b = (uint16_t)((uint16_t)(lookup(s & 0x1f, d & 0x1f, a) + (d & 0x1f) * 0x100) >> 8) + 1;
    if (b > 0x1f) b = 0x1f;
    uint16_t gd = (d & 0x7e0) >> 5;
    uint16_t g = (uint16_t)((uint16_t)(lookup((s & 0x7e0) >> 5, gd, a) + gd * 0x100) >> 8) + 1;
    if (g > 0x3f) g = 0x3f;
    uint16_t r = (uint16_t)((uint16_t)(lookup(s >> 11, d >> 11, a) + (d >> 11) * 0x100) >> 8) + 1;
    if (r > 0x1f) r = 0x1f;
    return (uint16_t)(r << 11 | (b & 0x1f) | (g & 0x3f) << 5);
}
// __copy_blend16 0x10005029, one pixel, literally
uint16_t dllBlend16(uint16_t d, uint16_t s, uint8_t a) {
    if (a == 0) return d;
    uint16_t gd = (d & 0x7e0) >> 5;
    uint16_t r = (uint16_t)((uint16_t)(lookup(s >> 11, d >> 11, a) + (d >> 11) * 0x100) >> 8);
    uint16_t b = (uint16_t)((uint16_t)(lookup(s & 0x1f, d & 0x1f, a) + (d & 0x1f) * 0x100) >> 8);
    uint16_t g = (uint16_t)((uint16_t)(lookup((s & 0x7e0) >> 5, gd, a) + gd * 0x100) >> 8);
    return (uint16_t)(r << 11 | (b & 0x1f) | (g & 0x3f) << 5);
}
}  // namespace

TEST_CASE("prov gfx: blendAlpha16 / blendOpacity16 match the table code of __copy_alpha16 / __copy_blend16") {
    uint32_t seed = 12345;
    auto rnd = [&] { return seed = seed * 1103515245u + 12345u, (seed >> 8) & 0xffff; };
    for (int i = 0; i < 20000; i++) {
        uint16_t d = (uint16_t)rnd(), s = (uint16_t)rnd();
        uint8_t a = (uint8_t)rnd();
        if (i < 256) a = (uint8_t)i;
        REQUIRE(gfx::blendAlpha16(d, s, a) == dllAlpha16(d, s, a));
        REQUIRE(gfx::blendOpacity16(d, s, a) == dllBlend16(d, s, a));
    }
}

TEST_CASE("prov gfx: blit picks copy / alpha / blend / alpha blend like CGraphicsObject::redraw 0x100be600") {
    formats::Bitmap b;
    b.w = 4;
    b.h = 1;
    b.px = {0xffff, 0x1234, 0xabcd, 0x0f0f};
    gfx::Surface s;
    s.resize(4, 1);
    s.fill(0x8410);
    gfx::blit(s, b, 0, 0, 0xff);  // __copy
    CHECK(s.px == b.px);
    b.alpha = {0, 0xff, 0x80, 0x01};
    s.fill(0x8410);
    gfx::blit(s, b, 0, 0, 0xff);  // __copy_alpha16
    for (int i = 0; i < 4; i++) CHECK(s.px[i] == dllAlpha16(0x8410, b.px[i], b.alpha[i]));
    s.fill(0x8410);
    gfx::blit(s, b, 0, 0, 0x90);  // __copy_alpha_blend16 0x10001db1: (alpha * opacity) >> 8
    for (int i = 0; i < 4; i++) CHECK(s.px[i] == dllBlend16(0x8410, b.px[i], (uint8_t)((b.alpha[i] * 0x90) >> 8)));
    b.alpha.clear();
    s.fill(0x8410);
    gfx::blit(s, b, 0, 0, 0x90);  // __copy_blend16
    for (int i = 0; i < 4; i++) CHECK(s.px[i] == dllBlend16(0x8410, b.px[i], 0x90));
    // clipped on every side: only the visible part is touched (redraw's visible rect)
    s.fill(1);
    gfx::blit(s, b, -2, 0, 0xff);
    CHECK(s.px == std::vector<uint16_t>{0xabcd, 0x0f0f, 1, 1});
    s.fill(1);
    gfx::blit(s, b, 3, 0, 0xff);
    CHECK(s.px == std::vector<uint16_t>{1, 1, 1, 0xffff});
    s.fill(1);
    gfx::blit(s, b, 0, 1, 0xff);
    CHECK(s.px == std::vector<uint16_t>{1, 1, 1, 1});
}

// ---- STATICFILTER ROTATE (FUN_100c06d0 and the filter records) ----------------------------

#include "engine/engine.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/misc.h"
#include "script/cnv.h"
#include "script/interp.h"

namespace {
formats::Bitmap bmpOf(int w, int h, std::vector<uint16_t> px, std::vector<uint8_t> alpha = {}) {
    formats::Bitmap b;
    b.w = w;
    b.h = h;
    b.px = std::move(px);
    b.alpha = std::move(alpha);
    return b;
}

// image 0: 2x1 at (5,5), image 1: 3x2 at (0,0); event A shows 0, B shows 1
std::shared_ptr<engine::AnnData> filterAnn() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    auto img = [&](int w, int h, int x, int y, std::vector<uint16_t> px) {
        formats::AnnImage im;
        im.w = w;
        im.h = h;
        im.x = x;
        im.y = y;
        im.packed.w = w;
        im.packed.h = h;
        for (uint16_t v : px) {
            im.packed.data.push_back((uint8_t)(v & 0xff));
            im.packed.data.push_back((uint8_t)(v >> 8));
        }
        d->file.images.push_back(im);
    };
    img(2, 1, 5, 5, {11, 22});
    img(3, 2, 0, 0, {1, 2, 3, 4, 5, 6});
    for (int i = 0; i < 2; i++) {
        formats::AnnEvent e;
        e.name = i ? "B" : "A";
        e.raw.assign(0x43, 0);
        e.raw[0x20] = 1;
        e.raw[0x36] = 0xff;
        e.imageIndex.push_back(i);
        e.frames.push_back({});
        d->file.events.push_back(e);
    }
    return d;
}

struct FilterEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    objects::Animo* an = nullptr;
    FilterEnv() {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        std::vector<std::string> lines = {"OBJECT=AN", "AN:TYPE=ANIMO", "OBJECT=F", "F:TYPE=STATICFILTER",
                                          "F:ACTION=ROTATE"};
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
        an = static_cast<objects::Animo*>(scene.getObject("AN"));
        REQUIRE(an);
        an->attach(filterAnn());
        run("AN^SETFRAME(\"A\",0)");
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
};
}  // namespace

TEST_CASE("prov gfx: the ROTATE filter at 0 degrees gives the image back (FUN_100c06d0)") {
    auto b = bmpOf(3, 2, {1, 2, 3, 4, 5, 6}, {255, 1, 2, 3, 4, 5});
    gfx::Rotated r = gfx::rotateFilter(b, 0, 0);
    CHECK(r.bmp.w == 3);
    CHECK(r.bmp.h == 2);
    CHECK(r.bmp.px == b.px);
    CHECK(r.bmp.alpha == b.alpha);
    CHECK(r.moveX == 0);
    CHECK(r.moveY == 0);
}

TEST_CASE("prov gfx: ROTATE 90 truncates the corner extent and the source position (FUN_100c06d0)") {
    // the dll's pi (-3.141582) leaves cos at about 5e-6: a 2x1 strip turns into 1x2, the
    // tiny negative y offsets truncate to 0, Move (1, -1) keeps the centre
    gfx::Rotated r = gfx::rotateFilter(bmpOf(2, 1, {11, 22}), 90, 0);
    REQUIRE(r.bmp.w == 1);
    REQUIRE(r.bmp.h == 2);
    CHECK(r.bmp.px == std::vector<uint16_t>{11, 22});
    CHECK(r.moveX == 1);
    CHECK(r.moveY == -1);
}

TEST_CASE("prov gfx: ROTATE leaves a source pixel of alpha 0 empty, SMOOTH 1 takes the 2x2 mean in place") {
    gfx::Rotated r = gfx::rotateFilter(bmpOf(2, 1, {11, 22}, {0, 200}), 0, 0);
    CHECK(r.bmp.px == std::vector<uint16_t>{0, 22});
    CHECK(r.bmp.alpha == std::vector<uint8_t>{0, 200});
    // 2x2: only the top left has all four neighbours
    uint16_t p0 = (31 << 11) | (63 << 5) | 31, p1 = (1 << 11) | (2 << 5) | 3, p2 = 0x0841, p3 = 0x1234;
    auto s = gfx::rotateFilter(bmpOf(2, 2, {p0, p1, p2, p3}, {255, 254, 3, 1}), 0, 1);
    unsigned blue = ((p0 & 31) + (p1 & 31) + (p2 & 31) + (p3 & 31)) >> 2;
    unsigned green = (((p0 >> 5) & 63) + ((p1 >> 5) & 63) + ((p2 >> 5) & 63) + ((p3 >> 5) & 63)) >> 2;
    unsigned red = ((p0 >> 11) + (p1 >> 11) + (p2 >> 11) + (p3 >> 11)) >> 2;
    CHECK(s.bmp.px[0] == (uint16_t)(red << 11 | green << 5 | blue));
    CHECK(s.bmp.px[1] == p1);
    CHECK(s.bmp.px[2] == p2);
    CHECK(s.bmp.alpha[0] == (255 + 254 + 3 + 1) >> 2);
    // SMOOTH is compared with 1
    auto t = gfx::rotateFilter(bmpOf(2, 2, {p0, p1, p2, p3}, {255, 254, 3, 1}), 0, 2);
    CHECK(t.bmp.px[0] == p0);
}

TEST_CASE("prov render: STATICFILTER ROTATE LINK rewrites the current frame image, UNLINK with CANUNDO restores it") {
    FilterEnv e;
    e.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    e.run("F^SETPROPERTY(\"ANGLE\",\"90\")");
    e.run("F^LINK(\"AN\")");
    CHECK(e.an->imageW(0) == 1);
    CHECK(e.an->imageH(0) == 2);
    CHECK(e.an->imageX(0) == 6);
    CHECK(e.an->imageY(0) == 4);
    auto bb = e.an->boundingBox();
    CHECK(bb.x1 - bb.x0 == 1);
    CHECK(bb.y1 - bb.y0 == 2);
    e.run("F^LINK(\"AN\")");  // already linked: nothing
    CHECK(e.an->imageW(0) == 1);
    e.run("F^UNLINK(\"AN\")");
    CHECK(e.an->imageW(0) == 2);
    CHECK(e.an->imageH(0) == 1);
    CHECK(e.an->imageX(0) == 5);
    CHECK(e.an->currentBitmap()->px == std::vector<uint16_t>{11, 22});
    // property names are case sensitive (operator== 0x100065b9)
    e.run("F^SETPROPERTY(\"angle\",\"0\")");
    e.run("F^LINK(\"AN\")");
    CHECK(e.an->imageW(0) == 1);
}

TEST_CASE("prov render: without CANUNDO the rotation stays and the next LINK turns it again") {
    FilterEnv e;
    e.run("F^SETPROPERTY(\"ANGLE\",\"90\")");
    e.run("F^LINK(\"AN\")");
    e.run("F^UNLINK(\"AN\")");
    CHECK(e.an->imageW(0) == 1);
    CHECK(e.an->imageH(0) == 2);
    e.run("F^LINK(\"AN\")");
    auto twice = gfx::rotateFilter(gfx::rotateFilter(bmpOf(2, 1, {11, 22}), 90, 0).bmp, 90, 0);
    CHECK(e.an->imageW(0) == twice.bmp.w);
    CHECK(e.an->imageH(0) == twice.bmp.h);
    CHECK(e.an->currentBitmap()->px == twice.bmp.px);
}

TEST_CASE("prov render: with CANUNDO a frame change restores the image left and rotates the new one (FUN_1008d410)") {
    FilterEnv e;
    e.run("F^SETPROPERTY(\"CANUNDO\",\"TRUE\")");
    e.run("F^SETPROPERTY(\"ANGLE\",\"90\")");
    e.run("F^LINK(\"AN\")");
    e.run("AN^SETFRAME(\"B\",0)");
    CHECK(e.an->imageW(0) == 2);  // restored
    CHECK(e.an->imageX(0) == 5);
    auto want = gfx::rotateFilter(bmpOf(3, 2, {1, 2, 3, 4, 5, 6}), 90, 0);
    CHECK(e.an->imageW(1) == want.bmp.w);
    CHECK(e.an->imageH(1) == want.bmp.h);
    CHECK(e.an->currentBitmap()->px == want.bmp.px);
    e.run("F^UNLINK(\"AN\")");
    CHECK(e.an->imageW(1) == 3);
    CHECK(e.an->imageH(1) == 2);
}

TEST_CASE("prov gfx: blit onto a surface with alpha is copyToCanvas 0x100018c5") {
    gfx::Surface s;
    s.resize(4, 1);
    s.fill(0x8410);
    s.alpha = {0, 0, 100, 250};
    // the source alpha: 0 skips, 255 copies, onto 0 copies with it, else blend and add up
    auto b = bmpOf(4, 1, {0x1111, 0x2222, 0x3333, 0x4444}, {0, 255, 50, 50});
    gfx::blit(s, b, 0, 0, 0xff);
    CHECK(s.px[0] == 0x8410);
    CHECK(s.alpha[0] == 0);
    CHECK(s.px[1] == 0x2222);
    CHECK(s.alpha[1] == 255);
    CHECK(s.px[2] == gfx::blendAlpha16(0x8410, 0x3333, 50));
    CHECK(s.alpha[2] == 150);
    CHECK(s.px[3] == gfx::blendAlpha16(0x8410, 0x4444, 50));
    CHECK(s.alpha[3] == 255);  // 250 + 50, held at 255
    // a source without alpha copies and makes the destination opaque
    s.alpha = {0, 0, 0, 0};
    gfx::blit(s, bmpOf(2, 1, {7, 8}), 1, 0, 0xff);
    CHECK(s.px[1] == 7);
    CHECK(s.alpha == std::vector<uint8_t>{0, 255, 255, 0});
    // with an opacity the blend path stays and the alpha is left alone
    gfx::blit(s, bmpOf(1, 1, {0xffff}), 0, 0, 0x80);
    CHECK(s.alpha[0] == 0);
    CHECK(s.px[0] == gfx::blendOpacity16(0x8410, 0xffff, 0x80));
}
