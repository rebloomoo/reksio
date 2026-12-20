// the rle alpha streams risp and riu keep for frames of compression 4 (GameProfile::annRleAlpha): the coder with
// the byte past its buffer, the streams through assetpack's webp copy (BWA3 notes), and what the dll's readers of
// the copied alpha pointer see in strict mode: the collision walk (risp 0x100135e0, riu 0x10014320), GetPixel
// (risp 0x10020cc0, riu 0x10024d70), riu's drawn-frame decode (CFrame::Redraw 0x10004300, updateWithCurrentFrame
// 0x1000ae30) and the lzo frame's bound (CGraphicsObject::DeCompress 0x10025d30); the default keeps the planes
#include <doctest.h>

#include "engine/collision.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_core_riu.h"
#include "engine/resources.h"
#include "engine/state/registry.h"
#include "formats/ann.h"
#include "formats/compression.h"
#include "formats/webpframes.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "tools/assetpack/recode.h"

using namespace bloomoo;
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

struct Rle {
    int w, h;
    std::vector<uint8_t> alpha;  // the plane
    std::vector<uint8_t> stream; // what the file keeps
};

// NVP, one event, frames of compression 4: rle pixels, the alpha streams as given
std::string nvpRle(const std::vector<Rle>& fs) {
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
        std::vector<uint8_t> px((size_t)f.w * f.h * 2);
        for (size_t k = 0; k < px.size(); k++) px[k] = (uint8_t)(k * 7 / 3);
        std::vector<uint8_t> data = rleCompress16(px, (int)px.size());
        Buf ih;
        ih.u16(f.w).u16(f.h).u16(0).u16(0).u16(4).u32((uint32_t)data.size()).u16(4);
        ih.u32(0).u32(0).u32(0).u32((uint32_t)f.stream.size());
        ih.zeros(0x34 - ih.s.size());
        b.str(ih.s);
        payload += std::string(data.begin(), data.end()) + std::string(f.stream.begin(), f.stream.end());
    }
    return b.s + payload;
}

struct GameScope {
    const engine::GameProfile* was;
    explicit GameScope(const engine::GameProfile& g) : was(engine::swapGame(&g)) {}
    ~GameScope() { engine::swapGame(was); }
};
struct StrictScope {
    bool was;
    explicit StrictScope(bool on) : was(objects::strictMode()) { objects::strictMode() = on; }
    ~StrictScope() { objects::strictMode() = was; }
};

// one event, frames of w x h at 0,0 with these alpha planes, of compression `comp` (4: rle, 0: plain, 2: lzo)
std::shared_ptr<engine::AnnData> annOf(int w, int h, const std::vector<std::vector<uint8_t>>& planes, int comp) {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 15;
    formats::AnnEvent e;
    e.name = "A";
    e.raw.assign(0x43, 0);
    e.raw[0x20] = (uint8_t)planes.size();
    e.raw[0x36] = 0xff;
    for (size_t i = 0; i < planes.size(); i++) {
        formats::AnnImage im;
        im.w = im.packed.w = w;
        im.h = im.packed.h = h;
        im.compression = im.packed.compression = comp;
        im.extraCount = 4;
        std::vector<uint8_t> px((size_t)w * h * 2, 0);
        if (comp == CompRle) {
            im.packed.data = rleCompress16(px, (int)px.size());
            im.packed.alpha = rleCompress8(planes[i], w * h);
        } else if (comp == CompLzo) {
            im.packed.data = lzoCompress(px.data(), (uint32_t)px.size()).bytes;
            im.packed.alpha = lzoCompress(planes[i].data(), (uint32_t)planes[i].size()).bytes;
        } else {
            im.packed.data = px;
            im.packed.alpha = planes[i];
        }
        im.extra[3] = (uint32_t)im.packed.alpha.size();
        d->file.images.push_back(im);
        e.imageIndex.push_back((uint16_t)i);
    }
    e.frames.resize(planes.size());
    d->file.events.push_back(e);
    return d;
}

std::vector<uint8_t> plane(int n, uint8_t v) { return std::vector<uint8_t>((size_t)n, v); }

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    Env() { scene.setEngine(&eng); }
    objects::Animo* animo(const std::string& name, std::shared_ptr<engine::AnnData> d) {
        auto a = std::make_unique<objects::Animo>(&scene, nullptr);
        a->setName(name);
        auto* p = static_cast<objects::Animo*>(scene.adopt(std::move(a)));
        p->attach(std::move(d));
        return p;
    }
};

// a plain graphics object for the inspector, with the alpha bytes given
struct Box : gfx::Drawable {
    gfx::Rect r;
    std::vector<uint8_t> bytes;
    int w, h;
    Box(int x0, int y0, int w_, int h_) : r{x0, y0, x0 + w_, y0 + h_}, w(w_), h(h_) {}
    bool isVisible() const override { return true; }
    void setVisible(bool) override {}
    gfx::Rect boundingBox() const override { return r; }
    void draw(gfx::Surface&) override {}
    void drawAt(gfx::Surface&, int, int) override {}
    int gfxWidth() const override { return w; }
    int gfxHeight() const override { return h; }
    const uint8_t* gfxAlpha() const override { return bytes.data(); }
    const uint8_t* gfxAlphaBytes(size_t& n) const override {
        n = bytes.size();
        return bytes.data();
    }
};
struct Recorder : engine::CollisionObserver {
    int hits = 0;
    void onCollision(gfx::Drawable*, gfx::Drawable*) override { hits++; }
    void onCollisionFinished(gfx::Drawable*, gfx::Drawable*) override {}
};

}

TEST_CASE("rle coder: the byte past the buffer decides a last byte equal to it (risp REKSIO7A.ANN frame 2's end)") {
    std::vector<uint8_t> in = {0x45, 0x12, 0x0f, 0x0a, 0x00};
    CHECK(rleCompress8(in, 5, true, -1) == std::vector<uint8_t>{0x05, 0x45, 0x12, 0x0f, 0x0a, 0x00});
    CHECK(rleCompress8(in, 5, true, 0) == std::vector<uint8_t>{0x04, 0x45, 0x12, 0x0f, 0x0a, 0x01, 0x00});
    // the old signature is past -1
    CHECK(rleCompress8(in, 5, true) == rleCompress8(in, 5, true, -1));
}

TEST_CASE("annRleAlpha: the file's stream, and the webp copy's again through its notes (BWA3)") {
    // frame 0: the coder gives it as it is; frame 1: only with the byte past the buffer 0; frame 2: a stream no
    // coder makes (a run kept as literals)
    std::vector<uint8_t> a0 = {9, 9, 9, 9, 3, 4, 5, 6, 7, 8, 0, 0};
    std::vector<uint8_t> a1 = {0x45, 0x12, 0x0f, 0x0a, 0x12, 0x33, 0x01, 0x02, 0x40, 0x41, 0x42, 0x00};
    std::vector<uint8_t> a2(12, 7);
    std::vector<Rle> fs = {{4, 3, a0, rleCompress8(a0, 12, true, -1)},
                           {4, 3, a1, rleCompress8(a1, 12, true, 0)},
                           {4, 3, a2, {0x0c, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7}}};
    REQUIRE(fs[1].stream != rleCompress8(a1, 12, true, -1));
    std::string orig = nvpRle(fs);
    auto o = loadAnn(orig);
    REQUIRE(o);
    for (size_t i = 0; i < fs.size(); i++) {
        CHECK(annKeepsRle(o->images[i]));
        Bitmap b = decodeAnnImage(*o, i);
        CHECK(b.alpha == fs[i].alpha);
        CHECK(annRleAlpha(o->images[i], b) == fs[i].stream);
    }
    uint8_t past = 0;
    CHECK(annRleNoteFor(o->images[0], decodeAnnImage(*o, 0), past) == AnnImage::RleNote::None);
    CHECK(annRleNoteFor(o->images[1], decodeAnnImage(*o, 1), past) == AnnImage::RleNote::Past);
    CHECK(past == 0);
    CHECK(annRleNoteFor(o->images[2], decodeAnnImage(*o, 2), past) == AnnImage::RleNote::Bytes);

    // with notes: BWA3, every stream back; the pixels part is BWA2's
    auto w3 = assetpack::recode(orig, 0, nullptr, true);
    REQUIRE(w3);
    CHECK(w3->compare(0, 4, kWebpAnnMagicV3) == 0);
    CHECK(assetpack::sameDecode(orig, *w3, nullptr, true));
    auto c = loadAnn(*w3);
    REQUIRE(c);
    for (size_t i = 0; i < fs.size(); i++) CHECK(annRleAlpha(c->images[i], decodeAnnImage(*c, i)) == fs[i].stream);
    // without: BWA2 as before, which gives the planes but not the streams
    auto w2 = assetpack::recode(orig, 0, nullptr, false);
    REQUIRE(w2);
    CHECK(w2->compare(0, 4, kWebpAnnMagic) == 0);
    CHECK(assetpack::sameDecode(orig, *w2));
    CHECK(!assetpack::sameDecode(orig, *w2, nullptr, true));
    // the notes are the copy's own bytes: the pixels start after them, at BWA2's pixel start plus the block
    size_t meta = 16 + o->pixelStart;
    CHECK(webpPixelStart(*w2) == meta);
    CHECK(webpPixelStart(*w3) > meta + 4);
    CHECK(w3->substr(webpPixelStart(*w3)) == w2->substr(meta));
    // a stub of the BWA3 copy over another BWA3 copy comes back whole
    std::string stub = webpSharedStub(*w3, "x.ann");
    auto joined = webpJoinShared(stub, *w3);
    REQUIRE(joined);
    CHECK(*joined == *w3);
}

TEST_CASE("annRleAlpha: a copy whose streams the coder gives stays BWA2, byte for byte the one without notes") {
    std::vector<uint8_t> a0 = {1, 2, 3, 3, 3, 3, 3, 9, 9, 0, 0, 5};
    std::string orig = nvpRle({{4, 3, a0, rleCompress8(a0, 12, true, -1)}});
    auto with = assetpack::recode(orig, 0, nullptr, true), without = assetpack::recode(orig, 0, nullptr, false);
    REQUIRE(with);
    REQUIRE(without);
    CHECK(*with == *without);
}

TEST_CASE("collision walk risp 0x100135e0 / riu 0x10014320: the bytes as given, an index past them taken as set") {
    for (const engine::GameProfile* g : {&engine::rispRow(), &engine::riuRow()}) {
        GameScope gs(*g);
        // b's 10x10 bytes all 0x40; a's are a 3 byte stream for a 10x10 object: 0xe4 0x40 0x40
        auto run = [](int ax, int ay) {
            engine::CollisionInspector ci;
            Recorder rec;
            Box a(ax, ay, 10, 10), b(0, 0, 10, 10);
            a.bytes = {0xe4, 0x40, 0x40};
            b.bytes.assign(100, 0x40);
            ci.addNotifier(&rec);
            ci.addMonitoredObject(&a, true);
            ci.addMonitoredObject(&b, true);
            engine::collisionOnMoveRiu(ci, &a);
            return rec.hits;
        };
        // the overlap is a's (0, 0) only: 0xe4 is below 0 as a signed byte, no hit (its plane would hit)
        CHECK(run(9, 9) == 0);
        // a's (0, 0) and (1, 0): the second byte
        CHECK(run(8, 9) == 1);
        // a's (0, 1) only: index 10, past the stream, set
        CHECK(run(9, 8) == 1);
    }
}

TEST_CASE("risp / riu animo: strict mode reads the packed stream Set copied, the default the plane") {
    for (const engine::GameProfile* g : {&engine::rispRow(), &engine::riuRow()}) {
        GameScope gs(*g);
        Env e;
        auto* an = e.animo("AN", annOf(10, 10, {plane(100, 0x40)}, CompRle));
        an->set(0, false);
        size_t n = 0;
        {
            StrictScope st(false);
            const uint8_t* p = an->gfxAlphaBytes(n);
            CHECK(n == 100);
            CHECK(p == an->gfxAlpha());
        }
        StrictScope st(true);
        const uint8_t* p = an->gfxAlphaBytes(n);
        REQUIRE(p);
        CHECK(std::vector<uint8_t>(p, p + n) == rleCompress8(plane(100, 0x40), 100));
        // GetPixel: the animo's own compression is 4, the stream decoded for the read
        CHECK(an->pikPixelAlpha(3, 4) == 0x40);
        // past w * h: risp the channel's byte (0xff), riu 0
        CHECK(an->pikPixelAlpha(1, 10) == (g == &engine::rispRow() ? 0xff : 0));
    }
}

TEST_CASE("riu 0x1000ae30: a frame that is the drawn one when Set copies it gives the decoded plane, which GetPixel decodes again") {
    GameScope gs(engine::riuRow());
    StrictScope st(true);
    Env e;
    // the plane begins 2, 0x11, 0x22: read as a stream that is a literal of 0x11 and 0x22
    std::vector<uint8_t> p0 = plane(100, 0x30);
    p0[0] = 2, p0[1] = 0x11, p0[2] = 0x22;
    auto* an = e.animo("AN", annOf(10, 10, {p0, plane(100, 0x30)}, CompRle));
    an->set(0, false);
    CHECK(!an->rleViewDecoded_);
    CHECK(an->pikPixelAlpha(0, 0) == 2);
    gfx::Surface s;
    s.resize(20, 20);
    an->draw(s);
    an->set(0, false);
    CHECK(an->rleViewDecoded_);
    size_t n = 0;
    CHECK(an->gfxAlphaBytes(n) == an->gfxAlpha());
    CHECK(an->pikPixelAlpha(0, 0) == 0x11);
    CHECK(an->pikPixelAlpha(1, 0) == 0x22);
    // another frame: its stream again
    an->set(1, false);
    CHECK(!an->rleViewDecoded_);
    CHECK(an->pikPixelAlpha(0, 0) == 0x30);
    // risp's CFrame::Redraw 0x100043e0 puts the packed buffers back: never the plane
    GameScope gr(engine::rispRow());
    Env f;
    auto* bn = f.animo("BN", annOf(10, 10, {p0}, CompRle));
    bn->set(0, false);
    bn->draw(s);
    bn->set(0, false);
    CHECK(!bn->rleViewDecoded_);
    CHECK(bn->pikPixelAlpha(0, 0) == 2);
}

TEST_CASE("riu: a frame of compression 2 was decoded at the load, GetPixel's bound stays the lzo size (0x10025d30)") {
    GameScope gs(engine::riuRow());
    StrictScope st(true);
    Env e;
    auto d = annOf(10, 10, {plane(100, 0x55)}, CompLzo);
    const uint32_t lzo = d->file.images[0].extra[3];
    REQUIRE(lzo < 99);
    auto* an = e.animo("AN", d);
    an->set(0, false);
    CHECK(an->pikPixelAlpha((int)lzo % 10, (int)lzo / 10) == 0x55);
    CHECK(an->pikPixelAlpha((int)(lzo + 1) % 10, (int)(lzo + 1) / 10) == 0);
    StrictScope off(false);
    CHECK(an->alphaAt(9, 9) == 0x55);
}

TEST_CASE("risp 0x1003ad80 / riu 0x10067130: MONITORCOLLISION after REMOVEMONITORCOLLISION monitors again (both modes)") {
    for (const engine::GameProfile* g : {&engine::rispRow(), &engine::riuRow()})
        for (bool strict : {false, true}) {
            GameScope gs(*g);
            StrictScope st(strict);
            Env e;
            auto* an = e.animo("AN", annOf(10, 10, {plane(100, 0x40)}, CompRle));
            an->sceneMonitorCollisions(true);
            an->removeCollisionsMonitoring();
            CHECK(!an->collisionMonitored());
            an->sceneMonitorCollisions(true);
            CHECK(an->collisionMonitored());
        }
}

TEST_CASE("ANIMO state version 2: a version 1 block gets no rleViewDecoded_ flags") {
    std::vector<uint8_t> b = {1, 2, 3};
    engine::state::Refusal why;
    REQUIRE(engine::state::Registry::get().migrate(engine::state::Registry::typeKey("ANIMO"), "ANIMO", 1, 2, b, why));
    CHECK(b == std::vector<uint8_t>{1, 2, 3, 0, 0, 0, 0});
}
