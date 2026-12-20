// port wave 9b: the graphics core's dead CAnimo, CAnimo6, CFrame, CSpeakingAnimation, CImage and
// CImageFile functions; no script of RiKN or RiKwA reaches any of them. each case from the listings
#include <doctest.h>

#include "engine/engine.h"
#include "formats/annedit.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/image.h"
#include "objects/imagefile.h"
#include "objects/sequence.h"
#include "script/cnv.h"

using namespace bloomoo;

namespace {
void wr16(std::vector<uint8_t>& r, size_t o, uint16_t v) {
    r[o] = (uint8_t)(v & 0xff);
    r[o + 1] = (uint8_t)(v >> 8);
}

formats::AnnEvent event(const char* name, std::vector<int> imgs, int loopStart = 0, int loopEnd = 0, int loops = 0) {
    formats::AnnEvent e;
    e.name = name;
    e.raw.assign(0x43, 0);
    wr16(e.raw, 0x20, (uint16_t)imgs.size());
    wr16(e.raw, 0x26, (uint16_t)loopStart);
    wr16(e.raw, 0x28, (uint16_t)loopEnd);
    wr16(e.raw, 0x2a, (uint16_t)loops);
    e.raw[0x36] = 0xff;
    for (size_t i = 0; i < imgs.size(); i++) {
        e.imageIndex.push_back(imgs[i]);
        formats::AnnFrameRef r;
        r.dx = (int16_t)i;
        r.namePtr = 1;
        r.name = std::string(name) + std::to_string(i);
        e.frames.push_back(r);
    }
    return e;
}

std::shared_ptr<engine::AnnData> ann() {
    auto d = std::make_shared<engine::AnnData>();
    d->file.fps = 12;
    d->file.word248 = 7;
    d->file.hasText = true;
    d->file.author = "A";
    d->file.description = "D";
    for (int i = 0; i < 3; i++) {
        formats::AnnImage im;
        im.w = 4 + i;
        im.h = 3;
        d->file.images.push_back(im);
    }
    d->file.events.push_back(event("WALK", {0, 1, 2}));
    d->file.events.push_back(event("ONE", {2}));
    return d;
}

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container scene{nullptr, "S", objects::TScene};
    Env() { scene.setEngine(&eng); }
};
}

TEST_CASE("CAnimo accessors N 0x10013f90..0x10014490, 0x100ab160, 0x100ab170") {
    Env env;
    objects::Animo a(&env.scene, nullptr);
    a.attachPlayer(ann());
    CHECK(*a.Author() == "A");
    CHECK(*a.Description() == "D");
    CHECK(*a.RandomFramesNumber() == 7);
    a.SetAnimoFlags(0x1234);
    CHECK(a.GetAnimoFlags() == 0x1234);
    int32_t p[2] = {9, 9};
    a.GetGlobalPosition(p);
    CHECK((p[0] == 0 && p[1] == 0));
    CHECK(a.GetCurrentFrameInSequence() == a.frame);
    // +0x23c as given; step() takes previous for any non zero
    a.SetDirection(2);
    CHECK(a.GetDirection() == 2);
    a.SetFPS(0);
    CHECK(a.fps == 1);
    a.SetFPS(30);
    CHECK(a.fps == 30);
    CHECK(a.GetNOE() == 2);
    a.SetCurrentEvent(1);
    CHECK(a.GetCurrentEvent() == 1);
    CHECK(a.getCurrentEventName() == "ONE");
    a.setLoadAtStart(true);
    CHECK(a.getLoadAtStart());
    // a new player (CAnimo ctor): the default author and +0x248 0
    objects::Animo b(&env.scene, nullptr);
    b.loadFile("", false);
    CHECK(*b.Author() == "Piotr Krasuski");
    CHECK(b.Description()->empty());
    CHECK(*b.RandomFramesNumber() == 0);
}

TEST_CASE("CAnimo::GetEventInfo, GetFrameInfo, GetEventFrame, SetEventFrame(CXString, int)") {
    Env env;
    objects::Animo a(&env.scene, nullptr);
    a.attachPlayer(ann());
    CHECK(a.GetEventInfo(1)->name == "ONE");
    a.SetCurrentEvent(0);
    CHECK(a.GetEventInfo(-1)->name == "WALK");
    CHECK(a.GetFrameInfo(0, 2)->name == "WALK2");
    CHECK(a.GetFrameInfo(-1, 1)->name == "WALK1");
    CHECK(a.GetFrameInfo(1)->name == "WALK1");
    // GetEventFrame: GetFrame of +0x22[fr]; the same frame object getFrame(name) gives
    gfx::Drawable* f = a.GetEventFrame(1, 0);
    REQUIRE(f);
    CHECK(f == a.getFrame("ONE0"));
    CHECK(a.GetFrame(2) == f);
    CHECK(a.GetFrame(3) == nullptr);
    // the name upper cased on both sides; a missing one changes nothing
    a.setEventFrame("one", 0);
    CHECK(a.ev == 1);
    a.setEventFrame("NONE", 0);
    CHECK(a.ev == 1);
    int32_t o[2] = {1, 1};
    static_cast<objects::FrameObject*>(f)->getPosOffset(o);
    CHECK((o[0] == 0 && o[1] == 0));
}

TEST_CASE("CAnimo6(CWindow*, CMElement*) N 0x100afd80 and CImage(CWindow*, CMElement*) N 0x100c23d0") {
    Env env;
    script::CnvElement e;
    e.name = "X";
    e.props = {{"FILENAME", ""}, {"VISIBLE", "FALSE"}, {"RELEASEAFTERUSE", "TRUE"}};
    auto a = objects::Animo::fromElement(&env.scene, e);
    REQUIRE(a);
    CHECK_FALSE(a->visible);
    CHECK(a->flushAfterPlayed);
    CHECK_FALSE(a->loaded());
    e.props = {{"FILENAME", ""}, {"VISIBLE", "TRUE"}};
    a = objects::Animo::fromElement(&env.scene, e);
    CHECK(a->visible);
    CHECK_FALSE(a->flushAfterPlayed);
    // an empty name ends the CImage ctor: no VISIBLE, +0x16d left 0
    e.props = {{"FILENAME", ""}, {"VISIBLE", "FALSE"}, {"RELEASEAFTERUSE", "TRUE"}};
    auto i = objects::Image::fromElement(&env.scene, e);
    REQUIRE(i);
    CHECK(i->visible);
    CHECK_FALSE(i->releaseAfterUse);
    // a name: VISIBLE through hide, then +0x16d (the missing file loads nothing)
    e.props = {{"FILENAME", "none.img"}, {"VISIBLE", "FALSE"}, {"RELEASEAFTERUSE", "TRUE"}, {"PRELOAD", "FALSE"}};
    i = objects::Image::fromElement(&env.scene, e);
    CHECK_FALSE(i->visible);
    CHECK(i->releaseAfterUse);
    CHECK_FALSE(i->bitmap());
}

TEST_CASE("CSpeakingAnimation setOnlyEvents / setStarting / setEnding N 0x1002d580..0x1002d5b0") {
    Env env;
    objects::SeqSpeaking s(env.eng, &env.scene, nullptr);
    s.setOnlyEvents(true);
    s.setStarting(true);
    s.setEnding(true);
    CHECK((s.onlyEvents && s.starting && s.ending));
}

TEST_CASE("CImageFile GetGraphicsObject N 0x100c2620, operator= N 0x100c2690") {
    objects::ImageFile a, b;
    int x = 0;
    b.object = reinterpret_cast<gfx::Drawable*>(&x);
    b.error = 5;
    b.b4 = 1;
    a = b;
    CHECK(a.GetGraphicsObject() == b.object);
    CHECK(a.error == 5);
    CHECK(a.b4 == 1);
}

namespace {
formats::AnnSaveAnimo model() {
    formats::AnnSaveAnimo a;
    a.events.push_back(event("A", {0, 1, 2}, 1, 2, 3));
    a.events.push_back(event("B", {2, 0}));
    a.events.push_back(event("C", {}));
    for (int i = 0; i < 4; i++) {
        formats::AnnSaveFrame f;
        f.w = 2;
        f.h = 1;
        f.data = {(uint8_t)i, 0, (uint8_t)i, 0};
        a.frames.push_back(f);
    }
    return a;
}
}

TEST_CASE("CAnimo GetLoop, ExchangeFrames, RemoveFrame(ev, fr), RemoveAllFrames, ClearWAVEntry") {
    auto a = model();
    uint32_t lp[2] = {};
    CHECK(formats::animoGetLoop(a, 0, lp) == 3);
    CHECK((lp[0] == 1 && lp[1] == 2));
    formats::animoExchangeFrames(a, 0, 0, 2);
    CHECK(a.events[0].imageIndex == std::vector<int>{2, 1, 0});
    CHECK(a.events[0].frames[0].name == "A2");
    // an index not below the count: nothing
    formats::animoExchangeFrames(a, 0, 0, 3);
    CHECK(a.events[0].imageIndex == std::vector<int>{2, 1, 0});
    formats::animoRemoveFrame(a, 0, 1);
    CHECK(formats::annEventCount(a.events[0]) == 2);
    CHECK(a.events[0].imageIndex == std::vector<int>{2, 0});
    CHECK(a.events[0].frames[1].name == "A0");
    // a negative frame drops the first
    formats::animoRemoveFrame(a, 0, -5);
    CHECK(a.events[0].imageIndex == std::vector<int>{0});
    a.events[1].frames[1].soundPtr = 1;
    a.events[1].frames[1].sound = "S.WAV";
    a.currentEvent = 1;
    formats::animoClearWAVEntry(a, -1, 1);
    CHECK(a.events[1].frames[1].soundPtr == 0);
    CHECK(a.events[1].frames[1].sound.empty());
    formats::animoRemoveAllFrames(a, 1);
    CHECK(formats::annEventCount(a.events[1]) == 0);
    CHECK(a.events[1].frames.empty());
}

TEST_CASE("CAnimo::RemoveFrame(int) N 0x100a89e0: the lists changed before a use stops it") {
    auto a = model();
    // frame 3 is in no list: the words above it none, the table without it
    CHECK(formats::animoRemoveFrame(a, 3));
    CHECK(a.frames.size() == 3);
    // frame 1: event A finds it at its second word after lowering nothing; event B's 2 becomes 1
    CHECK_FALSE(formats::animoRemoveFrame(a, 1));
    CHECK(a.events[0].imageIndex == std::vector<int>{0, 1, 2});
    CHECK(a.events[1].imageIndex == std::vector<int>{1, 0});
    CHECK(a.frames.size() == 3);
    CHECK_FALSE(formats::animoRemoveFrame(a, 3));
}

TEST_CASE("CAnimo UpdateSoundFX, RemoveEvent, RemoveAllEvents") {
    auto a = model();
    formats::animoUpdateSoundFX(a, 0, 1, 11);
    a.currentSound = 11;
    formats::animoUpdateSoundFX(a, 0, 1, 12);
    CHECK(a.currentSound == 0);
    CHECK(a.deletedSounds == std::vector<uintptr_t>{11});
    CHECK(a.sounds[0][1] == 12);
    formats::animoRemoveEvent(a, 0);
    CHECK(a.events.size() == 2);
    CHECK(a.events[0].name == "B");
    // past the end drops the last
    formats::animoRemoveEvent(a, 9);
    CHECK(a.events.size() == 1);
    CHECK(a.events[0].name == "B");
    // B (frames) then C (none): B's first sound goes, C is the one freed
    a = model();
    a.events.erase(a.events.begin());
    formats::animoUpdateSoundFX(a, 0, 0, 21);
    formats::animoUpdateSoundFX(a, 0, 1, 22);
    a.currentSound = 21;
    formats::animoRemoveAllEvents(a);
    CHECK(a.events.empty());
    CHECK(a.deletedSounds == std::vector<uintptr_t>{21});
    // +0x254 is not cleared
    CHECK(a.currentSound == 21);
}

TEST_CASE("CAnimo::__fill_event_info, __fill_frame_info, AddFrame") {
    auto e = event("E", {1, 2});
    formats::annFillEventInfo(e);
    CHECK(e.name.empty());
    CHECK(formats::annEventCount(e) == 0);
    CHECK(e.raw[0x2e] == 0xf);
    CHECK(e.raw[0x36] == 0);
    formats::AnnFrameRef r;
    r.opacity = 3;
    r.namePtr = 1;
    formats::annFillFrameInfo(r);
    CHECK((r.opacity == 0xff && r.unk0c == 0xffffffff && r.namePtr == 0));

    formats::AnnSaveAnimo a;
    formats::AnnSaveFrame src;
    src.w = 3;
    src.h = 2;
    src.data = {1, 0, 2, 0, 3, 0, 4, 0, 5, 0, 6, 0};
    src.posX = 7;
    src.posY = 8;
    src.x = 1;
    src.m94[0] = 9;
    auto& f = formats::animoAddFrame(a, src);
    CHECK(a.frames.size() == 1);
    CHECK(f.data == src.data);
    CHECK((f.x == 7 && f.y == 8 && f.posX == 7));
    CHECK(f.m94[0] == 9);
    CHECK(f.sizeB8 == 12);
    // a clip: its rows, the clip cleared, +0x94.. not copied
    src.clipX0 = 1;
    src.clipX1 = 3;
    src.clipY0 = 1;
    src.clipY1 = 2;
    auto& g = formats::animoAddFrame(a, src);
    CHECK((g.w == 2 && g.h == 1));
    CHECK(g.data == std::vector<uint8_t>{5, 0, 6, 0});
    CHECK(g.clipX1 == 0);
    CHECK(g.m94[0] == 0);
    formats::animoAddFrame(a);
    CHECK(a.frames.size() == 2);
}

TEST_CASE("CFrame ctors, SaveHeader3, SaveHeader, SaveNew N 0x100a72b0..0x100a7c40") {
    formats::AnnSaveFrame src;
    src.w = 2;
    src.h = 2;
    src.posX = 5;
    src.posY = 6;
    src.sizeC0 = 8;
    src.data = {1, 2, 3, 4, 5, 6, 7, 8};
    src.hasAlpha = true;
    src.alpha = {9, 9, 9, 9};
    auto f = formats::frameFromObject(src);
    CHECK((f.x == 5 && f.y == 6 && f.posX == 5 && f.posY == 6));
    CHECK(formats::frameFromFrame(src).w == 0);
    std::string h = formats::frameSaveHeader3(f, 1);
    REQUIRE(h.size() == 0x20);
    CHECK(f.count90 == 4);
    CHECK(f.alphaSize() == 4);
    CHECK((uint8_t)h[8] == 1);
    CHECK((uint8_t)h[0xe] == 4);
    CHECK((uint8_t)h[0x1c] == 4);
    std::string h1 = formats::frameSaveHeader(f, 1);
    CHECK(h1.size() == 0x14);
    CHECK(f.compression158 == 1);
    CHECK((uint8_t)h1[0] == 8);
    CHECK((uint8_t)h1[0x12] == 4);
    CHECK(formats::frameSaveHeader(f, 2).size() == 0x20);
    CHECK(formats::frameSaveHeader(f, 4).empty());
    std::string d = formats::frameSaveNew(f);
    CHECK(d.size() == 12);
    CHECK((uint8_t)d[11] == 9);
}

TEST_CASE("CAnimo::getCenterPoint N 0x100ab8e0, CAnimo6::getRect N 0x100af770, CAnimo6(CWindow*, CXString)") {
    Env env;
    objects::Animo a(&env.scene, nullptr);
    a.attachPlayer(ann());
    int32_t c[2] = {};
    // frame 0 is 4 x 3: 2, 1
    a.getCenterPoint(c);
    CHECK((c[0] == 2 && c[1] == 1));
    a.setGlobalPosition(10, 20);
    a.set(1, false);
    gfx::Rect r = a.getRect();
    CHECK((r.x0 == 10 && r.y0 == 20 && r.x1 == 15 && r.y1 == 23));
    auto b = objects::Animo::fromFile(&env.scene, "");
    REQUIRE(b);
    CHECK_FALSE(b->loaded());
}

TEST_CASE("CImage(CWindow*, CGraphicsObject*) N 0x100c1590: the object's pixels shared, the name empty") {
    Env env;
    objects::Image src(&env.scene, nullptr);
    src.setBitmapRef(std::make_shared<formats::Bitmap>(), true);
    src.x = 3;
    src.y = 4;
    src.visible = false;
    auto i = objects::Image::fromObject(&env.scene, src);
    CHECK(i->bitmap() == src.bitmap());
    CHECK((i->x == 3 && i->y == 4));
    CHECK_FALSE(i->visible);
    CHECK_FALSE(i->bitmapOwned());
}
