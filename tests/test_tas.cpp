// the tas tools' movie (platform/tasmovie.h) and session (platform/tas.h): the text round trip with comments and hand
// edits, the errors with their line, the embedded state, truncation and rerecords, the rewind ring's bounds, the
// export as --events, the moves a game merges
#include "doctest.h"

#include "engine/timers.h"
#include "formats/font.h"
#include "platform/gamebox.h"
#include "platform/gamepicker.h"
#include "platform/msgbox.h"
#include "platform/games.h"
#include "engine/state/container.h"
#include "platform/tas.h"
#include "platform/tasmovie.h"
#include "platform/tasrace.h"
#include "platform/video.h"

#include <SDL3/SDL.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <tuple>
#include <string>

using namespace bloomoo;
using namespace bloomoo::platform;
using namespace bloomoo::platform::tas;
using engine::HostEvent;

static Movie sample() {
    Movie m;
    m.notes = {"risp any% test", "by nobody"};
    m.created = "2026-11-22 01:02:03";
    m.rerecords = 7;
    m.recordSeconds = 75.5;
    m.game = "risp";
    m.build = "1.0.0 c23c5f1a";
    m.strict = true;
    m.time = 1795300000;
    m.data = "index 60b2d3114facb2c9";
    m.passes[0] = {{HostEvent::Move, 400, 300}};
    m.passes[12] = {{HostEvent::Button, 0, 1}, {HostEvent::Move, 401, 300}};
    m.passes[14] = {{HostEvent::Button, 0, 0}, {HostEvent::Key, 28, 1}, {HostEvent::Key, 28, 0}};
    m.passes[90] = {{HostEvent::Touch, 1, 1}, {HostEvent::DblClk, 5, 6}, {HostEvent::Focus, 0, 0}, {HostEvent::Arrive, 0, 0},
                    {HostEvent::Locks, 1, 0}, {HostEvent::Recentre, 7, 8}, {HostEvent::Repeat, 200, 0}};
    m.comments = {{0, "# scene NAWRAKU"}, {14, "// skip the cutscene"}, {120, "# the end"}};
    m.length = 120;
    return m;
}

TEST_CASE("tas movie: text round trip, playtime, comments") {
    Movie m = sample();
    const std::string t = write(m);
    CHECK(t.rfind("# risp any% test\n# by nobody\ncreated 2026-11-22 01:02:03\nrerecords 7\nplaytime 120 passes 0:00:02.000\n"
                  "recordtime 0:01:15.500\n",
                  0) == 0);
    CHECK(t.find("\n---\n# scene NAWRAKU\n0 move 400,300\n12 down move 401,300\n// skip the cutscene\n14 up key 28 keyup 28\n") !=
          std::string::npos);
    CHECK(t.find("90 trdown dbl 5,6 focus off arrive locks 1,0 recentre 7,8 repeat 200\n# the end\nend 120\n") != std::string::npos);
    Movie back;
    std::string why;
    REQUIRE(parse(t, back, why));
    CHECK(write(back) == t);
    CHECK(back.passes == m.passes);
    CHECK(back.rerecords == 7);
    CHECK(back.recordSeconds == doctest::Approx(75.5));
    CHECK(playtime(216000) == "1:00:00.000");
    CHECK(playtime(61) == "0:00:01.016");
}

TEST_CASE("tas movie: hand edits") {
    std::string t = write(sample());
    // a line put in by hand before a lower pass, odd whitespace, a second line of one pass
    const size_t at = t.find("0 move 400,300\n");
    t.insert(at, "\t50   move 1,2   down \n13 up\n12 key 30\n");
    Movie m;
    std::string why;
    REQUIRE(parse(t, m, why));
    REQUIRE(m.at(50));
    CHECK(*m.at(50) == std::vector<HostEvent>{{HostEvent::Move, 1, 2}, {HostEvent::Button, 0, 1}});
    CHECK(*m.at(13) == std::vector<HostEvent>{{HostEvent::Button, 0, 0}});
    // the two lines of pass 12 in the file's order
    CHECK(*m.at(12) == std::vector<HostEvent>{{HostEvent::Key, 30, 1}, {HostEvent::Button, 0, 1}, {HostEvent::Move, 401, 300}});
    // no end line: the last pass with input ends it
    Movie n;
    REQUIRE(parse("game risp\nformat 1\n---\n3 down\n", n, why));
    CHECK(n.length == 4);
}

TEST_CASE("tas movie: errors name their line") {
    Movie m;
    std::string why;
    CHECK_FALSE(parse("game risp\nformat 1\n---\n0 move 1\n", m, why));
    CHECK(why == "line 4: 'move' needs X,Y, not '1'");
    CHECK_FALSE(parse("game risp\nformat 1\n---\n0 jump\n", m, why));
    CHECK(why == "line 4: unknown input 'jump'");
    CHECK_FALSE(parse("game risp\nfoo 1\nformat 1\n---\n", m, why));
    CHECK(why == "line 2: unknown header line 'foo'");
    CHECK_FALSE(parse("game risp\nformat 9\n---\n", m, why));
    CHECK(why == "line 2: format 9 is newer than this build's 3");
    CHECK_FALSE(parse("game risp\nformat 1\n---\nx down\n", m, why));
    CHECK(why == "line 4: a body line starts with its pass number, not 'x'");
    CHECK_FALSE(parse("game risp\nformat 1\n---\n5 down\nend 3\n", m, why));
    CHECK(why.find("past the end") != std::string::npos);
    CHECK_FALSE(parse("game risp\nformat 1\n0 down\n", m, why));
    CHECK(why == "line 3: unknown header line '0'");
}

TEST_CASE("tas movie: the embedded start state") {
    Movie m = sample();
    m.start = Movie::State;
    std::vector<platform::savezip::File> saves = {{"gra.ini", "[x]\ny=1\n", 0}};
    m.state = stateBlob(std::string("not really a state zip \0 with a zero", 37), saves);
    const std::string t = write(m);
    CHECK(t.find("start state\n") != std::string::npos);
    CHECK(t.find("state-codec zip base64\nstate-fnv64 " + hex64(fnv64(m.state)) + "\n") != std::string::npos);
    // the state is the last line, and nothing in the file shows a picture
    const size_t s = t.rfind("\nstate:");
    REQUIRE(s != std::string::npos);
    CHECK(t.find('\n', s + 1) == t.size() - 1);
    Movie back;
    std::string why;
    REQUIRE(parse(t, back, why));
    CHECK(back.state == m.state);
    std::string zip;
    std::vector<platform::savezip::File> got;
    REQUIRE(openBlob(back.state, zip, got, why));
    CHECK(zip == std::string("not really a state zip \0 with a zero", 37));
    REQUIRE(got.size() == 1);
    CHECK(got[0].path == "gra.ini");
    // a damaged state is refused by its hash
    std::string bad = t;
    bad[s + 20] = bad[s + 20] == 'A' ? 'B' : 'A';
    CHECK_FALSE(parse(bad, back, why));
    CHECK(why.find("damaged") != std::string::npos);
    // a power-on movie has no state line
    CHECK(write(sample()).find("state:") == std::string::npos);
    CHECK_FALSE(parse(write(sample()) + "state:AAAA\n", back, why));
    std::string raw;
    for (int n = 0; n < 300; n++) {
        raw.push_back((char)(n * 37));
        std::string b;
        REQUIRE(unbase64(base64(raw), b));
        CHECK(b == raw);
    }
}

TEST_CASE("tas movie: truncation keeps what came before") {
    Movie m = sample();
    truncate(m, 14);
    CHECK(m.length == 14);
    CHECK(m.passes.size() == 2);
    CHECK(m.at(14) == nullptr);
    REQUIRE(m.comments.size() == 1);
    CHECK(m.comments[0].second == "# scene NAWRAKU");
}

TEST_CASE("tas session: a load cuts the movie and counts a rerecord, read-only plays on") {
    Session s;
    s.movie = sample();
    s.mode = Session::Record;
    for (int p = 0; p < 120; p++) s.check(p, "line " + std::to_string(p));
    s.loadedAt(12);
    CHECK(s.movie.length == 12);
    CHECK(s.movie.rerecords == 8);
    CHECK(s.checks.size() == 12);
    CHECK(s.mode == Session::Record);
    s.movie = sample();
    s.readOnly = true;
    s.mode = Session::Record;
    s.loadedAt(12);
    CHECK(s.movie.length == 120);
    CHECK(s.movie.rerecords == 7);
    CHECK(s.mode == Session::Play);
    // the end waits (paused) for the first input, which records on (a rerecord): a read-write playback into the movie
    // played, a read-only one into NAME-fork1.tas; headless (--tas-continue) at once; a checks run's end stops
    s.readOnly = false;
    s.playPath = "/nonexistent-dir/run.tas";
    s.path.clear();
    s.atEnd(0);
    CHECK(s.mode == Session::Play);
    CHECK(s.paused);
    CHECK(s.endWaiting);
    s.resumeAtEnd(0);
    CHECK(s.mode == Session::Record);
    CHECK(!s.paused);
    CHECK(!s.endWaiting);
    CHECK(s.path == "/nonexistent-dir/run.tas");
    CHECK(s.movie.rerecords == 8);
    s.mode = Session::Play;
    s.readOnly = true;
    s.path.clear();
    s.forks = 0;
    s.atEnd(0);
    s.resumeAtEnd(0);
    CHECK(s.mode == Session::Record);
    CHECK(!s.readOnly);
    CHECK(s.path == "/nonexistent-dir/run-fork1.tas");
    CHECK(s.movie.rerecords == 9);
    s.mode = Session::Play;
    s.headless = true;
    s.atEnd(0);
    CHECK(s.mode == Session::Record);
    s.mode = Session::Play;
    s.quitAtEnd = true;
    s.atEnd(0);
    CHECK(s.mode == Session::Play);
    CHECK(s.paused);
}

TEST_CASE("tas session: an enhanced playback (shift) writes nothing, forks nothing, records nothing at its end") {
    Session s;
    s.movie = sample();
    s.mode = Session::Play;
    s.readOnly = true;
    s.enhancedForced = true;
    s.playPath = "/nonexistent-dir/run.tas";
    // ctrl+s: no file, not even one beside it
    std::string why;
    s.ensurePath();
    CHECK(!s.writeMovie(0, why));
    CHECK(why.find("enhanced") != std::string::npos);
    // a fork (shift+f10): still the playback, the movie as it was
    s.path.clear();
    const int64_t len = s.movie.length;
    const uint64_t rr = s.movie.rerecords;
    s.fork(10, 0);
    CHECK(s.mode == Session::Play);
    CHECK(s.movie.length == len);
    CHECK(s.movie.rerecords == rr);
    CHECK(s.path.empty());
    CHECK(s.message.find("enhanced") != std::string::npos);
    // its end: waits (space or esc hands it to the player); a key or a click records nothing
    s.atEnd(0);
    CHECK(s.endWaiting);
    s.resumeAtEnd(0);
    CHECK(s.mode == Session::Play);
    CHECK(s.endWaiting);
    CHECK(s.path.empty());
    CHECK(s.movie.rerecords == rr);
    // a desync is kept as where it parted (the hud says it as a note, app_main's end as no error)
    s.expect = {"a", "b", "c"};
    s.check(0, "a");
    s.check(1, "x");
    CHECK(s.desyncAt == 1);
    // the movie's own header keeps its mode
    CHECK(s.movie.strict);
    CHECK(write(s.movie).find("\nmode strict\n") != std::string::npos);
}

TEST_CASE("tas session: checks report the first desync") {
    Session s;
    s.expect = {"a", "b", "c", "d"};
    s.check(0, "a");
    s.check(1, "b");
    CHECK(s.desyncAt == -1);
    s.check(2, "x");
    s.check(3, "y");
    CHECK(s.desyncAt == 2);
}

TEST_CASE("tas session: the rewind ring is bounded, dense near the playhead, and finds the point before a pass") {
    Session s;
    s.ringMax = 15000;
    for (int64_t p = 30; p <= 3000; p += 30) {
        Point pt;
        pt.used = true;
        pt.next = p;
        pt.blob.assign(1000, 'x');
        s.keep(std::move(pt), p);
    }
    CHECK(s.ringBytes <= 15000);
    REQUIRE(s.ring.size() == 15);
    // every kRingSparse pass kept, the rest the ones nearest the playhead (3000)
    std::vector<int64_t> at;
    for (auto& p : s.ring) at.push_back(p.next);
    CHECK(at == std::vector<int64_t>{300, 600, 900, 1200, 1500, 1800, 2100, 2400, 2700, 2850, 2880, 2910, 2940, 2970, 3000});
    REQUIRE(s.ringAt(2900));
    CHECK(s.ringAt(2900)->next == 2880);
    CHECK(s.ringAt(1000)->next == 900);
    CHECK(s.ringAt(100) == nullptr);
    // a playback's point of a pass seen before takes its place, the later ones stay (the same movie)
    Point again;
    again.next = 1500;
    again.blob = "y";
    s.keep(std::move(again), 1500);
    CHECK(s.ringHas(3000));
    CHECK(s.ringAt(1600)->blob == "y");
    // a cut (a rerecord there): the ones after it go
    s.ringCut(2800);
    CHECK(s.ring.back().next == 2700);
    CHECK(s.ringAt(3000)->next == 2700);
}

TEST_CASE("tas movie: export as --events, the merged moves") {
    Movie m;
    m.game = "risp";
    m.passes[300] = {{HostEvent::Move, 54, 184}};
    m.passes[310] = {{HostEvent::Button, 0, 1}};
    m.passes[316] = {{HostEvent::Touch, 0, 0}, {HostEvent::Key, 57, 1}};
    m.length = 400;
    std::string ev, why;
    REQUIRE(exportEvents(m, 0, ev, why));
    CHECK(ev == "300:move:54,184;310:down;316:up;316:key:57");
    m.passes[320] = {{HostEvent::Button, 1, 1}};
    CHECK_FALSE(exportEvents(m, 0, ev, why));
    CHECK(why == "pass 320: 'rdown' has no --events form");
    // a game that keeps one waiting move: a run of moves is its last one; the others keep every move
    std::vector<HostEvent> e = {{HostEvent::Move, 1, 1}, {HostEvent::Move, 2, 2}, {HostEvent::Button, 0, 1}, {HostEvent::Move, 3, 3},
                                {HostEvent::Move, 4, 4}};
    auto merged = e;
    mergeMoves(merged, true);
    CHECK(merged == std::vector<HostEvent>{{HostEvent::Move, 2, 2}, {HostEvent::Button, 0, 1}, {HostEvent::Move, 4, 4}});
    auto kept = e;
    mergeMoves(kept, false);
    CHECK(kept == e);
}

TEST_CASE("tas keys: the controls and what the game keeps") {
    CHECK(keyOf(SDLK_F2, false) == Key::Pause);
    CHECK(keyOf(SDLK_F5, true) == Key::WriteMovie);
    CHECK(keyOf(SDLK_F9, true) == Key::Back5);
    CHECK(keyOf(SDLK_F1, false) == Key::None);  // the overlay's
    CHECK(keyOf(SDLK_F7, false) == Key::None);  // fast forward's, held
    CHECK(keyOf(SDLK_SPACE, false) == Key::None);
    CHECK(isTasKey(SDLK_ESCAPE));
    Session s;
    std::string why;
    REQUIRE(s.parseKeys("100:save;200:slot:3;300:load;400:back5", why));
    REQUIRE(s.scriptKeys.size() == 4);
    CHECK(s.scriptKeys[1].slot == 3);
    CHECK_FALSE(s.parseKeys("100:jump", why));
}

TEST_CASE("tas: the game box's rows") {
    const Game* g = findGame("risp");
    if (!g) g = findGame("rikn");
    if (!g) return;
    LauncherLook l;
    std::ifstream in(std::filesystem::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(in)), {});
    l.font = formats::loadFnt(d);
    if (!l.font) return;
    GameBox b(*g, l, 800, 600);
    REQUIRE(b.ready());
    b.setTasRows(true);
    auto labels = [&] {
        std::vector<std::string> v;
        for (auto& r : b.modal()->rows()) v.push_back(r.label);
        return v;
    };
    // after the saves' two rows, before the states
    auto v = labels();
    REQUIRE(v.size() >= 5);
    CHECK(v[0] == "download save");
    CHECK(v[1] == "load save");
    CHECK(v[2] == "start tas recording");
    CHECK(v[3] == "play tas recording...");
    CHECK(v[4] == "save state");
    // the five finger tap's box: the states alone, no tas rows
    b.open(1000, 0, 0, true);
    for (auto& s : labels()) CHECK(s.find("tas") == std::string::npos);
    b.close();
    // a row's press is the loop's, once
    b.open(1000, 0, 0);
    b.press("tas:play");
    CHECK(b.takeTas() == "play");
    CHECK(b.takeTas().empty());
    b.close();
    b.open(1000, 0, 0);
    CHECK(b.modal()->title() == "saves");
}

TEST_CASE("tas: the play anyway box") {
    LauncherLook l;
    std::ifstream in(std::filesystem::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(in)), {});
    l.font = formats::loadFnt(d);
    if (!l.font) return;
    auto make = [&] { return std::make_unique<MsgBoxPane>(l, "tas movie", "recorded by 1.0.0 x\n\nplay it anyway?", 800, 600, std::vector<std::string>{"play anyway", "cancel"}); };
    // enter with nothing lit: the first, play anyway
    auto a = make();
    a->key(SDLK_RETURN);
    CHECK(a->closed());
    CHECK(a->choice() == 0);
    // escape: cancel
    auto b = make();
    b->key(SDLK_ESCAPE);
    CHECK(b->choice() == -1);
    // the arrows to the second, enter
    auto c = make();
    c->key(SDLK_DOWN);
    c->key(SDLK_DOWN);
    c->key(SDLK_RETURN);
    CHECK(c->closed());
    CHECK(c->choice() == 1);
    // a click outside the pane: cancel, as the launcher's panes take it
    auto e = make();
    e->pointer(1, 5, 5);
    e->pointer(2, 5, 5);
    CHECK(e->choice() == -1);
    // the movie's mismatch: a build of its own is said
    Movie m;
    m.game = "risp";
    m.build = "0.0.1 deadbeef";
    CHECK(mismatch(m, "/nonexistent").find("recorded by 0.0.1 deadbeef") != std::string::npos);
    m.build = buildText();
    CHECK(mismatch(m, "/nonexistent").empty());
}

TEST_CASE("tas keys: the ctrl alternates and the help line") {
    std::map<int, std::pair<int, int>> held;
    auto key = [&](bool down, SDL_Scancode sc, SDL_Keycode k, int mod) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = sc;
        e.key.key = k;
        e.key.mod = (SDL_Keymod)mod;
        const bool dropped = ctrlKeys(e, held);
        return std::make_tuple(dropped, (int)e.key.key, (int)e.key.mod);
    };
    CHECK(key(true, SDL_SCANCODE_2, SDLK_2, SDL_KMOD_LCTRL) == std::make_tuple(false, (int)SDLK_F2, 0));
    CHECK(key(false, SDL_SCANCODE_2, SDLK_2, 0) == std::make_tuple(false, (int)SDLK_F2, 0));  // its release, ctrl let go first
    CHECK(key(true, SDL_SCANCODE_9, SDLK_9, SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT) == std::make_tuple(false, (int)SDLK_F9, (int)SDL_KMOD_LSHIFT));
    CHECK(keyOf(SDLK_F9, true) == Key::Back5);
    CHECK(key(true, SDL_SCANCODE_S, SDLK_S, SDL_KMOD_LCTRL) == std::make_tuple(false, (int)SDLK_F5, (int)SDL_KMOD_LSHIFT));
    CHECK(keyOf(SDLK_F5, true) == Key::WriteMovie);
    CHECK(std::get<1>(key(true, SDL_SCANCODE_E, SDLK_E, SDL_KMOD_LCTRL)) == (int)SDLK_F10);
    CHECK(keyOf(SDLK_F10, false) == Key::ReadOnly);
    CHECK(key(true, SDL_SCANCODE_K, SDLK_K, SDL_KMOD_LCTRL) == std::make_tuple(false, (int)SDLK_F10, (int)SDL_KMOD_LSHIFT));
    CHECK(keyOf(SDLK_F10, true) == Key::Fork);
    CHECK(std::get<1>(key(true, SDL_SCANCODE_MINUS, SDLK_MINUS, SDL_KMOD_LCTRL)) == (int)SDLK_F11);
    CHECK(std::get<1>(key(true, SDL_SCANCODE_EQUALS, SDLK_EQUALS, SDL_KMOD_LCTRL)) == (int)SDLK_F12);
    // the ctrl keys alone are dropped, a key without ctrl is the game's as it was
    CHECK(std::get<0>(key(true, SDL_SCANCODE_LCTRL, SDLK_LCTRL, SDL_KMOD_LCTRL)));
    CHECK(key(true, SDL_SCANCODE_2, SDLK_2, 0) == std::make_tuple(false, (int)SDLK_2, 0));
    CHECK(key(true, SDL_SCANCODE_A, SDLK_A, SDL_KMOD_LCTRL) == std::make_tuple(false, (int)SDLK_A, (int)SDL_KMOD_LCTRL));
    // the controls in plain words, a line an action (the key, then what it does), a recording's keys or a playback's
    const std::string h = keyHelp(false), hp = keyHelp(true);
    auto has = [](const std::string& t, const std::string& key, const std::string& what) {
        const size_t a = t.find("  " + key + " ");
        return a != std::string::npos && t.find(what, a) == t.find_first_not_of(' ', a + 2 + key.size());
    };
    CHECK(h.rfind("-- recording --\n", 0) == 0);
    CHECK(has(h, "F2 / Ctrl+2", "pause / go on"));
    CHECK(has(h, "Ctrl+S / Shift+F5", "write the movie to its file"));
    CHECK(has(h, "Shift+F4 / Ctrl+Shift+4", "quit and start the game again (relaunch)"));
    CHECK(h.find("Space") == std::string::npos);
    CHECK(hp.rfind("-- playback --\n", 0) == 0);
    CHECK(has(hp, "Esc", "play on yourself from here (nothing recorded)"));
    CHECK(has(hp, "Shift + play tas", "enhanced mode, may not match"));
    CHECK(hp.find("\n-- seeking --\n") != std::string::npos);
    CHECK(has(hp, "Right / Left", "5 s on / back (Shift: 1 s)"));
    CHECK(has(hp, "Space / Esc", "play on yourself (nothing recorded)"));
    CHECK(hp.find("\n-- race --\n") != std::string::npos);
    CHECK(has(hp, "Tab", "race the movie from here (yours left, its right)"));
    CHECK(has(hp, "hold Tab 3 s", "back to the playback"));
    CHECK(hp.find("F2 / Ctrl+2") == std::string::npos);
    // the keys' column: what they do starts at the same place on every line of a mode
    for (const std::string* t : {&h, &hp}) {
        size_t a = 0, col = 0;
        while (a <= t->size()) {
            size_t b = t->find('\n', a);
            if (b == std::string::npos) b = t->size();
            const std::string l = t->substr(a, b - a);
            CHECK(l.size() <= 72);  // short lines
            if (l.rfind("--", 0) != 0) {
                const size_t c = l.find("  ", 2 + 1);
                const size_t w = l.find_first_not_of(' ', c);
                if (!col) col = w;
                CHECK(w == col);
            }
            a = b + 1;
        }
    }
    // the key lines stacked above the full overlay's input row, neither over the seek bar, in a 800 x 600 and a
    // 640 x 480 picture
    int nl = 1, wide = 0, cur = 0;
    for (char c : hp) {
        if (c == '\n') nl++, cur = 0;
        else wide = std::max(wide, ++cur);
    }
    for (auto [w, ht] : {std::pair{800, 600}, std::pair{640, 480}}) {
        const gfx::Rect a = keyHelpRect(w, ht, nl, wide), b = inputRowRect(w, ht);
        CHECK(a.y1 <= b.y0);
        CHECK(a.y0 >= 0);
        CHECK(b.y1 <= ht - kBarH);
        CHECK(a.x1 <= w);
    }
    CHECK(isPlayKey(SDLK_LEFT));
    CHECK(isPlayKey(SDLK_SPACE));
    CHECK(!isPlayKey(SDLK_F2));
}

TEST_CASE("tas: a key no code stands for is not recorded, and plays as nothing in a movie of before") {
    // the recorder: the mac's command key comes as code 0 (keymap.cpp dikFromSdl), the game never gets it
    engine::ManualClock clock;
    engine::Input in(clock);
    std::vector<HostEvent> taken;
    in.tap = [&](const HostEvent& e) { taken.push_back(e); };
    in.gate = engine::HostGate::Record;
    in.key(0, true);
    in.key(0, false);
    in.key(256, true);
    in.mouseButton(3, true);
    in.touchButton(-1, true);
    CHECK(taken.empty());
    in.key(57, true);
    REQUIRE(taken.size() == 1);
    CHECK(taken[0] == HostEvent{HostEvent::Key, 57, 1});
    // a movie of before with "key 0": read, written back the same, applied as nothing
    const std::string t = "game riu\nformat 1\n---\n8595 key 0\n8604 keyup 0 repeat 0\nend 9000\n";
    Movie m;
    std::string why;
    REQUIRE(parse(t, m, why));
    REQUIRE(m.at(8595));
    CHECK(*m.at(8595) == std::vector<HostEvent>{{HostEvent::Key, 0, 1}});
    Movie back;
    REQUIRE(parse(write(m), back, why));
    CHECK(write(back) == write(m));
    in.gate = engine::HostGate::Open;
    in.apply({HostEvent::Key, 0, 1});
    CHECK_FALSE(in.anyKeyDown());
    CHECK_FALSE(parse("game riu\nformat 1\n---\n1 key 256\n", m, why));
    CHECK(why == "line 4: 'key' needs a key code 0..255, not '256'");
}

TEST_CASE("tas checks: a picture's hash alone is no desync; a recording on from a pass forgets the played verdict") {
    const std::string a = "10 clock 170 rand 00000000/0 mouse 1,2 scene S screen aaaa";
    CHECK(differingFields(a, "10 clock 170 rand 00000000/0 mouse 1,2 scene S screen bbbb") == "screen");
    CHECK(differingFields(a, "10 clock 171 rand 00000001/1 mouse 1,2 scene S screen aaaa") == "clock, rand");
    CHECK(differingFields(a, a + " state 12") == "state");
    Session s;
    s.expect = {a, a, a, a};
    s.check(0, a);
    s.check(1, "1 clock 170 rand 00000000/0 mouse 1,2 scene S screen bbbb");
    CHECK(s.desyncAt == -1);
    CHECK(s.screenDiffAt == 1);
    s.check(2, "2 clock 999 rand 00000000/0 mouse 1,2 scene S screen aaaa");
    CHECK(s.desyncAt == 2);
    CHECK(s.desyncWhat == "clock");
    s.movie.length = 3;
    s.mode = Session::Play;
    s.fork(3, 0);
    CHECK(s.desyncAt == -1);
    CHECK(s.screenDiffAt == -1);
    CHECK(s.expect.size() == 3);
}

TEST_CASE("tas hud: the input roll is at most 5 lines, a pass's inputs at most 5") {
    // 2 past (grey), the next (yellow), 2 coming
    Movie m;
    for (int64_t p = 10; p <= 200; p += 10) m.passes[p] = {HostEvent{HostEvent::Move, (int)p, 1}};
    auto r = inputRoll(m, 100);
    REQUIRE(r.size() == 5);
    CHECK(r[0].pass == 80);
    CHECK(r[1].pass == 90);
    CHECK(r[2].pass == 100);
    CHECK(r[3].pass == 110);
    CHECK(r[4].pass == 120);
    CHECK(!r[0].next);
    CHECK(!r[1].next);
    CHECK(r[2].next);
    CHECK(!r[3].next);
    // the next between two lines: the first after it is yellow
    r = inputRoll(m, 105);
    REQUIRE(r.size() == 5);
    CHECK(r[1].pass == 100);
    CHECK(r[2].pass == 110);
    CHECK(r[2].next);
    // at the start and the end: fewer
    CHECK(inputRoll(m, 0).size() == 3);
    CHECK(inputRoll(m, 0)[0].next);
    CHECK(inputRoll(m, 1000).size() == 2);
    CHECK(inputRoll(Movie{}, 5).empty());
    // a pass of 8 inputs: 5 of them, then "+3 more"
    std::vector<HostEvent> many;
    for (int i = 0; i < 8; i++) many.push_back(HostEvent{HostEvent::Key, 30 + i, 1});
    const std::string t = hudInputs(many);
    CHECK(t == eventsText({many.begin(), many.begin() + 5}) + " +3 more");
    CHECK(hudInputs({many.begin(), many.begin() + 5}) == eventsText({many.begin(), many.begin() + 5}));
    CHECK(hudInputs({}) == "-");
    m.passes[100] = many;
    CHECK(inputRoll(m, 100)[2].text.find(" +3 more") != std::string::npos);
}

TEST_CASE("tas movie: keyframes at the bottom, above the state, cut with the movie") {
    // the keyframe lines: "keyframes build B data D", then "keyframe P HASH BASE64", ordered by pass, the state:
    // line last; a movie without them is format 1 (older builds read it)
    Movie m = sample();
    CHECK(write(m).find("\nformat 1\n") != std::string::npos);
    m.start = Movie::State;
    m.state = "the start's blob";
    for (int64_t p : {30, 60, 90}) {
        Keyframe k;
        k.pass = p;
        k.hash = 0x0123456789abcdefull + (uint64_t)p;
        k.build = "1.0.0 c23c5f1a";
        k.data = "index 60b2d3114facb2c9";
        k.blob = std::string("blob of ") + std::to_string(p) + std::string(1, '\0') + "\xff";
        m.keyframes.push_back(k);
    }
    m.keyframes[2].build = "1.0.1 deadbeef";
    const std::string t = write(m);
    CHECK(t.find("\nformat 3\n") != std::string::npos);
    const size_t end = t.find("\nend 120\n"), k0 = t.find("\nkeyframes build 1.0.0 c23c5f1a data index 60b2d3114facb2c9\nkeyframe 30 0123456789abce0d "),
                 k2 = t.find("\nkeyframes build 1.0.1 deadbeef data index 60b2d3114facb2c9\nkeyframe 90 "), st = t.find("\nstate:");
    CHECK(end != std::string::npos);
    CHECK(k0 > end);
    CHECK(k2 > k0);
    CHECK(st > k2);
    CHECK(t.substr(st + 1).find('\n') == t.size() - st - 2);  // the state: line the last
    Movie back;
    std::string why;
    REQUIRE(parse(t, back, why));
    REQUIRE(back.keyframes.size() == 3);
    for (size_t i = 0; i < 3; i++) {
        CHECK(back.keyframes[i].pass == m.keyframes[i].pass);
        CHECK(back.keyframes[i].hash == m.keyframes[i].hash);
        CHECK(back.keyframes[i].build == m.keyframes[i].build);
        CHECK(back.keyframes[i].data == m.keyframes[i].data);
        CHECK(back.keyframes[i].blob == m.keyframes[i].blob);
    }
    CHECK(write(back) == t);
    // a cut drops the ones past it and keeps the one at it (the state before its pass)
    truncate(back, 60);
    REQUIRE(back.keyframes.size() == 2);
    CHECK(back.keyframes.back().pass == 60);
    truncate(back, 59);
    CHECK(back.keyframes.size() == 1);
    // what is refused, by its line
    auto refused = [&](const std::string& from, const std::string& to) {
        std::string x = t;
        const size_t at = x.find(from);
        REQUIRE(at != std::string::npos);
        x.replace(at, from.size(), to);
        Movie b;
        std::string w;
        return !parse(x, b, w) && w.rfind("line ", 0) == 0 ? w : std::string();
    };
    CHECK(refused("keyframe 30 ", "keyframe 300 ") != "");    // past the end
    CHECK(refused("keyframe 60 ", "keyframe 20 ") != "");     // not in order
    CHECK(refused("keyframes build 1.0.0 c23c5f1a data", "keyframes build 1.0.0 c23c5f1a") != "");
    CHECK(refused("keyframe 30 0123456789abce0d ", "keyframe 30 0123 ") != "");
    // nothing after the state: line, keyframes included
    {
        std::string x = t + "keyframe 100 0123456789abcdef QUJD\n";
        Movie b;
        std::string w;
        CHECK(!parse(x, b, w));
    }
    // a movie of no start state: the keyframes are the bottom
    Movie p = sample();
    p.keyframes = {m.keyframes[0]};
    Movie pb;
    REQUIRE(parse(write(p), pb, why));
    CHECK(pb.keyframes.size() == 1);
    CHECK(write(p).substr(write(p).size() - 1) == "\n");
}

TEST_CASE("tas session: keyframes seed the seeks, a cut drops the ones past it") {
    Session s;
    s.movie = sample();
    Point r;
    r.used = true;
    r.next = 40;
    r.blob = "ring";
    s.keep(r, 40);
    s.keyframes[30].blob = "k30";
    s.keyframes[60].blob = "k60";
    s.keyframes[60].hash = 7;
    // the newest of the ring's and the keyframes' at or before the pass
    CHECK(s.pointAt(20) == nullptr);
    CHECK(s.pointAt(35)->blob == "k30");
    CHECK(s.pointAt(35)->keyframe);
    CHECK(s.pointAt(45)->blob == "ring");
    CHECK(!s.pointAt(45)->keyframe);
    CHECK(s.pointAt(70)->blob == "k60");
    CHECK(s.pointAt(70)->keyHash == 7);
    // a file's keyframe met by the replay: the same hash checks it, another drops it
    s.keyframes[60].fromFile = true;
    CHECK(s.checkKeyframe(60, 7, 0));
    CHECK(s.keyframes[60].checked);
    s.keyframes[30].hash = 1;
    CHECK(!s.checkKeyframe(30, 2, 0));
    CHECK(!s.keyframes.count(30));
    // a rerecord at 60: the one at 60 stays (its hash taken again after its pass), the later ones go
    s.keyframes[90].blob = "k90";
    s.ringCut(60);
    CHECK(s.keyframes.count(60));
    CHECK(s.keyframes[60].hashPending);
    CHECK(!s.keyframes.count(90));
}

TEST_CASE("tas hud: two rolls, the moves on the right, the rest left of them, each of its own kind") {
    // a long run of moves does not push the clicks out of the left roll
    Movie m;
    for (int64_t p = 0; p < 400; p++) m.passes[p] = {HostEvent{HostEvent::Move, (int)p, 1}};
    m.passes[50].push_back(HostEvent{HostEvent::Button, 0, 1});
    m.passes[56].push_back(HostEvent{HostEvent::Button, 0, 0});
    m.passes[300].push_back(HostEvent{HostEvent::Key, 57, 1});
    m.passes[350] = {HostEvent{HostEvent::Relaunch, 0, 0}};
    m.passes[390].push_back(HostEvent{HostEvent::Focus, 0, 0});
    auto rest = inputRoll(m, 200, RollKind::Rest);
    REQUIRE(rest.size() == 5);
    CHECK(rest[0].pass == 50);
    CHECK(rest[1].pass == 56);
    CHECK(rest[2].pass == 300);
    CHECK(rest[2].next);
    CHECK(rest[3].pass == 350);
    CHECK(rest[4].pass == 390);
    for (auto& r : rest) CHECK(r.text.find("move") == std::string::npos);
    auto moves = inputRoll(m, 200, RollKind::Moves);
    REQUIRE(moves.size() == 5);
    CHECK(moves[0].pass == 198);
    CHECK(moves[2].pass == 200);
    CHECK(moves[2].next);
    CHECK(moves[4].pass == 202);
    // pass 50 has a move and a click: each roll shows its own of them
    auto m50 = inputRoll(m, 50, RollKind::Moves), r50 = inputRoll(m, 50, RollKind::Rest);
    CHECK(m50[2].text == "move 50,1");
    CHECK(r50[0].pass == 50);
    CHECK(r50[0].text == eventsText({HostEvent{HostEvent::Button, 0, 1}}));
    // where they are: side by side, apart, never over the seek bar or the buttons and keys line
    for (int w : {640, 800}) {
        const int h = 600;
        const RollRect a = rollRect(w, RollKind::Rest), b = rollRect(w, RollKind::Moves);
        CHECK(a.x1 < b.x0);
        CHECK(b.x1 <= w);
        CHECK(a.x0 >= 0);
        const gfx::Rect keys = inputRowRect(w, h);
        CHECK(a.y1 < keys.y0);
        CHECK(b.y1 < h - kBarH);
        // (the debug overlay's tas key lines, twenty of them)
        CHECK(a.y1 < keyHelpRect(w, h, 20, 100).y0);
        CHECK(a.chars * 6 + 4 <= a.x1 - a.x0);
        CHECK(b.chars * 6 + 4 <= b.x1 - b.x0);
    }
}

TEST_CASE("tas keyframes: a delta against the one before, and back") {
    // the sections that stayed are not written, one of the same
    // length goes as its xor, another one whole; the save folder's files that changed, came or went
    using engine::state::Section;
    auto stateZip = [](const std::vector<Section>& secs, int64_t at) {
        const std::vector<uint8_t> bin = engine::state::packBin(secs);
        std::vector<savezip::Entry> e;
        e.push_back({"state.json", "{\"format\":1,\"game\":\"risp\",\"savedAt\":" + std::to_string(at) + "}", 0, false});
        e.push_back({"state.bin", std::string(bin.begin(), bin.end()), 0, false});
        return savezip::writeZip(e, true);
    };
    auto sec = [](const char* tag, std::string data) {
        Section s;
        s.tag = engine::state::tagOf(tag);
        s.data.assign(data.begin(), data.end());
        return s;
    };
    const std::string big(5000, 'a');
    std::vector<Section> a = {sec("HEAD", "head"), sec("PIXL", big), sec("VARS", "x=1"), sec("GAME", "g")};
    std::vector<Section> b = {sec("HEAD", "head"), sec("PIXL", big), sec("VARS", "x=2"), sec("GAME", "longer game")};
    b[1].data[100] = 'b';
    const std::string blobA = stateBlob(stateZip(a, 100), {{"template.ini", "one", 0}, {"gone.txt", "bye", 0}, {"same.txt", "s", 0}});
    const std::string blobB = stateBlob(stateZip(b, 200), {{"template.ini", "two", 0}, {"new.txt", "hi", 0}, {"same.txt", "s", 0}});
    const std::string d = keyDelta(blobA, blobB, 600);
    REQUIRE(!d.empty());
    std::vector<savezip::Entry> e;
    std::string why;
    REQUIRE(savezip::readZip(d, e, why));
    std::map<std::string, std::string> m;
    for (auto& x : e) m[x.name] = x.data;
    CHECK(m["kf"] == "base 600\n");
    CHECK(m["sections"].find(" s 4\n") != std::string::npos);  // HEAD the same
    CHECK(m["sections"].find(" x 5000\n") != std::string::npos);  // PIXL one byte changed: its xor
    CHECK(m["sections"].find(" f 11\n") != std::string::npos);  // GAME of another length: whole
    CHECK(!m.count("sec/0"));
    CHECK(m.count("saves/template.ini"));
    CHECK(m.count("saves/new.txt"));
    CHECK(!m.count("saves/same.txt"));
    CHECK(m["gone"] == "gone.txt\n");
    // back: the same state and folder as B
    std::string full;
    REQUIRE(keyApply(blobA, d, full, why));
    std::string zb, zf;
    std::vector<savezip::File> sb, sf;
    REQUIRE(openBlob(blobB, zb, sb, why));
    REQUIRE(openBlob(full, zf, sf, why));
    std::vector<savezip::Entry> eb, ef;
    REQUIRE(savezip::readZip(zb, eb, why));
    REQUIRE(savezip::readZip(zf, ef, why));
    REQUIRE(eb.size() == ef.size());
    for (size_t i = 0; i < eb.size(); i++) {
        CHECK(eb[i].name == ef[i].name);
        CHECK(eb[i].data == ef[i].data);
    }
    std::map<std::string, std::string> fb, ff;
    for (auto& f : sb) fb[f.path] = f.data;
    for (auto& f : sf) ff[f.path] = f.data;
    CHECK(fb == ff);
    // the first one against nothing: every section whole; a wrong base refuses
    const std::string d0 = keyDelta("", blobA, 0);
    REQUIRE(keyApply("", d0, full, why));
    CHECK(!keyApply("", d, full, why));
    // a movie's keyframes written as deltas and read back whole
    Movie mv = sample();
    mv.keyframes = {Keyframe{30, 1, "b", "d", blobA}, Keyframe{60, 2, "b", "d", blobB}};
    Movie w = mv;
    deltaKeyframes(w);
    Movie r;
    REQUIRE(parse(write(w), r, why));
    std::string rw;
    resolveKeyframes(r, rw);
    CHECK(rw.empty());
    REQUIRE(r.keyframes.size() == 2);
    REQUIRE(openBlob(r.keyframes[1].blob, zf, sf, why));
    REQUIRE(savezip::readZip(zf, ef, why));
    CHECK(ef[1].data == eb[1].data);
}

TEST_CASE("tas keyframes: the screen as a lossless webp gives back every 16-bit pixel") {
    // 5, 6, 5 bits to 8 by replication and back, all 65536 values,
    // in a picture of the games' size and an odd one
    for (auto [w, h] : {std::pair{800, 600}, std::pair{257, 255}}) {
        gfx::Surface s;
        s.resize(w, h);
        for (size_t i = 0; i < s.px.size(); i++) s.px[i] = (uint16_t)(i * 40503u + (i >> 16) * 7u);
        for (uint32_t v = 0; v < 65536 && v < s.px.size(); v++) s.px[v] = (uint16_t)v;
        const std::string webp = screenWebp(s);
        REQUIRE(!webp.empty());
        gfx::Surface back;
        REQUIRE(screenFromWebp(webp, back));
        CHECK(back.w == s.w);
        CHECK(back.h == s.h);
        CHECK(back.px == s.px);
    }
    // in a blob beside the state, out again
    gfx::Surface s;
    s.resize(800, 600);
    for (size_t i = 0; i < s.px.size(); i++) s.px[i] = (uint16_t)(i % 65536);
    const std::string blob = stateBlob("state", {{"a.ini", "x", 0}}, screenWebp(s));
    std::string zip, why, webp;
    std::vector<savezip::File> saves;
    REQUIRE(openBlob(blob, zip, saves, why, &webp));
    CHECK(zip == "state");
    REQUIRE(saves.size() == 1);
    gfx::Surface back;
    REQUIRE(screenFromWebp(webp, back));
    CHECK(back.px == s.px);
}

// the race side by side (tasrace.h raceSplit): the
// player's picture on the left, the ghost's on the right, each whole but for the small names at their bottom left
TEST_CASE("tas race: the split picture, the player's left, the ghost's right") {
    gfx::Surface mine, ghost, out;
    mine.resize(800, 600), ghost.resize(800, 600);
    for (int y = 0; y < 600; y++)
        for (int x = 0; x < 800; x++) {
            mine.px[(size_t)y * 800 + x] = (uint16_t)(x * 7 + y * 3 + 1);
            ghost.px[(size_t)y * 800 + x] = (uint16_t)(0x8000 | (x * 5 + y * 11));
        }
    CHECK(raceView() == RaceView::Split);
    raceSplit(out, mine, ghost);
    REQUIRE(out.w == 1600);
    REQUIRE(out.h == 600);
    // the names' boxes: x 2 .. 2 + 3 * 6 + 6 of each half, y 586 .. 598
    auto label = [](int x, int y) { return x >= 2 && x < 26 && y >= 586 && y < 598; };
    int differ = 0, labelled = 0;
    for (int y = 0; y < 600; y++)
        for (int x = 0; x < 800; x++) {
            const uint16_t l = out.px[(size_t)y * 1600 + x], r = out.px[(size_t)y * 1600 + 800 + x];
            if (label(x, y)) {
                labelled += l != mine.px[(size_t)y * 800 + x];
                labelled += r != ghost.px[(size_t)y * 800 + x];
                continue;
            }
            differ += l != mine.px[(size_t)y * 800 + x];
            differ += r != ghost.px[(size_t)y * 800 + x];
        }
    CHECK(differ == 0);
    CHECK(labelled > 100);  // "you" and "TAS" on their black boxes
    // the two names differ
    bool namesDiffer = false;
    for (int y = 586; y < 598; y++)
        for (int x = 2; x < 26; x++) namesDiffer |= out.px[(size_t)y * 1600 + x] != out.px[(size_t)y * 1600 + 800 + x];
    CHECK(namesDiffer);
    // no ghost frame yet (or one of another size): its half black
    gfx::Surface none;
    raceSplit(out, mine, none);
    REQUIRE(out.w == 1600);
    int lit = 0;
    for (int y = 0; y < 580; y++)
        for (int x = 800; x < 1600; x++) lit += out.px[(size_t)y * 1600 + x] != 0;
    CHECK(lit == 0);
    CHECK(out.px[(size_t)300 * 1600 + 400] == mine.px[(size_t)300 * 800 + 400]);
}

// the player's mouse on the split picture (tasrace.h raceMouse): only the left half is the player's game. through a
// window that shows the 1600 x 600 picture at another scale than 1:1 (an 800 x 600 window: half size, fit; a
// 1000 x 700 one on a 2x display), a point of the left half is the game's pixel under it, one of the right half is on
// the tas: its move goes to the game's right edge, its press is left out
TEST_CASE("tas race: the mouse through the split picture at a non-1:1 scale") {
    struct Win {
        int ww, wh;
        float density;
        Scaling mode;
    };
    for (const Win& w : {Win{800, 600, 1, Scaling::Fit}, Win{800, 600, 1, Scaling::Integer}, Win{1000, 700, 2, Scaling::Integer},
                         Win{1000, 700, 2, Scaling::Fit}, Win{1280, 720, 1.5f, Scaling::Fit}}) {
        const int pw = (int)(w.ww * w.density), ph = (int)(w.wh * w.density);
        const SDL_FRect dst = pictureRect(pw, ph, 1600, 600, w.mode);
        const int mode = (int)w.mode;
        CAPTURE(w.ww);
        CAPTURE(w.wh);
        CAPTURE(w.density);
        CAPTURE(mode);
        CAPTURE(dst.w);
        CAPTURE(dst.h);
        // the whole picture fits, its shape kept (letterboxed)
        CHECK(dst.w <= pw);
        CHECK(dst.h <= ph);
        CHECK(std::abs(dst.w / dst.h - 1600.0f / 600.0f) < 0.01f);
        CHECK(std::abs(dst.w * w.ww / pw - 1600.0f) > 1);  // not 1:1 (window points a picture pixel) in any of these
        for (auto [gx0, gy0] : {std::pair{0, 0}, std::pair{123, 456}, std::pair{400, 300}, std::pair{799, 599}, std::pair{650, 20}}) {
            // the middle of the game's pixel in window points, and back: the same pixel, on the player's half
            float wx = 0, wy = 0;
            pictureToWindow(gx0, gy0, w.ww, w.wh, pw, ph, 1600, 600, w.mode, wx, wy);
            int gx = -1, gy = -1;
            CHECK(windowToPicture(wx, wy, w.ww, w.wh, pw, ph, 1600, 600, w.mode, gx, gy));
            const RaceMouse m = raceMouse(gx, 800);
            CHECK(!m.onTas);
            CHECK(m.x == gx0);
            CHECK(gy == gy0);
        }
        // a window point by hand: a quarter across the picture is the game's x 400, three quarters across is the tas's
        // x 400 (x 1200 of the picture)
        const float y = (dst.y + dst.h / 2 + 0.1f) * w.wh / ph;
        int gx = -1, gy = -1;
        windowToPicture((dst.x + dst.w * 0.25f + 0.1f) * w.ww / pw, y, w.ww, w.wh, pw, ph, 1600, 600, w.mode, gx, gy);
        CHECK(gx == 400);
        CHECK(gy == 300);
        CHECK(!raceMouse(gx, 800).onTas);
        windowToPicture((dst.x + dst.w * 0.75f + 0.1f) * w.ww / pw, y, w.ww, w.wh, pw, ph, 1600, 600, w.mode, gx, gy);
        CHECK(gx == 1200);
        const RaceMouse t = raceMouse(gx, 800);
        CHECK(t.onTas);
        CHECK(t.x == 799);
    }
    // the edge between the two halves
    CHECK(!raceMouse(799, 800).onTas);
    CHECK(raceMouse(800, 800).onTas);
    CHECK(raceMouse(800, 800).x == 799);
    CHECK(raceMouse(1599, 800).x == 799);
    // off the picture on the left (the black around it) stays as it is, as the game takes a mouse over the bars
    CHECK(!raceMouse(-5, 800).onTas);
    CHECK(raceMouse(-5, 800).x == -5);
}
