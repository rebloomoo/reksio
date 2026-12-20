// risp's unit model: what CUnit6::resolveObjects 0x1005def0 makes of
// a SEQUENCE and a SOUND of a unit cnv, and where a unit _BUTTON's return code goes. each case runs on risp's row and
// checks the port against RiSP-piklib61/PIKLib61.dll
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_core_risp.h"
#include "engine/sound.h"
#include "engine/unit_risp.h"
#include "objects/button.h"
#include "objects/container.h"
#include "objects/playlist_risp.h"
#include "objects/sequence.h"
#include "platform/vfs.h"
#include "script/cnv.h"

#include <algorithm>
#include <filesystem>
#include <memory>

using namespace bloomoo;
using namespace bloomoo::script;

namespace {

struct RispGame {
    const engine::GameProfile* was = engine::swapGame(&engine::rispRow());
    ~RispGame() { engine::swapGame(was); }
};

std::string wav(int ms, int rate = 22050) {
    int frames = rate * ms / 1000;
    std::string d = "RIFF";
    auto put32 = [&](uint32_t v) {
        for (int i = 0; i < 4; i++) d += (char)((v >> (8 * i)) & 0xff);
    };
    auto put16 = [&](uint16_t v) {
        d += (char)(v & 0xff);
        d += (char)(v >> 8);
    };
    put32(36 + frames * 2);
    d += "WAVEfmt ";
    put32(16);
    put16(1);
    put16(1);
    put32(rate);
    put32(rate * 2);
    put16(2);
    put16(16);
    d += "data";
    put32(frames * 2);
    d.append((size_t)frames * 2, '\0');
    return d;
}

CnvElement element(const std::string& name, std::vector<CnvProperty> props) {
    CnvElement e;
    e.name = name;
    e.props = std::move(props);
    return e;
}

struct Env {
    RispGame game;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    objects::Container window{nullptr, "W", objects::TScene};
    engine::UnitRisp& u = engine::unitRisp();
    Env() {
        auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_risp_unit";
        std::filesystem::remove_all(dir);
        platform::vfs().setSaveDir(dir.string());
        platform::vfs().putDir("u");
        window.setEngine(&eng);
        u = engine::UnitRisp{};
        u.name = "UNIT";
    }
    ~Env() { u = engine::UnitRisp{}; }
    void tick(int ms) {
        for (int i = 0; i < ms; i++) {
            clk.t += 1;
            eng.timers().poll();
            eng.anims().domodal();
            eng.sounds().domodal();
        }
    }
};

// a CPlayableObserver as CPlaylist's +0x20 side: onPlayableFinished takes itself off, as 0x10048b10 does
struct Watcher final : objects::PlaylistRisp {
    int finished = 0;
    objects::PlaylistItemRisp* last = nullptr;
    bool onPlayableFinished(objects::PlaylistItemRisp* p) override {
        finished++;
        last = p;
        p->removeNotifier(this);
        return true;
    }
    void notify(int, const std::string&) override {}
    void tick() override {}
    bool load(const std::string&) override { return false; }
    void onCanvasRefreshed() override {}
    void preinitialize() override {}
    void play(const std::string&) override {}
    void play() override {}
    void stop(bool) override {}
    void pause() override {}
    void resume() override {}
    bool isLoaded() override { return false; }
    bool isPlaying() override { return false; }
    bool isPaused() override { return false; }
    void onTimer(int) override {}
    void addNotifier(objects::PlaylistNotifierRisp*) override {}
    void removeNotifier(objects::PlaylistNotifierRisp*) override {}
    const script::CnvFile* getAllElements() override { return nullptr; }
    std::string getLastPlaylist() override { return {}; }
    std::unique_ptr<objects::PlaylistRisp> copy() override { return nullptr; }
    objects::PlaylistRisp& assign(objects::PlaylistRisp&) override { return *this; }
    bool onPlaylistStarted(objects::PlaylistRisp*) override { return false; }
    bool onPlaylistFinished(objects::PlaylistRisp*) override { return false; }
};

// a parameter group of one wav, RiSP's spelling
const char* const kSeq =
    "name = sq\r\nsq:type = SEQUENCE\r\nsq:mode = parameter\r\nsq:seqevent:FIRST = 1\r\n\r\n"
    "name = a\r\na:filename = a.wav\r\na:type = SIMPLE\r\na:add sq\r\n";

}

TEST_CASE("risp unit: a SEQUENCE is the creator's tree, the unit its root's first observer (0x1005def0, 0x10047b20)") {
    Env e;
    platform::vfs().put("wavs/a.wav", wav(100));
    platform::vfs().put("SQ.seq", kSeq);
    CnvElement sq = element("SQ", {{"TYPE", "SEQUENCE"}, {"PLAY", "TRUE"}});
    CnvElement an = element("AN", {{"TYPE", "_ANIMO"}});
    // a .seq that does not load: CMultimediaSequenceCreator::load gives null, nothing listed, the element stays
    CnvElement none = element("NONE", {{"TYPE", "SEQUENCE"}});
    std::vector<const CnvElement*> left = engine::unitResolveObjectsRisp(e.eng, &e.window, e.u, {&an, &sq, &none});
    REQUIRE(left.size() == 1);
    CHECK(left[0] == &none);
    // insertAt(0): before the animo made first
    REQUIRE(e.u.playables.size() == 2);
    CHECK(e.u.playables[0].name == "SQ");
    objects::PlaylistItemRisp* item = e.u.playables[0].item;
    CHECK(engine::unitEntryKindRisp(item) == "SEQUENCE");
    // no CMC_Sequence: the tree alone, its root named by CPlayable::setName
    CHECK(engine::unitEntryObjectRisp(item) == nullptr);
    objects::SeqNode* root = engine::unitEntrySequenceRisp(item);
    REQUIRE(root);
    CHECK(root->name == "SQ");
    CHECK(root->type() == 7);
    // the root's observers: the unit (+0x1c), whose three slots answer false and do nothing
    using Keys = std::vector<const void*>;
    CHECK(engine::unitEntrySequenceNotifiersRisp(item) == Keys{&e.u});
    CHECK_FALSE(engine::unitOnPlayableRisp(e.u, 1));
    CHECK_FALSE(engine::unitOnPlayableRisp(e.u, 3));
    // addNotifier adds once, after the unit
    Watcher w;
    item->addNotifier(&w);
    item->addNotifier(&w);
    CHECK(engine::unitEntrySequenceNotifiersRisp(item) == Keys{&e.u, &w});
    // play(CXString): the event's child plays; its end is the root's notify(3): the unit, then the watcher
    item->play("FIRST");
    CHECK(root->isPlaying());
    CHECK(root->lastEvent == "FIRST");
    e.tick(50);
    CHECK(w.finished == 0);
    e.tick(100);
    CHECK(w.finished == 1);
    CHECK(w.last == item);
    CHECK_FALSE(root->isPlaying());
    // the unit's notice reads no last event (CMC_Sequence's onPlayableFinished 0x1003bdf0 would empty it)
    CHECK(root->lastEvent == "FIRST");
    CHECK(engine::unitEntrySequenceNotifiersRisp(item) == Keys{&e.u});
    // stop(bool) is the root's vt 0x30 with the bool as given
    item->addNotifier(&w);
    item->play("FIRST");
    item->stop(false);
    CHECK_FALSE(root->isPlaying());
    CHECK(w.finished == 1);
    item->play("FIRST");
    item->stop(true);
    CHECK(w.finished == 2);
    // PLAY true: on +0xc0, played by onInitialUpdate through vt 0x2c (no event)
    CHECK(e.u.toPlay.size() == 1);
    root->lastEvent = "KEPT";
    engine::unitOnInitialUpdateRisp();
    CHECK(e.u.toPlay.empty());
    CHECK(root->lastEvent == "KEPT");
}

TEST_CASE("risp unit: a SEQUENCE's finish moves the unit's playlist on (CPlaylist::onPlayableFinished 0x10048b10)") {
    Env e;
    platform::vfs().put("wavs/a.wav", wav(100));
    platform::vfs().put("SQ.seq", kSeq);
    platform::vfs().put("u/unit.pls", "OBJECT=PLAYLIST\nPLAYLIST:PLAYS=SQ,FIRST\nPLAYLIST:ENTER=3");
    CnvElement sq = element("SQ", {{"TYPE", "SEQUENCE"}});
    engine::unitResolveObjectsRisp(e.eng, &e.window, e.u, {&sq});
    REQUIRE(e.u.playables.size() == 1);
    objects::PlaylistItemRisp* item = e.u.playables[0].item;
    REQUIRE(engine::unitPlaylistLoadRisp(e.eng, "u/unit.pls"));
    engine::unitOnInitialUpdateRisp();
    engine::unitCanvasRefreshedRisp();
    e.tick(20);
    // PLAYS: the playlist listens after the unit and waits
    REQUIRE(engine::unitEntrySequenceNotifiersRisp(item).size() == 2);
    CHECK(engine::unitEntrySequenceNotifiersRisp(item)[0] == &e.u);
    CHECK(engine::unitEntrySequenceRisp(item)->isPlaying());
    CHECK(e.u.retCode == 0);
    e.tick(60);
    CHECK(e.u.retCode == 0);
    // the wav's end: the root's notify(3) reaches the playlist, ENTER 3 is the unit's code (3 - 1) | 0x100
    e.tick(100);
    CHECK(engine::unitEntrySequenceNotifiersRisp(item).size() == 1);
    CHECK(e.u.retCode == 0x102);
}

TEST_CASE("risp unit: a SOUND is a CSound4 of its own, in no CSoundManager: it never finishes (0x10051d40, 0x10052360)") {
    Env e;
    platform::vfs().put("wavs/beep.wav", wav(100));
    CnvElement s1 = element("S1", {{"TYPE", "SOUND"}, {"FILENAME", "beep.wav"}, {"PRELOAD", "TRUE"}, {"LOOP", "TRUE"},
                                   {"FLUSHAFTERPLAYED", "TRUE"}, {"PLAY", "TRUE"}});
    CnvElement s2 = element("S2", {{"TYPE", "SOUND"}, {"FILENAME", "beep.wav"}});
    const size_t managed = e.eng.sounds().list().size();
    std::vector<const CnvElement*> left = engine::unitResolveObjectsRisp(e.eng, &e.window, e.u, {&s1, &s2});
    CHECK(left.empty());
    REQUIRE(e.u.playables.size() == 2);
    objects::PlaylistItemRisp* i1 = e.u.playables[0].item;
    objects::PlaylistItemRisp* i2 = e.u.playables[1].item;
    CHECK(engine::unitEntryKindRisp(i1) == "SOUND");
    // no CMC_Sound: no object, no behaviours; each element its own CSound4 (no resources manager asked)
    CHECK(engine::unitEntryObjectRisp(i1) == nullptr);
    bool loop1 = false, loop2 = true;
    engine::SoundPlayer* p1 = engine::unitEntrySoundRisp(i1, &loop1);
    engine::SoundPlayer* p2 = engine::unitEntrySoundRisp(i2, &loop2);
    REQUIRE(p1);
    REQUIRE(p2);
    CHECK(p1 != p2);
    // the ctor has no CSoundManager::add
    CHECK(e.eng.sounds().list().size() == managed);
    const auto& list = e.eng.sounds().list();
    CHECK(std::find(list.begin(), list.end(), p1) == list.end());
    // GetSoundFXFullPath of "filename"; "preload" loads at once, else Play does; "loop" is +0xc4
    CHECK(p1->fileName == "wavs/beep.wav");
    CHECK(p1->hasBuffer());
    CHECK_FALSE(p2->hasBuffer());
    CHECK(p2->hasData());
    CHECK(loop1);
    CHECK_FALSE(loop2);
    // PLAY true: on +0xc0
    CHECK(e.u.toPlay.size() == 1);
    // played: started, and never finished: CSoundManager::play finds no node, domodal never calls OnWAVFinished,
    // so no code 3 for an observer and FLUSHAFTERPLAYED never frees the buffer
    Watcher w;
    i1->addNotifier(&w);
    CHECK(p1->hasNotifier(&w));
    i1->play("");
    CHECK(p1->isPlaying());
    e.tick(300);
    CHECK_FALSE(p1->isPlaying());
    CHECK(w.finished == 0);
    CHECK(p1->hasBuffer());
    i1->stop(true);
    e.tick(10);
    CHECK(w.finished == 0);
    i1->removeNotifier(&w);
    CHECK_FALSE(p1->hasNotifier(&w));
    // without PRELOAD the first Play loads
    i2->play("");
    CHECK(p2->hasBuffer());
    CHECK(p2->isPlaying());
}

TEST_CASE("risp unit: a _BUTTON's return code is the CUnit6's +0xa4, by its key and by its action (0x10013030, 0x10012d50)") {
    Env e;
    CnvElement bg = element("BG", {{"TYPE", "_IMAGE"}});
    CnvElement bt = element("BT", {{"TYPE", "_BUTTON"}, {"GOSTANDARD", "BG"}, {"KEY", "x"}, {"RETURN", "ENTER,3"},
                                   {"ENABLED", "TRUE"}});
    CnvElement plain = element("PLAIN", {{"TYPE", "_BUTTON"}, {"GOSTANDARD", "BG"}, {"KEY", "y"}, {"ENABLED", "TRUE"}});
    // addObject looks its own name up: the unit's name is no object here, so each is added
    engine::unitResolveObjectsRisp(e.eng, &e.window, e.u, {&bg, &bt, &plain});
    REQUIRE(e.u.objects.size() == 3);
    auto* b = dynamic_cast<objects::Button*>(engine::unitEntryObjectRisp(e.u.objects[1].item));
    auto* p = dynamic_cast<objects::Button*>(engine::unitEntryObjectRisp(e.u.objects[2].item));
    REQUIRE(b);
    REQUIRE(p);
    engine::Unit& side = e.eng.input().unit();
    CHECK(e.u.retCode == 0);
    // the key listener (CWindow::OnKeyDown): a key that is not the KEY sets nothing
    e.eng.input().onKeyDown('q');
    CHECK(e.u.retCode == 0);
    e.eng.input().onKeyDown('x');
    CHECK(e.u.retCode == 0x102);
    CHECK(side.getRetCode() == 0);
    // a button with no RETURN (+0x8c 0) sets none
    e.u.retCode = 0;
    e.eng.input().onKeyDown('y');
    CHECK(e.u.retCode == 0);
    // the click: CHotSpotButton's LButtonUp 0x100126d0 calls onAction (vt 0x50), which sets the code first
    side.active = true;
    CHECK(p->onLButtonUp(1, 1) == 1);
    CHECK(e.u.retCode == 0);
    CHECK(b->onLButtonUp(1, 1) == 1);
    CHECK(e.u.retCode == 0x102);
    CHECK(side.getRetCode() == 0);
}
