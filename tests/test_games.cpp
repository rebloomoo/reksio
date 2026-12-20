// the game table, the launcher's layout and input, the per game parts of the vfs, and the matcher
// of sounds two games share
#include <doctest.h>

#include "audio/opusdec.h"
#include "audio/pcm.h"
#include "formats/ann.h"
#include "formats/font.h"
#include "formats/image.h"
#include "formats/webpframes.h"
#include "gfx/surface.h"
#include "platform/gamepicker.h"
#include "platform/games.h"
#include "platform/video.h"
#include "platform/vfs.h"
#include "audio/mixer.h"

#include <SDL3/SDL.h>
#include "tools/assetpack/ogg.h"
#include "tools/assetpack/recode.h"
#include "tools/assetpack/soundmatch.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <thread>

using namespace bloomoo;
using namespace bloomoo::platform;
namespace fs = std::filesystem;

// the engine tests are written against rikn's data and names, whichever games the build has
static const int kRiknForTests = (setCurrentGame(*findGame("rikn")), 0);

TEST_CASE("games: the table") {
    auto& all = allGames();
    REQUIRE(all.size() >= 2);
    std::set<std::string> keys, dirs, saves;
    for (auto& g : all) {
        CHECK(keys.insert(g.key).second);
        CHECK(dirs.insert(g.dataDir).second);
        CHECK(saves.insert(g.webSaveDir).second);
        CHECK(findGame(g.key) == &g);
        CHECK_FALSE(g.title.empty());
        CHECK_FALSE(g.folder.empty());
        CHECK_FALSE(g.exe.empty());
    }
    // what is on people's machines already stays where it is
    const Game* n = findGame("RIKN");
    REQUIRE(n);
    CHECK(n->id == GameId::rikn);
    CHECK(n->title == "Reksio i Kapitan Nemo");
    CHECK(n->dataDir == "rikn");
    CHECK(n->webSaveDir == "/save-rikn");
    CHECK(n->folder == "RiKN-Patched");
    CHECK(n->exe == "nemo.exe");
    CHECK(n->cnvPack() == "rikn_cnv.bin");
    CHECK_FALSE(n->matchSounds);
    const Game* k = findGame("RiKwA");
    REQUIRE(k);
    CHECK(k->id == GameId::rikwa);
    CHECK(k->title == "Reksio i Kretes w Akcji");
    CHECK(k->dataDir == "rikwa");
    CHECK(k->folder == "RiKwA-Patched");
    CHECK(k->exe == "Rex5.exe");
    CHECK(k->cnvPack() == "rikwa_cnv.bin");
    CHECK(k->matchSounds);
    CHECK_FALSE(k->exactSounds);
    CHECK_FALSE(n->exactSounds);
    const Game* c = findGame("riwc");
    REQUIRE(c);
    CHECK(c->exactSounds);
    CHECK_FALSE(c->matchSounds);
    CHECK(findGame("nosuch") == nullptr);
    CHECK_FALSE(builtGames().empty());
    CHECK(builtGames().front()->built);
}

TEST_CASE("games: which game is running") {
    const Game& before = currentGame();
    for (const Game* g : builtGames()) {
        setCurrentGame(*g);
        CHECK(isGame(g->id));
        CHECK(&currentGame() == g);
    }
    setCurrentGame(before);
}

TEST_CASE("games: what a data folder holds") {
    auto dir = fs::temp_directory_path() / "bloomoo_games_data";
    fs::remove_all(dir);
    fs::create_directories(dir / "rikwa");
    fs::create_directories(dir / "rikn");
    CHECK(gamesInData(dir.string()).empty());
    std::ofstream(dir / "rikwa" / "index.txt") << "x\tx\t0\n";
    auto one = gamesInData(dir.string());
    if (findGame("rikwa")->built) {
        REQUIRE(one.size() == 1);
        CHECK(one[0]->key == "rikwa");
    }
    std::ofstream(dir / "rikn" / "index.txt") << "x\tx\t0\n";
    if (findGame("rikwa")->built && findGame("rikn")->built) {
        auto two = gamesInData(dir.string());
        REQUIRE(two.size() == 2);
        // in the table's order
        CHECK(two[0]->key == "rikn");
    }
    // a raw folder tells by its exe
    auto raw = fs::temp_directory_path() / "bloomoo_games_raw";
    fs::remove_all(raw);
    fs::create_directories(raw);
    CHECK(gameOfFolder(raw.string()) == nullptr);
    std::ofstream(raw / builtGames().front()->exe) << "MZ";
    CHECK(gameOfFolder(raw.string()) == builtGames().front());
    fs::remove_all(dir);
    fs::remove_all(raw);
}

TEST_CASE("games: a game's own index and files named from the data folder") {
    auto dir = fs::temp_directory_path() / "bloomoo_games_vfs";
    fs::remove_all(dir);
    fs::create_directories(dir / "rikwa");
    fs::create_directories(dir / "rikn");
    fs::create_directories(dir / "shared");
    std::ofstream(dir / "rikn" / "index.txt") << "a.txt\tshared/a.txt\t3\n";
    std::ofstream(dir / "shared" / "a.txt") << "one";
    std::ofstream(dir / "rikwa" / "own.txt") << "two";
    // one of its own, one of the earlier game's
    std::ofstream(dir / "rikwa" / "index.txt") << "Dane/Own.txt\trikwa/own.txt\t3\nb.txt\tshared/a.txt\t3\n";
    Vfs v;
    REQUIRE(v.mount(dir.string(), findGame("rikwa")));
    CHECK(v.read("dane/own.txt") == "two");
    CHECK(v.read("B.TXT") == "one");
    CHECK(v.read("a.txt") == std::nullopt);
    REQUIRE(v.mount(dir.string(), findGame("rikn")));
    CHECK(v.read("a.txt") == "one");
    fs::remove_all(dir);
}

TEST_CASE("saves: the old folder moves to save-<id> once, nothing lost") {
    auto root = fs::temp_directory_path() / "bloomoo_save_move";
    auto oldDir = root / "rikn", newDir = root / "save-rikn";
    auto put = [](const fs::path& p, const std::string& d) {
        fs::create_directories(p.parent_path());
        std::ofstream(p, std::ios::binary) << d;
    };
    auto read = [](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    fs::remove_all(root);
    CHECK(migrateSaveFolder(oldDir.string(), newDir.string()).empty());
    SUBCASE("moved") {
        put(oldDir / "common/save/slot1.dta", "one");
        put(oldDir / "a.ini", std::string("\0x", 2));
        CHECK(migrateSaveFolder(oldDir.string(), newDir.string()).find("2 copied") != std::string::npos);
        CHECK(read(newDir / "common/save/slot1.dta") == "one");
        CHECK(read(newDir / "a.ini") == std::string("\0x", 2));
        CHECK_FALSE(fs::exists(oldDir));
        CHECK(migrateSaveFolder(oldDir.string(), newDir.string()).empty());
    }
    SUBCASE("a newer file there stays, and so does the old folder") {
        put(oldDir / "s.dta", "old");
        put(oldDir / "t.dta", "t");
        put(newDir / "s.dta", "new");
        CHECK(migrateSaveFolder(oldDir.string(), newDir.string()).find("stays") != std::string::npos);
        CHECK(read(newDir / "s.dta") == "new");
        CHECK(read(newDir / "t.dta") == "t");
        CHECK(read(oldDir / "s.dta") == "old");
    }
    SUBCASE("the same file there is no conflict") {
        put(oldDir / "s.dta", "same");
        put(newDir / "s.dta", "same");
        migrateSaveFolder(oldDir.string(), newDir.string());
        CHECK_FALSE(fs::exists(oldDir));
    }
    fs::remove_all(root);
}

TEST_CASE("launcher: the font has every letter of what it shows") {
    std::ifstream f(fs::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(f)), {});
    auto font = formats::loadFnt(d);
    REQUIRE(font);
    std::string all = std::string(kLauncherCopyright) + launcherTitle() + kLauncherDot;
    for (auto& e : launcherEntries()) all += e.title;
    for (char c : all)
        if (c != ' ') CHECK_MESSAGE(font->find(c) >= 0, (int)(unsigned char)c);
    CHECK(font->letterWidth(0, (char)0xa9) > 0);
}

TEST_CASE("launcher: the version, the VERSION.txt file's (or release.sh's BLOOMOO_VERSION), in the title and before the copyright") {
    // the one the build was configured with: the environment's when release.sh exports one, else the file's
    std::string want;
    if (const char* e = std::getenv("BLOOMOO_VERSION"); e && *e) want = e;
    else {
        std::ifstream f(fs::path(BLOOMOO_SOURCE_DIR) / "VERSION.txt");
        std::getline(f, want);
    }
    REQUIRE_FALSE(want.empty());
    CHECK(std::string(kLauncherVersion) == "v" + want);
    CHECK(launcherTitle() == "rebloomoo v" + want);
    CHECK(launcherLine() == "rebloomoo v" + want + "  \xb7  \xa9 2002 - 2007 Aidem Media/Boombit");

    std::ifstream ff(fs::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(ff)), {});
    auto font = formats::loadFnt(d);
    REQUIRE(font);
    gfx::Surface s;
    s.resize(800, 600);
    s.px.assign(s.px.size(), 0);
    drawLauncherCorners(s, *font);
    // the letters (on black their shadows do not show) in a band of the picture, their box
    auto box = [&](int y0, int y1) {
        int x0 = INT_MAX, x1 = INT_MIN, t = INT_MAX, b = INT_MIN;
        for (int y = y0; y < y1; y++)
            for (int x = 0; x < 800; x++)
                if (s.px[(size_t)y * 800 + x]) x0 = std::min(x0, x), x1 = std::max(x1, x), t = std::min(t, y), b = std::max(b, y);
        return std::array<int, 4>{x0, x1, t, b};
    };
    // one line, the copyright's: 4 px over the picture's bottom, from x 8; nothing over it
    const LauncherCorners c = launcherCorners(*font, 800, 600);
    CHECK(c.versionY == 600 - font->h - 4);
    CHECK(c.copyrightY == c.versionY);
    CHECK(c.versionX == 8);
    CHECK(box(0, c.versionY)[0] == INT_MAX);
    // the title with the version, two spaces, the font's middle dot, two spaces, the copyright: as drawText moves on
    REQUIRE(font->find(kLauncherDot) >= 0);
    CHECK(kLauncherDot == '\xb7');
    int adv = 0;
    for (char ch : launcherTitle()) adv += font->letterWidth(0, ch);
    CHECK(c.dotX == c.versionX + adv + 2 * font->letterWidth(0, ' '));
    CHECK(c.copyrightX == c.dotX + font->letterWidth(0, kLauncherDot) + 2 * font->letterWidth(0, ' '));
    // the version's ink where it is drawn, the copyright's after it
    PickerRect v = launcherTextInk(*font, launcherTitle()), cr = launcherTextInk(*font, kLauncherCopyright);
    auto line = box(c.versionY, 600);
    CHECK(line[0] == c.versionX + v.x);
    CHECK(line[1] == c.copyrightX + cr.x + cr.w - 1);
    // the whole line's ink as one text drawn from x 8
    PickerRect all = launcherTextInk(*font, launcherLine());
    CHECK(line[0] == c.versionX + all.x);
    CHECK(line[1] == c.versionX + all.x + all.w - 1);
    // between them the dot's ink alone, with nothing on either side of it up to the version and the copyright
    PickerRect dot = launcherTextInk(*font, std::string(1, kLauncherDot));
    REQUIRE(dot.w > 0);
    auto inkIn = [&](int x0, int x1) {
        int n = 0;
        for (int y = c.versionY; y < 600; y++)
            for (int x = x0; x < x1; x++) n += s.px[(size_t)y * 800 + x] != 0;
        return n;
    };
    const int vEnd = c.versionX + v.x + v.w, dStart = c.dotX + dot.x, dEnd = dStart + dot.w, cStart = c.copyrightX + cr.x;
    CHECK(vEnd < dStart);
    CHECK(dEnd < cStart);
    CHECK(inkIn(vEnd, dStart) == 0);
    CHECK(inkIn(dStart, dEnd) > 0);
    CHECK(inkIn(dEnd, cStart) == 0);
}

TEST_CASE("launcher: three by two, one size, in the middle") {
    auto l = pickerLayout(launcherEntries().size(), 800, 600);
    REQUIRE(l.arts.size() == 6);
    for (auto& a : l.arts) CHECK((a.w == l.arts[0].w && a.h == l.arts[0].h));
    CHECK(l.arts[0].y == l.arts[2].y);
    CHECK(l.arts[3].y == l.arts[5].y);
    CHECK(l.arts[3].y > l.arts[0].y + l.arts[0].h);
    CHECK(l.arts[0].x + (l.arts[2].x + l.arts[2].w) == 800);
    // the row keeps its room under the art: the label sits 5 up in it
    CHECK(std::abs(l.arts[0].y - (600 - (l.arts[5].y + l.arts[5].h + 34))) <= 1);
    CHECK(l.labelGap == 10);
    // hovered: 4% bigger around the same middle, not onto the label under it
    auto h = pickerHovered(l.arts[4]);
    CHECK(h.w == 156);
    CHECK(h.h == 218);
    CHECK(h.x + h.w / 2 == l.arts[4].x + l.arts[4].w / 2);
    CHECK(h.y + h.h / 2 == l.arts[4].y + l.arts[4].h / 2);
    CHECK(h.y + h.h <= l.arts[4].y + l.arts[4].h + l.labelGap);
    CHECK(launcherEntries()[4].game == std::string("rikn"));
    CHECK(launcherEntries()[5].game == std::string("rikwa"));
    CHECK(launcherEntries()[3].title == std::string("Reksio i Wehiku\xb3 Czasu"));
    CHECK(launcherEntries()[2].game == std::string("ric"));
    CHECK(launcherEntries()[1].game == std::string("riu"));
    CHECK(launcherEntries()[0].game == std::string("risp"));
}

namespace {
SDL_Event mouse(Uint32 type, float x, float y) {
    SDL_Event e{};
    e.type = type;
    if (type == SDL_EVENT_MOUSE_MOTION) e.motion.x = x, e.motion.y = y;
    else e.button.button = SDL_BUTTON_LEFT, e.button.x = x, e.button.y = y;
    return e;
}
SDL_Event key(SDL_Keycode k) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.key = k;
    return e;
}
}

TEST_CASE("launcher: only what is ported reacts") {
    Picker p({false, false, false, false, true, true}, 800, 600);
    auto mid = [&](int i, float& x, float& y) { auto& a = p.layout().arts[(size_t)i]; x = (float)a.x + (float)a.w / 2, y = (float)a.y + (float)a.h / 2; };
    float gx, gy, x4, y4, x5, y5;
    mid(0, gx, gy), mid(4, x4, y4), mid(5, x5, y5);
    SUBCASE("hover, the sound once on entering") {
        p.handle(mouse(SDL_EVENT_MOUSE_MOTION, x4, y4));
        CHECK(p.hover() == 4);
        CHECK(p.takeHoverEntered());
        p.handle(mouse(SDL_EVENT_MOUSE_MOTION, x4 + 1, y4));
        CHECK_FALSE(p.takeHoverEntered());
        p.handle(mouse(SDL_EVENT_MOUSE_MOTION, x5, y5));
        CHECK(p.hover() == 5);
        CHECK(p.takeHoverEntered());
        p.handle(mouse(SDL_EVENT_MOUSE_MOTION, 2, 2));
        CHECK(p.hover() == -1);
        CHECK_FALSE(p.takeHoverEntered());
    }
    SUBCASE("a grey one: no hover, no click, no tap") {
        p.handle(mouse(SDL_EVENT_MOUSE_MOTION, gx, gy));
        CHECK(p.hover() == -1);
        CHECK_FALSE(p.takeHoverEntered());
        p.handle(mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, gx, gy));
        CHECK(p.handle(mouse(SDL_EVENT_MOUSE_BUTTON_UP, gx, gy)) == Picker::None);
        p.pointerDown(gx, gy);
        CHECK(p.pointerUp(gx, gy) == Picker::None);
    }
    SUBCASE("a click") {
        p.handle(mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x5, y5));
        CHECK(p.handle(mouse(SDL_EVENT_MOUSE_BUTTON_UP, x5, y5)) == Picker::Chosen);
        // where it was picked, for the game's hand
        CHECK(p.pickX() == x5);
        CHECK(p.pickY() == y5);
        CHECK(p.chosen() == 5);
    }
    SUBCASE("a press that leaves is no click") {
        p.handle(mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x4, y4));
        CHECK(p.handle(mouse(SDL_EVENT_MOUSE_BUTTON_UP, x5, y5)) == Picker::None);
    }
    SUBCASE("a tap picks, with no hover and so no sound") {
        p.pointerDown(x4, y4);
        CHECK(p.hover() == -1);
        CHECK(p.pointerUp(x4, y4) == Picker::Chosen);
        CHECK(p.chosen() == 4);
        CHECK_FALSE(p.takeHoverEntered());
    }
    SUBCASE("keys count what can be picked") {
        CHECK(p.handle(key(SDLK_2)) == Picker::Chosen);
        CHECK(p.chosen() == 5);
    }
    SUBCASE("a key past them") { CHECK(p.handle(key(SDLK_3)) == Picker::None); }
    // escape is the settings' (pickGame), never the launcher's close; the window's close is
    SUBCASE("escape closes nothing") { CHECK(p.handle(key(SDLK_ESCAPE)) == Picker::None); }
    SUBCASE("closing") {
        SDL_Event q{};
        q.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
        CHECK(p.handle(q) == Picker::Closed);
    }
}

namespace {
void put32(std::string& s, uint32_t v) { for (int i = 0; i < 4; i++) s += (char)(v >> (8 * i)); }
void put16(std::string& s, uint16_t v) { s += (char)v; s += (char)(v >> 8); }
std::string wavOf(const std::vector<int16_t>& px, int rate) {
    std::string d = "RIFF";
    put32(d, 36 + (uint32_t)px.size() * 2);
    d += "WAVEfmt ";
    put32(d, 16); put16(d, 1); put16(d, 1); put32(d, (uint32_t)rate); put32(d, (uint32_t)rate * 2); put16(d, 2); put16(d, 16);
    d += "data";
    put32(d, (uint32_t)px.size() * 2);
    d.append((const char*)px.data(), px.size() * 2);
    return d;
}
// something with a shape of its own: a few chirps, what the seed says
std::vector<int16_t> sound(size_t n, int seed) {
    std::vector<int16_t> s(n);
    double ph = 0;
    for (size_t i = 0; i < n; i++) {
        double t = (double)i / (double)n;
        double f = 0.01 + 0.02 * std::fmod(t * (seed + 2) * 3.1, 1.0);
        ph += f;
        double env = 0.3 + 0.7 * std::fabs(std::sin(t * (seed + 1) * 9));
        s[i] = (int16_t)(9000 * env * std::sin(ph * 6.28318 * (1 + seed % 3)));
    }
    return s;
}
std::shared_ptr<audio::Pcm> finished(std::shared_ptr<audio::Pcm> p) {
    while (p->ready.load() != SIZE_MAX) std::this_thread::yield();
    return p;
}
}

TEST_CASE("soundmatch: by the audio, whatever the names") {
    using namespace assetpack;
    auto coded = [](const std::vector<int16_t>& s, const std::string& name) {
        std::string ogg;
        REQUIRE(wavToOpus(wavOf(s, 22050), 40, 2, ogg));
        auto p = finished(audio::decodeSound(ogg));
        MonoSound m;
        m.name = name;
        m.rate = 22050;
        m.samples = p->samples;
        return m;
    };
    auto plain = [](std::vector<int16_t> s, const std::string& name, int rate = 22050) {
        MonoSound m;
        m.name = name;
        m.rate = rate;
        m.samples = std::move(s);
        return m;
    };
    auto a = sound(40000, 3), b = sound(40000, 5), c = sound(20000, 7);
    std::vector<MonoSound> streams = {coded(a, "same_length.wav"), coded(b, "x.wav"), coded(c, "cut.wav"), coded(sound(40000, 9), "wav_same_name.wav")};
    auto shorter = c;
    shorter.resize(19000);
    for (auto& v : shorter) v = (int16_t)v;
    std::vector<int16_t> quiet(a.size());
    for (size_t i = 0; i < a.size(); i++) quiet[i] = (int16_t)(a[i] / 2);
    std::vector<int16_t> silent(40000, 0);
    std::vector<MonoSound> wavs = {plain(a, "wavs/renamed.wav"),
                                   plain(shorter, "wavs/shorter.wav"),
                                   plain(sound(40000, 11), "wavs/wav_same_name.wav"),
                                   plain(quiet, "wavs/quieter.wav"),
                                   plain(silent, "wavs/silent.wav"),
                                   plain(a, "wavs/other_rate.wav", 44100)};
    auto r = matchSounds(wavs, streams, 2);
    REQUIRE(r.size() == wavs.size());
    CHECK(r[0].accepted);
    CHECK(r[0].stream == "same_length.wav");
    CHECK(r[0].corr > 0.95);
    CHECK(r[0].lag == 0);
    CHECK_FALSE(r[1].accepted);  // the same sound, another length: no trimming to make it fit
    CHECK(r[1].stream == "cut.wav");
    CHECK(r[1].wavFrames == 19000);
    CHECK_FALSE(r[2].accepted);  // the same name, another sound
    CHECK_FALSE(r[3].accepted);  // the same sound, half as loud
    CHECK(r[3].corr > 0.95);
    CHECK_FALSE(r[4].accepted);  // silence matches nothing
    CHECK_FALSE(r[5].accepted);  // the same samples at another rate
    SUBCASE("music and the rest never meet") {
        auto music = plain(a, "renamed.wav");
        music.category = SoundClass::Music;
        auto one = matchSounds({music}, streams, 1);
        CHECK(one[0].stream.empty());
        CHECK_FALSE(one[0].accepted);
        auto theirs = coded(a, "tune.wav");
        theirs.category = SoundClass::Music;
        CHECK(matchSounds({music}, {theirs}, 1)[0].accepted);
    }
    SUBCASE("a longer take does not hide the one that fits") {
        auto longer = coded(a, "longer.wav");
        longer.samples.resize(longer.samples.size() + 2000);
        auto one = matchSounds({plain(a, "w.wav")}, {longer, streams[0]}, 1);
        CHECK(one[0].accepted);
        CHECK(one[0].stream == "same_length.wav");
    }
    SUBCASE("other channels or loop points are not the same") {
        auto w = plain(a, "w.wav");
        w.channels = 2;
        CHECK_FALSE(matchSounds({w}, {streams[0]}, 1)[0].accepted);
        auto l = plain(a, "w.wav");
        l.loops = "smpl";
        CHECK_FALSE(matchSounds({l}, {streams[0]}, 1)[0].accepted);
    }
    SoundMatch m;
    m.stream = "s";
    m.wavFrames = m.streamFrames = 1000;
    m.sameForm = true;
    m.corr = 0.99;
    CHECK(passes(m, {}));
    m.lag = 1;
    CHECK_FALSE(passes(m, {}));
    m.lag = 0;
    m.streamFrames = 1001;
    CHECK_FALSE(passes(m, {}));
    m.streamFrames = 1000;
    m.gainDb = 6;
    CHECK_FALSE(passes(m, {}));
}

TEST_CASE("soundmatch: the build's check on a share") {
    using namespace assetpack;
    auto pcm = [](size_t frames, int rate) {
        WavPcm w;
        w.channels = 1, w.rate = rate, w.bits = 16;
        w.samples.assign(frames, 0);
        return w;
    };
    CHECK(sharedSoundProblem("wavs/a.wav", pcm(100, 22050), "wavs/b.wav", pcm(100, 22050)) == "");
    CHECK_FALSE(sharedSoundProblem("wavs/a.wav", pcm(100, 22050), "wavs/b.wav", pcm(101, 22050)).empty());
    CHECK_FALSE(sharedSoundProblem("wavs/a.wav", pcm(100, 22050), "wavs/b.wav", pcm(100, 11025)).empty());
    // music lies in the root, effects are sfx*
    CHECK(sharedSoundProblem("wavs/a.wav", pcm(100, 22050), "tune.wav", pcm(100, 22050)).find("music") != std::string::npos);
    CHECK(sharedSoundProblem("tune.wav", pcm(100, 22050), "other.wav", pcm(100, 22050)) == "");
    CHECK(sharedSoundProblem("wavs/sfx_a.wav", pcm(100, 22050), "wavs/rex.wav", pcm(100, 22050)) == "");
    CHECK(wavLoopChunks(std::string("RIFF\0\0\0\0WAVE", 12) + std::string("smpl\2\0\0\0ab", 10) + std::string("data\0\0\0\0", 8)) == std::string("smpl\2\0\0\0ab", 10));
}

TEST_CASE("a launcher label's ink is centred under its art") {
    std::ifstream in(std::filesystem::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(in)), {});
    auto font = formats::loadFnt(d);
    REQUIRE(font);
    PickerRect art{100, 0, 150, 210};
    for (auto& e : launcherEntries()) {
        std::string t = e.title;
        int x = pickerLabelX(*font, t, art), first = INT_MAX, last = INT_MIN, pen = x;
        for (char c : t) {
            int i = font->find(c);
            if (c != ' ' && i >= 0)
                for (int xx = 0; xx <= font->glyphWidth(i) && font->glyphX(i) + xx < font->w; xx++)
                    for (int yy = 0; yy < font->h; yy++)
                        if (font->bmp.alpha[(size_t)yy * font->w + font->glyphX(i) + xx]) {
                            first = std::min(first, pen + xx);
                            last = std::max(last, pen + xx);
                        }
            pen += font->letterWidth(0, c);
        }
        CAPTURE(t);
        CHECK(std::abs((first + last + 1) - (art.x * 2 + art.w)) <= 2);
    }
}

#ifdef BLOOMOO_DATA_DIR
// an img or ann several games share lies once in shared/ of the packed data: every game reads it
// through its own path, and it decodes to what that game's own original file decodes to
TEST_CASE("games: a shared img or ann through each game's own path") {
    namespace fs = std::filesystem;
    const fs::path data = BLOOMOO_DATA_DIR;
    auto slurp = [](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    // stored path -> (game, logical path) of every game that names it
    std::map<std::string, std::vector<std::pair<const Game*, std::string>>> users;
    for (auto& g : allGames()) {
        std::ifstream ix(data / g.dataDir / "index.txt");
        std::string line;
        while (std::getline(ix, line)) {
            size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
            if (b == std::string::npos) continue;
            std::string logical = line.substr(0, a), stored = line.substr(a + 1, b - a - 1);
            std::string ext = logical.size() > 4 ? logical.substr(logical.size() - 4) : "";
            for (char& c : ext) c = (char)std::tolower((unsigned char)c);
            if (stored.rfind("shared/", 0) != 0 || (ext != ".img" && ext != ".ann")) continue;
            users[stored].push_back({&g, logical});
        }
    }
    if (users.empty()) {
        MESSAGE("no img or ann in " << data.string() << "/shared (pack several games first)");
        return;
    }
    auto frames = [](const std::string& d) {
        std::vector<formats::Bitmap> out;
        if (auto m = formats::loadImg(d)) out.push_back(m->bmp);
        else if (auto a = formats::loadAnn(d)) out = formats::decodeAnnImages(*a);
        return out;
    };
    auto same = [](const std::vector<formats::Bitmap>& a, const std::vector<formats::Bitmap>& b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); i++)
            if (a[i].w != b[i].w || a[i].h != b[i].h || a[i].px != b[i].px || a[i].alpha != b[i].alpha) return false;
        return true;
    };
    // the original game folders lie next to the one the tests are given
    const fs::path games = fs::path(BLOOMOO_GAME_DIR).parent_path();
    size_t checked = 0;
    for (auto& [stored, list] : users) {
        std::set<const Game*> by;
        for (auto& u : list) by.insert(u.first);
        if (by.size() < 2) continue;
        const std::string file = slurp(data / stored);
        REQUIRE(!file.empty());
        const auto want = frames(file);
        REQUIRE(!want.empty());
        for (auto& [g, logical] : list) {
            CAPTURE(g->key);
            CAPTURE(logical);
            Vfs v;
            REQUIRE(v.mount(data.string(), g));
            auto got = v.read(logical);
            REQUIRE(got);
            CHECK(*got == file);
            CHECK(same(frames(*got), want));
            // the game's own original, decoded the dll's way
            std::string orig = slurp(games / g->folder / logical);
            if (!orig.empty()) CHECK(same(frames(orig), want));
        }
        if (++checked == 40) break;
    }
    CHECK(checked > 0);
}
#endif

#ifdef BLOOMOO_DATA_DIR
// a sound several games share lies once in shared/ of the packed data: every game reads it through
// its own path, and it plays as long as that game's own wav, at its rate. a game whose sounds are
// "exact" (riwc) shares only a wav of its very format and samples, and the file is the one its own
// coding makes of its wav
TEST_CASE("games: a shared sound through each game's own path") {
    namespace fs = std::filesystem;
    const fs::path data = BLOOMOO_DATA_DIR;
    auto slurp = [](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    std::map<std::string, std::vector<std::pair<const Game*, std::string>>> users;
    for (auto& g : allGames()) {
        std::ifstream ix(data / g.dataDir / "index.txt");
        std::string line;
        while (std::getline(ix, line)) {
            size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
            if (b == std::string::npos) continue;
            std::string logical = line.substr(0, a), stored = line.substr(a + 1, b - a - 1);
            std::string ext = logical.size() > 4 ? logical.substr(logical.size() - 4) : "";
            for (char& c : ext) c = (char)std::tolower((unsigned char)c);
            if (stored.rfind("shared/", 0) != 0 || ext != ".wav") continue;
            users[stored].push_back({&g, logical});
        }
    }
    if (users.empty()) {
        MESSAGE("no sound in " << data.string() << "/shared (pack several games first)");
        return;
    }
    const fs::path games = fs::path(BLOOMOO_GAME_DIR).parent_path();
    auto samePcm = [](const WavPcm& a, const WavPcm& b) {
        return a.channels == b.channels && a.rate == b.rate && a.bits == b.bits && a.samples == b.samples;
    };
    size_t checked = 0, exact = 0;
    for (auto& [stored, list] : users) {
        std::set<const Game*> by;
        for (auto& u : list) by.insert(u.first);
        if (by.size() < 2) continue;
        const std::string file = slurp(data / stored);
        REQUIRE(!file.empty());
        audio::OpusStream s(std::make_shared<const std::string>(file));
        REQUIRE(s.ok());
        std::vector<std::pair<const Game*, WavPcm>> wavs;
        for (auto& [g, logical] : list) {
            CAPTURE(g->key);
            CAPTURE(logical);
            Vfs v;
            REQUIRE(v.mount(data.string(), g));
            auto got = v.read(logical);
            REQUIRE(got);
            CHECK(*got == file);
            WavPcm w;
            REQUIRE(readWav(slurp(games / g->folder / logical), w));
            CHECK(w.frames() == s.frames());
            CHECK(w.rate == s.rate());
            wavs.push_back({g, std::move(w)});
        }
        for (size_t i = 0; i < list.size(); i++) {
            if (!list[i].first->exactSounds) continue;
            CAPTURE(list[i].second);
            bool found = false;
            for (auto& [g, w] : wavs)
                if (g != list[i].first && samePcm(w, wavs[i].second)) found = true;
            CHECK(found);
            std::string own;
            const SoundClass c = soundClass(list[i].second, wavs[i].second.rate);
            const OpusChoice o = opusChoice(c);
            REQUIRE(wavToOpus(slurp(games / list[i].first->folder / list[i].second), o.kbps, o.hint, own));
            CHECK(own == file);
            exact++;
        }
        checked++;
    }
    CHECK(checked > 0);
    MESSAGE(checked << " shared sounds, " << exact << " paths of them exact shares");
}
#endif

#ifdef BLOOMOO_DATA_DIR
// an img or ann with an earlier game's frames and its own fields (a stub, formats/webpframes.h):
// each game's own path reads back its own file to the last field, the frames lie once; riwc's
// JPEG imgs are the files themselves
TEST_CASE("games: a stub's own fields and the earlier copy's frames through each game's path") {
    namespace fs = std::filesystem;
    const fs::path data = BLOOMOO_DATA_DIR;
    const fs::path games = fs::path(BLOOMOO_GAME_DIR).parent_path();
    auto slurp = [](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    auto rows = [&](const Game& g) {
        std::vector<std::pair<std::string, std::string>> out;  // logical, stored
        std::ifstream ix(data / g.dataDir / "index.txt");
        std::string line;
        while (std::getline(ix, line)) {
            size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
            if (b != std::string::npos) out.push_back({line.substr(0, a), line.substr(a + 1, b - a - 1)});
        }
        return out;
    };
    const Game* riwc = findGame("riwc");
    REQUIRE(riwc);
    auto mine = rows(*riwc);
    if (mine.empty()) {
        MESSAGE("riwc is not packed in " << data.string());
        return;
    }
    std::map<std::string, std::string> storedOf;  // riwc's logical -> stored
    for (auto& [l, s] : mine) storedOf[l] = s;
    size_t stubs = 0, jpegs = 0;
    for (auto& [logical, stored] : mine) {
        std::string file = slurp(data / stored);
        const std::string orig = slurp(games / riwc->folder / logical);
        if (file.size() >= 0x1c && file.compare(0, 4, std::string("PIK\0", 4)) == 0 &&
            formats::rd32le((const uint8_t*)file.data() + 0x18) == (uint32_t)formats::CompJpeg) {
            CAPTURE(logical);
            CHECK(file == orig);
            jpegs++;
            continue;
        }
        if (!formats::isWebpShared(file)) continue;
        CAPTURE(logical);
        stubs++;
        Vfs v;
        REQUIRE(v.mount(data.string(), riwc));
        auto got = v.read(logical);
        REQUIRE(got);
        std::string why;
        CHECK_MESSAGE(assetpack::sameDecode(*got, orig, &why), why);
        // the earlier copy: under the name the stub gives it, and through its own game's path
        const std::string ref = formats::webpSharedRef(file);
        auto at = storedOf.find(ref);
        REQUIRE(at != storedOf.end());
        bool theirs = false;
        for (auto& g : allGames()) {
            if (g.key == "riwc") continue;
            for (auto& [l, s] : rows(g)) {
                if (s != at->second) continue;
                Vfs w;
                REQUIRE(w.mount(data.string(), &g));
                auto them = w.read(l);
                REQUIRE(them);
                CHECK(*them == slurp(data / s));
                std::string o = slurp(games / g.folder / l);
                if (!o.empty()) CHECK_MESSAGE(assetpack::sameDecode(*them, o, &why), why);
                theirs = true;
            }
        }
        CHECK(theirs);
    }
    MESSAGE(stubs << " stubs, " << jpegs << " JPEG imgs");
    CHECK(jpegs == 214);
}
#endif

#ifdef BLOOMOO_DATA_DIR
// the launcher's escape and its settings' last row:
// escape opens the settings, again
// closes them, never the launcher; "exit game" is their last row, its label in the launcher's yellow, no value, and
// its press ends the launcher as the window's close does (no game)
TEST_CASE("launcher: escape toggles the settings, their last row exits") {
    namespace fs = std::filesystem;
    const fs::path data = BLOOMOO_DATA_DIR;
    if (!fs::exists(data / "launcher")) {
        MESSAGE("no launcher files in " << data.string());
        return;
    }
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS));
    {
        Video video;
        REQUIRE(video.open(800, 600, "launcher", true));
        audio::Mixer mixer;
        std::vector<const Game*> games;
        for (auto& g : allGames()) games.push_back(&g);
        PickerOptions po;
        po.dataRoot = data.string();
        int frame = 0, step = 0;
        std::vector<bool> openAfter;
        std::vector<std::string> labels;
        uint16_t exitColour = 0;
        bool exitValue = true;
        int yellowInk = 0, otherInk = 0;
        std::function<void()> exitAct;
        po.nextFrame = [&] {
            frame++;
            REQUIRE(frame < 200);
            // a frame between each so that what the key did is drawn
            if (frame % 2) return;
            if (step < 3) {
                SDL_Event e{};
                e.type = SDL_EVENT_KEY_DOWN;
                e.key.key = SDLK_ESCAPE;
                SDL_PushEvent(&e);
            } else if (step == 3 && exitAct) {
                exitAct();
            }
            step++;
        };
        // (a frame draws before it takes its events: what a key did shows in the next one)
        po.onFrame = [&](const Modal& m, const gfx::Surface& screen) {
            if (frame % 2 == 0 || frame < 3) return;
            openAfter.push_back(m.isOpen());
            if (!m.isOpen() || !labels.empty()) return;
            for (auto& r : m.rows()) labels.push_back(r.label);
            const size_t last = m.rows().size() - 1;
            exitColour = m.rows()[last].labelColor;
            exitValue = (bool)m.rows()[last].value;
            exitAct = m.rows()[last].act;
            // the label's ink, left half of the row: the launcher's yellow (its shadow black), nothing white
            const PickerRect r = m.rowAt(last);
            for (int y = r.y; y < r.y + r.h; y++)
                for (int x = r.x; x < r.x + r.w; x++) {
                    const uint16_t p = screen.px[(size_t)y * screen.w + x];
                    if (p == kLauncherYellow) (x < r.x + r.w / 2 ? yellowInk : otherInk)++;
                    else if (p == 0xffff) otherInk++;
                }
        };
        const Game* g = pickGame(video, mixer, games, po);
        CHECK(g == nullptr);
        // after each escape: open, closed, open; the launcher still up after all three, ended by the row
        REQUIRE(openAfter.size() >= 3);
        CHECK(openAfter[0]);
        CHECK_FALSE(openAfter[1]);
        CHECK(openAfter[2]);
        CHECK(step == 4);
        REQUIRE(!labels.empty());
        CHECK(labels.back() == "exit game");
        CHECK(std::count(labels.begin(), labels.end(), std::string("exit game")) == 1);
        CHECK(exitColour == kLauncherYellow);
        CHECK_FALSE(exitValue);
        CHECK(yellowInk > 20);
        CHECK(otherInk == 0);
    }
    SDL_Quit();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
}

// the settings opened by escape hover where the pointer is at once:
// the row under the pointer lit in the first frame, nothing
// lit with the pointer off every row
TEST_CASE("launcher: escape's settings hover where the pointer is from their first frame") {
    namespace fs = std::filesystem;
    const fs::path data = BLOOMOO_DATA_DIR;
    if (!fs::exists(data / "launcher")) {
        MESSAGE("no launcher files in " << data.string());
        return;
    }
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS));
    {
        Video video;
        REQUIRE(video.open(800, 600, "launcher", true));
        audio::Mixer mixer;
        std::vector<const Game*> games;
        for (auto& g : allGames()) games.push_back(&g);
        PickerOptions po;
        po.dataRoot = data.string();
        int frame = 0, step = 0;
        // the first frame after each step: open, the row hovered, the close button hovered
        struct Seen {
            bool open = false;
            int hover = -2;
            bool closeHover = false;
        };
        std::map<int, Seen> seen;
        PickerRect row{};
        int rowIndex = -1;
        std::function<void()> exitAct;
        auto push = [](SDL_Event e) { SDL_PushEvent(&e); };
        auto esc = [&] {
            SDL_Event e{};
            e.type = SDL_EVENT_KEY_DOWN;
            e.key.key = SDLK_ESCAPE;
            push(e);
        };
        auto move = [&](float x, float y) {
            SDL_Event e{};
            e.type = SDL_EVENT_MOUSE_MOTION;
            e.motion.windowID = SDL_GetWindowID(video.window());
            e.motion.x = x, e.motion.y = y;
            push(e);
        };
        po.nextFrame = [&] {
            frame++;
            REQUIRE(frame < 200);
            if (frame % 2) return;
            switch (step) {
            case 0: esc(); break;   // open: the rows' places
            case 1: esc(); break;   // closed
            case 2: move((float)(row.x + row.w / 2), (float)(row.y + row.h / 2)); break;
            case 3: esc(); break;   // open with the pointer on the row
            case 4: esc(); break;   // closed
            case 5: move(2, 2); break;
            case 6: esc(); break;   // open with the pointer off every row
            case 7:
                if (exitAct) exitAct();
                break;
            }
            step++;
        };
        po.onFrame = [&](const Modal& m, const gfx::Surface&) {
            if (!seen.count(step)) seen[step] = {m.isOpen(), m.hover(), m.closeHover()};
            if (m.isOpen() && rowIndex < 0)
                for (size_t i = 0; i < m.rows().size(); i++)
                    if (m.rows()[i].act) {
                        rowIndex = (int)i;
                        row = m.rowAt(i);
                        break;
                    }
            if (m.isOpen() && m.rows().size()) exitAct = m.rows().back().act;
        };
        const Game* g = pickGame(video, mixer, games, po);
        CHECK(g == nullptr);
        REQUIRE(rowIndex >= 0);
        REQUIRE(seen.count(4));
        REQUIRE(seen.count(7));
        // after the escape with the pointer on the row: open, that row lit in the first frame
        CHECK(seen[4].open);
        CHECK(seen[4].hover == rowIndex);
        // with the pointer off every row: open, nothing lit
        CHECK(seen[7].open);
        CHECK(seen[7].hover == -1);
        CHECK_FALSE(seen[7].closeHover);
    }
    SDL_Quit();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
}
#endif
