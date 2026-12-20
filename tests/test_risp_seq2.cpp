// risp-seq2 (objects/playlist_risp.cpp, seqGetRisp in objects/sequence_risp.cpp, game_seq_risp.cpp's new fields):
// CPlaylist driven through a stand-in CUnit6 and stand-in playables, checked against RiSP-piklib61/PIKLib61.dll's
// CPlaylist 0x10048240..0x10049460 and CSequencedPlayable::get 0x1004e9b0
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "objects/playlist_risp.h"
#include "objects/sequence.h"
#include "platform/vfs.h"
#include "script/cnv.h"

#include <filesystem>
#include <map>
#include <memory>
#include <vector>

using namespace bloomoo;
using objects::PlaylistItemRisp;
using objects::PlaylistRisp;

namespace {

struct RispGame {
    const engine::GameProfile* was = engine::swapGame(&engine::rispRow());
    ~RispGame() { engine::swapGame(was); }
};

std::string* g_log = nullptr;

struct Item : PlaylistItemRisp {
    std::string n;
    bool animo = true;
    std::vector<PlaylistRisp*> obs;
    explicit Item(std::string name) : n(std::move(name)) {}
    void say(const std::string& s) { *g_log += n + "." + s + ";"; }
    void visible(bool on) override { say(on ? "visible" : "invisible"); }
    void play(const std::string& p) override { say("play(" + p + ")"); }
    void stop(bool b) override { say(b ? "stop(1)" : "stop(0)"); }
    void pause() override { say("pause"); }
    void resume() override { say("resume"); }
    void show() override { say("show"); }
    void hide() override { say("hide"); }
    void addNotifier(PlaylistRisp* o) override {
        for (auto* x : obs)
            if (x == o) return;
        obs.push_back(o);
    }
    void removeNotifier(PlaylistRisp* o) override {
        for (size_t i = 0; i < obs.size(); i++)
            if (obs[i] == o) {
                obs.erase(obs.begin() + (long)i);
                return;
            }
    }
    bool isAnimo() const override { return animo; }
    void animoPlay(const std::string& e, int a) override { say("Play(" + e + "," + std::to_string(a) + ")"); }
    void animoPlay() override { say("Play()"); }
    void finish() {
        auto copy = obs;
        for (auto* o : copy) o->onPlayableFinished(this);
    }
};

struct Unit : objects::PlaylistUnitRisp {
    std::map<std::string, std::unique_ptr<Item>> objects, playables;
    int ret = 0;
    std::string random;
    Item* obj(const std::string& n) { return (objects[n] = std::make_unique<Item>(n)).get(); }
    Item* pl(const std::string& n) { return (playables[n] = std::make_unique<Item>(n)).get(); }
    PlaylistItemRisp* getObject(const std::string& n) override {
        auto it = objects.find(n);
        return it == objects.end() ? nullptr : it->second.get();
    }
    PlaylistItemRisp* getPlayable(const std::string& n) override {
        auto it = playables.find(n);
        return it == playables.end() ? nullptr : it->second.get();
    }
    void addRandomPlayable(PlaylistItemRisp* p, double f, int c, const std::string& s) override {
        random += static_cast<Item*>(p)->n + "," + std::to_string(f) + "," + std::to_string(c) + "," + s + ";";
    }
    void setRetCode(int c) override { ret = c; }
};

struct Notifier : objects::PlaylistNotifierRisp {
    std::string calls;
    bool onPlaylistStarted(PlaylistRisp*) override { return calls += "S", false; }
    bool onPlaylistFinished(PlaylistRisp*) override { return calls += "F", false; }
};

struct Env {
    RispGame game;
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Unit unit;
    Notifier note;
    std::string log;
    std::unique_ptr<PlaylistRisp> pl;
    explicit Env(const std::string& pls) {
        g_log = &log;
        auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_risp_seq2";
        std::filesystem::remove_all(dir);
        platform::vfs().setSaveDir(dir.string());
        platform::vfs().putDir("u");
        platform::vfs().put("u/unit.pls", pls);
        REQUIRE(engine::game().playlistMake);
    }
    void make() { pl = engine::game().playlistMake(eng, &unit, "u"); }
    void tick(int ms) {
        for (int i = 0; i < ms; i++) {
            clk.t += 1;
            eng.timers().poll();
        }
    }
    ~Env() { g_log = nullptr; }
};

}

TEST_CASE("risp seq2: risp's row carries CPlaylist, its get and the creator flag; riu and the others none") {
    const engine::GameProfile& g = engine::rispRow();
    CHECK(g.playlistMake);
    CHECK(g.seqGet);
    CHECK(g.seqCreatorFlagUnset);
    for (const engine::GameProfile* o : {&engine::gameRiwc, &engine::ricRow(), &engine::riuRow()}) {
        CHECK_FALSE(o->playlistMake);
        CHECK_FALSE(o->seqGet);
    }
}

TEST_CASE("risp seq2: CPlaylist loads, plays SHOW / PLAYS / DELAY / ENTER, waits as the dll does (0x10048c20)") {
    Env e("OBJECT=MAIN\nMAIN:SHOW=BG\nMAIN:PLAYS=SND,P1\nMAIN:DELAY=35\nMAIN:FOO=1\nMAIN:ENTER=3");
    e.unit.obj("BG");
    Item* snd = e.unit.pl("SND");
    e.make();
    CHECK_FALSE(e.pl->isLoaded());
    REQUIRE(e.pl->load("unit.pls"));
    e.pl->addNotifier(&e.note);
    e.pl->addNotifier(&e.note);
    e.pl->play();
    CHECK(e.note.calls == "S");
    CHECK(e.log == "BG.visible;");
    // SHOW waits for the canvas
    e.tick(100);
    CHECK(e.log == "BG.visible;");
    e.pl->onCanvasRefreshed();
    CHECK(e.log == "BG.visible;SND.play(P1);");
    CHECK(snd->obs.size() == 1);
    // the playable's finish goes on: DELAY 35 / 10 = 3 timer periods of 10 ms
    snd->finish();
    CHECK(snd->obs.empty());
    CHECK(e.unit.ret == 0);
    e.tick(25);
    CHECK(e.unit.ret == 0);
    e.tick(10);
    // FOO is skipped, ENTER 3: (3 - 1) | 0x100; ENTER ends the pass
    CHECK(e.unit.ret == 0x102);
    CHECK(e.pl->isPlaying());
    CHECK(e.note.calls == "S");
}

TEST_CASE("risp seq2: SHOW's NOWAIT is compared with [0], HIDE's with [1] (0x10048d94, 0x10048eaf)") {
    Env e("OBJECT=A\nA:SHOW=X,NOWAIT\nA:HIDE=X,NOWAIT\nA:HIDE=Y");
    e.unit.pl("X");
    e.unit.obj("Y");
    e.make();
    REQUIRE(e.pl->load("unit.pls"));
    e.pl->play();
    CHECK(e.log == "X.show;");
    e.pl->onCanvasRefreshed();
    CHECK(e.log == "X.show;X.hide;Y.hide;");
    e.pl->onCanvasRefreshed();
    // the end: notify(2), not playing
    CHECK_FALSE(e.pl->isPlaying());
}

TEST_CASE("risp seq2: PLAYA reads [1] twice, stops the animation first, waits for it (0x100490f2)") {
    Env e("OBJECT=A\nA:PLAYA=AN,EV,NOWAIT\nA:PLAYA=AN,NOWAIT\nA:BACK=0");
    Item* an = e.unit.pl("AN");
    e.make();
    REQUIRE(e.pl->load("unit.pls"));
    e.pl->play();
    // [2] NOWAIT is never read: the pass waits for AN
    CHECK(e.log == "AN.stop(1);AN.Play(EV,0);");
    an->finish();
    // [1] NOWAIT goes on with no event: BACK sets 2
    CHECK(e.log == "AN.stop(1);AN.Play(EV,0);AN.stop(1);AN.Play();");
    CHECK(e.unit.ret == 2);
}

TEST_CASE("risp seq2: pause / resume / stop reach the current playable, onTimer does not ask paused (0x10048510)") {
    Env e("OBJECT=A\nA:PLAYS=S,Q\nA:DELAY=10\nA:QUIT=1");
    Item* s = e.unit.pl("S");
    e.make();
    REQUIRE(e.pl->load("unit.pls"));
    e.pl->addNotifier(&e.note);
    e.pl->play();
    e.pl->pause();
    CHECK(e.pl->isPaused());
    // paused: the finish is not taken
    s->finish();
    CHECK(e.unit.ret == 0);
    e.pl->resume();
    e.pl->stop(true);
    CHECK(e.log == "S.play(Q);S.pause;S.resume;S.stop(1);");
    CHECK(e.note.calls == "SF");
    CHECK_FALSE(e.pl->isPlaying());
}

TEST_CASE("risp seq2: play(name) finds the element case blind, RANDOMPLAY goes to the unit in load (0x10048950, 0x10048540)") {
    Env e("OBJECT=A\nA:RANDOMPLAY=R,5,3\nOBJECT=B\nB:EXIT=1");
    e.unit.pl("R");
    e.make();
    REQUIRE(e.pl->load("unit.pls"));
    CHECK(e.unit.random == "R,0.500000,3,3;");
    e.pl->play("b");
    CHECK(e.pl->getLastPlaylist() == "b");
    CHECK(e.unit.ret == 1);
    e.pl->play("none");
    CHECK(e.pl->getLastPlaylist() == "none");
}

TEST_CASE("risp seq2: the copy shares the elements and the notifiers, operator= takes every field (0x1000c440, 0x1000c550)") {
    Env e("OBJECT=A\nA:DELAY=50");
    e.make();
    REQUIRE(e.pl->load("unit.pls"));
    auto c = e.pl->copy();
    CHECK(c->getAllElements() == e.pl->getAllElements());
    e.pl->play();
    auto d = engine::game().playlistMake(e.eng, &e.unit, "u");
    CHECK_FALSE(d->isPlaying());
    d->assign(*e.pl);
    CHECK(d->isPlaying());
    CHECK(d->getLastPlaylist() == "");
    // the copies share pointers; free one so the dtors leave the rest (a double delete in the dll)
    c.reset();
}

TEST_CASE("risp seq2: CSequencedPlayable::get through CXArray::at: '0' is the last child (0x1004e9b0, 0x10063b90)") {
    RispGame g;
    objects::SeqGroup root(nullptr), a(nullptr), b(nullptr);
    root.mode = 3;
    root.events.push_back({"GO", "0"});
    root.children = {&a, &b};
    a.mode = b.mode = 3;
    CHECK(root.get("GO") == &b);
    root.events[0].second = "1";
    CHECK(root.get("GO") == &a);
    // a byte below '0': null, the path ended
    root.events[0].second = "/";
    CHECK(root.get("GO") == nullptr);
}
