// the desktop's save state slots (stateslots.h) and the game options box's states (gamebox.h): the folder, the
// slot's line and picture, save, load at once, download, delete at one press, the list that scrolls,
// the refusals; and the page's state zip read here and this side's for the page (statezip_cross_test.js)
#include "doctest.h"

#include "audio/mixer.h"
#include "engine/state/container.h"
#include "engine/state/thumb.h"
#include "formats/font.h"
#include "formats/png.h"
#include "platform/filedialog.h"
#include "platform/gamebox.h"
#include "platform/gamepicker.h"
#include "platform/overlay.h"
#include "platform/stateslots.h"
#include "platform/tilemenu.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <tuple>
#include <unistd.h>

using namespace bloomoo;
using namespace bloomoo::platform;
namespace ss = bloomoo::platform::stateslots;
namespace fs = std::filesystem;

namespace {

std::string tmpDir(const char* name) {
    fs::path p = fs::temp_directory_path() / ("bloomoo-stateslots-" + std::string(name) + "-" + std::to_string(::getpid()));
    fs::remove_all(p);
    fs::create_directories(p);
    return p.string();
}
void put(const std::string& path, const std::string& data) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << data;
}
std::string get(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), {});
}
// a picture of two halves: red on the left, blue on the right
gfx::Surface halves() {
    gfx::Surface s;
    s.resize(800, 600);
    for (int y = 0; y < 600; y++)
        for (int x = 0; x < 800; x++) s.px[(size_t)y * 800 + x] = x < 400 ? 0xf800 : 0x001f;
    return s;
}
std::string stateZip(const std::string& game, const std::string& release, int64_t at, const std::string& scene, bool thumb = true) {
    engine::state::File f;
    f.meta.game = game;
    f.meta.release = release;
    f.meta.savedAt = at;
    f.meta.scene = scene;
    if (thumb) f.thumb = engine::state::thumbOf(halves());
    return engine::state::packZip(f);
}
LauncherLook look() {
    LauncherLook l;
    std::ifstream in(std::filesystem::path(BLOOMOO_SOURCE_DIR) / "third_party/launcher-font/lato16.fnt", std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(in)), {});
    l.font = formats::loadFnt(d);
    for (auto& h : l.hand) {
        h.w = h.h = 4;
        h.px.assign(16, 0xffff);
    }
    return l;
}
int rowOf(const Modal& m, const std::string& label) {
    for (size_t i = 0; i < m.rows().size(); i++)
        if (m.rows()[i].label == label) return (int)i;
    return -1;
}
// a wav of a tone, frames long (a stand-in for the launcher's hover.ogg: the box plays what the look has)
std::string toneWav(int frames) {
    auto le = [](std::string& o, uint32_t v, int n) {
        for (int i = 0; i < n; i++) o += (char)((v >> (8 * i)) & 0xff);
    };
    std::string w = "RIFF";
    le(w, 36 + (uint32_t)frames * 2, 4);
    w += "WAVEfmt ";
    le(w, 16, 4);
    le(w, 1, 2);
    le(w, 1, 2);
    le(w, 22050, 4);
    le(w, 44100, 4);
    le(w, 2, 2);
    le(w, 16, 2);
    w += "data";
    le(w, (uint32_t)frames * 2, 4);
    for (int i = 0; i < frames; i++) le(w, (uint16_t)(i % 50 < 25 ? 8000 : -8000), 2);
    return w;
}
// the voices a mixer has (Mixer::describe, a line each)
int voices(audio::Mixer& m) {
    int n = 0;
    std::string d = m.describe();
    for (size_t at = d.find("\nvoice "); at != std::string::npos; at = d.find("\nvoice ", at + 1)) n++;
    return n;
}
// the red and blue of a picture's 565 pixel
int red(uint16_t p) { return p >> 11; }
int blue(uint16_t p) { return p & 31; }

}

TEST_CASE("stateslots: a folder of zips, the newest first, names and words as the page's") {
    std::string d = tmpDir("list") + "/states-rikn/";
    CHECK(ss::list(d).empty());
    ss::Slot a, b;
    std::string why;
    REQUIRE(ss::put(d, stateZip("rikn", "packed", 1762950000, "S01_START"), a, why));
    REQUIRE(ss::put(d, stateZip("rikn", "packed", 1762950600, "S02_LAS"), b, why));
    // named by the game's key and the saved time, local: the download's name
    CHECK(a.name == "rikn-state-" + ss::stamp(1762950000) + ".zip");
    CHECK(b.name == "rikn-state-" + ss::stamp(1762950600) + ".zip");
    CHECK(a.name == ss::zipName(1762950000, "rikn"));
    CHECK(fs::exists(d + a.name));
    CHECK(fs::exists(d + b.name));
    CHECK(ss::stamp(1762950000).size() == 19);
    CHECK(ss::stamp(1762950000)[10] == '_');
    // not state zips, other names: left out; a numbered slot of before and a bare dated one are listed, each under
    // its own name, and go by their saved time among the new ones
    put(d + "notes.txt", "x");
    put(d + "3.zip", "not a zip");
    put(d + ".hidden.zip", stateZip("rikn", "packed", 1, "X"));
    put(d + "7.zip", stateZip("rikn", "packed", 1762950300, "OLD"));
    const std::string bare = ss::stamp(1762950900) + ".zip";
    put(d + bare, stateZip("rikn", "packed", 1762950900, "BARE"));
    auto lb = ss::list(d);
    REQUIRE(lb.size() == 4);
    CHECK(lb[0].name == bare);
    CHECK(lb[0].scene == "BARE");
    CHECK(lb[1].name == b.name);
    CHECK(lb[2].name == "7.zip");
    CHECK(lb[3].name == a.name);
    // a new save beside them leaves their names as they are
    ss::Slot n;
    REQUIRE(ss::put(d, stateZip("rikn", "packed", 1762950900, "NEW"), n, why));
    CHECK(n.name == "rikn-state-" + bare);
    CHECK(fs::exists(d + bare));
    CHECK(fs::exists(d + "7.zip"));
    CHECK(ss::remove(n));
    fs::remove(d + bare);
    auto l = ss::list(d);
    REQUIRE(l.size() == 3);
    CHECK(l[0].name == b.name);
    CHECK(l[0].scene == "S02_LAS");
    CHECK(l[0].savedAt == 1762950600);
    CHECK(l[0].release == "packed");
    CHECK(l[0].size == get(d + b.name).size());
    CHECK(l[1].name == "7.zip");
    CHECK(l[1].id == 7);
    CHECK(l[2].name == a.name);
    fs::remove(d + "7.zip");
    l = ss::list(d);
    // two in the same second: _2, _3
    ss::Slot c, c2, c3;
    REQUIRE(ss::put(d, stateZip("rikn", "packed", 1762951200, "S03"), c, why));
    REQUIRE(ss::put(d, stateZip("rikn", "packed", 1762951200, "S03"), c2, why));
    REQUIRE(ss::put(d, stateZip("rikn", "packed", 1762951200, "S03"), c3, why));
    CHECK(c.name == "rikn-state-" + ss::stamp(1762951200) + ".zip");
    CHECK(c2.name == "rikn-state-" + ss::stamp(1762951200) + "_2.zip");
    CHECK(c3.name == "rikn-state-" + ss::stamp(1762951200) + "_3.zip");
    CHECK(c.id != c2.id);
    // the newest first, the same second by name
    auto l3 = ss::list(d);
    REQUIRE(l3.size() == 5);
    CHECK(l3[0].name == c3.name);
    CHECK(l3[2].name == c.name);
    CHECK(ss::remove(c));
    CHECK(ss::remove(c2));
    CHECK(ss::remove(c3));
    // what is no state is not kept
    CHECK_FALSE(ss::put(d, "not a zip", c, why));
    CHECK_FALSE(why.empty());
    std::string zip;
    REQUIRE(ss::zipOf(l[0], zip));
    CHECK(zip == get(d + b.name));
    CHECK(ss::remove(l[0]));
    CHECK_FALSE(fs::exists(d + b.name));
    CHECK_FALSE(ss::zipOf(l[0], zip));
    CHECK(ss::list(d).size() == 1);

    CHECK(ss::line("S01_START", 0) == "S01_START");
    CHECK(ss::line("", 0) == "?");
    CHECK(ss::line("S01_START", 1762950000) == "S01_START - " + dropzip::dateOf(1762950000));
    CHECK(ss::sizeText(10) == "1 kB");
    CHECK(ss::sizeText(12 * 1024 + 600) == "13 kB");
    CHECK(ss::sizeText(1572864) == "1.5 MB");
    CHECK(ss::zipName(1762950000, "rikwa") == "rikwa-state-" + ss::stamp(1762950000) + ".zip");
    CHECK(ss::zipName(1762950000, "rikwa").rfind("rikwa-state-", 0) == 0);
    // each game by its own key, state.json's game: another game's slot in the same second is no clash
    ss::Slot w;
    REQUIRE(ss::put(d, stateZip("riwc", "packed", 1762951200, "W"), w, why));
    CHECK(w.name == "riwc-state-" + ss::stamp(1762951200) + ".zip");
    CHECK(ss::remove(w));
    CHECK(ss::freeName("", "ric", 1762951200) == "ric-state-" + ss::stamp(1762951200) + ".zip");
    CHECK(ss::freeName("", "", 1762951200) == "rikn-state-" + ss::stamp(1762951200) + ".zip");
    CHECK(ss::freeName("", "risp", 1762951200, {"risp-state-" + ss::stamp(1762951200) + ".zip"}) == "risp-state-" + ss::stamp(1762951200) + "_2.zip");
    CHECK(ss::whyText("the game is loading") == "the game is loading");
    CHECK(ss::whyText("not yet serialized: CXFoo\nCXBar") == "this part of the game cannot be saved yet (CXFoo)");
    fs::remove_all(fs::path(d).parent_path().parent_path());
}

TEST_CASE("stateslots: the launcher's font has the underscore and the middle dot of a slot's line") {
    LauncherLook l = look();
    REQUIRE(l.font);
    for (char c : ss::line("S01_START", 1762950000))
        if (c != ' ') CHECK_MESSAGE(l.font->find(c) >= 0, (int)(unsigned char)c);
    // inked, each in its own cell after the letters that were there before
    for (char c : {'_', (char)0xb7}) {
        const int i = l.font->find(c);
        REQUIRE(i >= 83);
        CHECK(l.font->letterWidth(0, c) > 0);
        int ink = 0;
        for (int y = 0; y < l.font->h; y++)
            for (int x = 0; x < l.font->cellWidth(); x++) ink += l.font->bmp.alpha[(size_t)y * l.font->w + i * l.font->cellWidth() + x] > 0;
        CHECK(ink > 0);
    }
}

TEST_CASE("stateslots: the folder beside the save folder, a disc's own") {
    const Game* g = findGame("rikn");
    if (!g) return;
    CHECK(ss::dirBeside(*g, "/tmp/x/save") == "/tmp/x/states-rikn/");
    CHECK(ss::dirBeside(*g, "/tmp/x/save/") == "/tmp/x/states-rikn/");
#ifdef _WIN32
    // a windows path keeps its own separator, never a mixed one
    CHECK(ss::dirBeside(*g, "C:\\x\\save\\") == "C:\\x\\states-rikn\\");
    CHECK(ss::dirBeside(*g, "C:\\x\\save") == "C:\\x\\states-rikn\\");
    CHECK(ss::dirBeside(*g, "C:\\x/save/") == "C:\\x/states-rikn/");
#endif
    setDiscSaveTag("rikn", "45f53c61-3d4ab6e9b1528f6a");
    CHECK(ss::dirBeside(*g, "/tmp/x/save-rikn-disc-45f53c61-3d4ab6e9b1528f6a/") == "/tmp/x/states-rikn-disc-45f53c61-3d4ab6e9b1528f6a/");
    CHECK(stateFolderName(*g) == "states-rikn-disc-45f53c61-3d4ab6e9b1528f6a");
    setDiscSaveTag(std::string(), std::string());
    CHECK(stateFolderName(*g) == "states-rikn");
}

TEST_CASE("stateslots: a game's tas folder beside its states, made when missing") {
    const Game* g = findGame("riu");
    if (!g) return;
    const std::string root = tmpDir("tasdir");
    const std::string d = ss::tasDir(*g, root + "/save/");
    CHECK(d == root + "/tas-riu");
    CHECK(std::filesystem::is_directory(d));
}

TEST_CASE("tas boxes: the message in white lines, one yellow close, no x") {
    LauncherLook l = look();
    REQUIRE(l.font);
    int closed = 0;
    auto rows = messageRows(*l.font, std::string(120, 'a') + " line 2547: key needs a key code 0..255, not 999", [&] { closed++; });
    REQUIRE(rows.size() >= 3);
    for (size_t i = 0; i + 1 < rows.size(); i++) {
        CHECK_FALSE(rows[i].act);
        CHECK_FALSE(rows[i].value);
        CHECK(rows[i].label != "why");
    }
    CHECK(rows.back().label == "close");
    CHECK_FALSE(rows.back().value);
    CHECK(rows.back().labelColor == kLauncherYellow);
    int closes = 0;
    for (auto& r : rows) closes += r.label == "close";
    CHECK(closes == 1);
    rows.back().act();
    CHECK(closed == 1);
    Modal m(*l.font, "tas movie", std::move(rows), 800, 600);
    m.noX = true;
    m.open();
    // the x's corner is nothing: no close by a press and lift there
    const auto& c = m.layout().close;
    m.pointer(1, (int)(c.x + c.w / 2), (int)(c.y + c.h / 2));
    CHECK(m.pointer(2, (int)(c.x + c.w / 2), (int)(c.y + c.h / 2)) != Modal::Closed);
    CHECK(m.isOpen());
}

TEST_CASE("stateslots: the slot's picture, the thumb at 64 x 48") {
    std::string zip = stateZip("rikn", "packed", 1762950000, "S01_START");
    engine::state::File f;
    engine::state::Refusal why;
    REQUIRE(engine::state::readZip(zip, "rikn", f, why));
    REQUIRE(f.thumb.size() > 12);
    CHECK(f.thumb.compare(0, 4, "RIFF") == 0);
    CHECK(f.thumb.compare(8, 4, "WEBP") == 0);
    formats::Bitmap full = webpPicture(f.thumb);
    CHECK(full.w == engine::state::kThumbW);
    CHECK(full.h == engine::state::kThumbH);
    formats::Bitmap p = ss::picture(f.thumb);
    REQUIRE(p.w == ss::kPicW);
    REQUIRE(p.h == ss::kPicH);
    // the picture's halves (a lossy webp: near, not the same)
    CHECK(red(p.px[(size_t)24 * 64 + 8]) > 24);
    CHECK(blue(p.px[(size_t)24 * 64 + 8]) < 8);
    CHECK(blue(p.px[(size_t)24 * 64 + 56]) > 24);
    CHECK(red(p.px[(size_t)24 * 64 + 56]) < 8);
    CHECK(ss::picture("").px.empty());
    CHECK(ss::picture("not a webp").px.empty());
}

TEST_CASE("game box: save state into a slot, its picture and line, load through the pane, download, delete") {
    GameBox::forgetKept();
    const Game* g = findGame("rikn");
    if (!g) return;
    std::string root = tmpDir("box");
    engine::state::setRunRelease("packed");
    GameBox b(*g, look(), 800, 600);
    REQUIRE(b.ready());
    b.setSaveDir(root + "/save/");
    b.setStateDir(ss::dirBeside(*g, root + "/save/"));
    CHECK(b.stateDir() == root + "/states-rikn/");
    b.open(1000, 10, 10);
    const Modal* m = b.modal();
    // no "load state" on the desktop: a slot loads by its own button
    REQUIRE(m->rows().size() == 3);
    CHECK(m->rows()[2].label == "save state");
    CHECK(m->rows()[2].value() == "save");
    CHECK(rowOf(*m, "load state") < 0);
    // a message of before, gone with the save's press
    b.notSaved("x", false);
    b.press("saveState");
    b.notSaved("the game is loading", false);
    CHECK(b.message() == "no state saved: the game is loading");
    CHECK(b.modal()->rows().size() == 4);

    // save: asked, the game hands the zip in at the end of a pass
    b.press("saveState");
    CHECK(b.wantSave());
    // the message of before gone, "saving..." in place of the row's value
    CHECK(b.message().empty());
    b.tick(1100);
    CHECK(b.modal()->rows()[2].value() == "saving...");
    CHECK(b.modal()->rows().size() == 3);
    const std::string zip = stateZip("rikn", "packed", 1762950000, "S01_START");
    b.saved(zip);
    CHECK_FALSE(b.wantSave());
    // the size in place of "save" for 2.5 s of the box's clock, then "save" again; no message row
    CHECK(GameBox::kSavedMs == 2500);
    CHECK(b.message().empty());
    CHECK(b.modal()->rows()[2].value() == "state saved (" + ss::sizeText(zip.size()) + ")");
    CHECK(b.modal()->rows()[2].color == 0);
    b.tick(1100 + GameBox::kSavedMs - 1);
    CHECK(b.modal()->rows()[2].value() == "state saved (" + ss::sizeText(zip.size()) + ")");
    b.tick(1100 + GameBox::kSavedMs);
    CHECK(b.modal()->rows()[2].value() == "save");
    // the widest it can be fits the row whole
    CHECK(b.fitSaved(1023 * 1024) == "state saved (1023 kB)");
    CHECK(b.fitSaved(99u << 20) == "state saved (99.0 MB)");
    REQUIRE(b.slots().size() == 1);
    CHECK(get(root + "/states-rikn/rikn-state-" + ss::stamp(1762950000) + ".zip") == zip);
    b.tick(1100 + GameBox::kSavedMs + 100);
    m = b.modal();
    REQUIRE(m->isOpen());
    // the slot: its line with the picture beside it, then load, download, delete on the line under it
    const int what = 3;
    REQUIRE(m->rows().size() == 7);
    CHECK(m->rows()[what].label == ss::line("S01_START", 1762950000));
    CHECK_FALSE(m->rows()[what].act);
    REQUIRE(m->rows()[what].pic);
    CHECK(m->rows()[what].pic->w == 64);
    CHECK(m->rows()[what].pic->h == 48);
    CHECK(m->rows()[what + 1].value() == "load");
    CHECK(m->rows()[what + 2].value() == "download");
    CHECK(m->rows()[what + 3].value() == "delete");
    CHECK(m->lineOf(what + 1) == m->lineOf(what) + 1);
    CHECK(m->lineOf(what + 2) == m->lineOf(what + 1));
    CHECK(m->lineOf(what + 3) == m->lineOf(what + 1));
    PickerRect info = m->rowAt(what), l = m->rowAt(what + 1), dl = m->rowAt(what + 2), del = m->rowAt(what + 3);
    CHECK(info.x == m->layout().pane.x + 12 + 72);
    CHECK(l.x == info.x);
    CHECK(dl.x > l.x + l.w);
    CHECK(del.x + del.w == m->rowAt(0).x + m->rowAt(0).w);
    // drawn: the picture at the row's left, its red half and its blue
    gfx::Surface pic;
    pic.resize(800, 600);
    const gfx::Surface& shown = b.compose(pic);
    const int px = m->layout().pane.x + 12, py = m->picAt(what).y;
    CHECK(m->picAt(what).x == px);
    CHECK(red(shown.px[(size_t)(py + 24) * 800 + px + 8]) > 24);
    CHECK(blue(shown.px[(size_t)(py + 24) * 800 + px + 56]) > 24);
    // in the middle of what shows of the slot, measured on the drawn picture: from the line's ink
    // top to the bottom edge of the buttons' frame, the gap above the picture and the one under it equal within 1 px
    {
        const uint16_t bg = (uint16_t)((0x19 >> 3) << 11 | (0x21 >> 2) << 5 | 0x30 >> 3);
        auto at = [&](int x, int y) { return shown.px[(size_t)y * 800 + x]; };
        int inkTop = -1, frameBottom = -1, picTop = -1, picBottom = -1;
        for (int y = info.y; y < info.y + info.h && inkTop < 0; y++)
            for (int x = info.x; x < info.x + info.w; x++)
                if (at(x, y) != bg) {
                    inkTop = y;
                    break;
                }
        for (int y = l.y + l.h + 3; y >= l.y && frameBottom < 0; y--)
            if (at(l.x + 2, y) != bg) frameBottom = y;
        for (int y = info.y - 10; y < l.y + l.h + 10; y++)
            if (red(at(px + 8, y)) > 24 && blue(at(px + 8, y)) < 8) {
                if (picTop < 0) picTop = y;
                picBottom = y;
            }
        REQUIRE(inkTop >= 0);
        REQUIRE(frameBottom >= 0);
        REQUIRE(picTop >= 0);
        CHECK(picBottom - picTop + 1 == ss::kPicH);
        CHECK(frameBottom == l.y + l.h - 1);
        const int above = picTop - inkTop, below = frameBottom - picBottom;
        CHECK(above >= 0);
        CHECK(std::abs(above - below) <= 1);
        MESSAGE("slot picture gaps: above " << above << " below " << below);
    }
    if (const char* f = std::getenv("BLOOMOO_STATEBOX_SHOT")) {
        std::string png = formats::encodePng(shown.w, shown.h, formats::toRgba(shown.px, {}));
        put(f, png);
    }

    // load: at once, as the page's slot load (no pane): the zip handed to the game, the box says so meanwhile
    b.press("load0");
    CHECK_FALSE(b.dropPane());
    // "loading..." in place of the slot's "load" until the game starts again
    CHECK(b.message().empty());
    CHECK(b.modal()->rows()[what + 1].value() == "loading...");
    std::string taken;
    REQUIRE(b.takeState(taken));
    CHECK(taken == zip);
    CHECK_FALSE(b.takeState(taken));
    b.close();

    // download: sdl's save dialog, the slot's own bytes
    b.open(2000, 10, 10);
    setDialogHook([&](bool save, const std::string& name) {
        CHECK(save);
        CHECK(name == ss::zipName(1762950000, "rikn"));
        return root + "/out/picked";
    });
    fs::create_directories(root + "/out");
    b.press("download0");
    b.tick(2100);
    setDialogHook(nullptr);
    CHECK(get(root + "/out/picked.zip") == zip);
    CHECK(b.message() == "state downloaded");

    // delete: at the first press, as the page's one tap
    b.press("delete0");
    CHECK(b.slots().empty());
    CHECK_FALSE(fs::exists(root + "/states-rikn/1.zip"));
    b.tick(9000);
    CHECK(b.modal()->rows().size() == 4);
    b.close();
    fs::remove_all(root);
}

TEST_CASE("game box: the refusals of a state, a save that waits") {
    GameBox::forgetKept();
    const Game* g = findGame("rikn");
    if (!g || !findGame("rikwa")) return;
    std::string root = tmpDir("refuse");
    engine::state::setRunRelease("packed");
    GameBox b(*g, look(), 800, 600);
    b.setStateDir(root + "/states-rikn/");
    std::string why;
    ss::Slot s;
    // another game's, another release's, as a slot (a zip put there by hand); a second apart, the newest first (in the
    // same second the names would order them, and each is named by its own game)
    REQUIRE(ss::put(root + "/states-rikn/", stateZip("rikwa", "packed", 1762950000, "X"), s, why));
    REQUIRE(ss::put(root + "/states-rikn/", stateZip("rikn", "disc-45f53c61-3d4ab6e9b1528f6a", 1762950001, "Y"), s, why));
    b.open(1000, 10, 10);
    REQUIRE(b.slots().size() == 2);
    // the game's check (app_main.cpp: engine::state::open, whose first part is readZip) refuses: the box's message
    // says why, as the page's "Not loaded: ...", no pane
    auto load = [&](const std::string& key) {
        b.press(key);
        CHECK_FALSE(b.dropPane());
        std::string taken;
        REQUIRE(b.takeState(taken));
        engine::state::File f;
        engine::state::Refusal r;
        CHECK_FALSE(engine::state::readZip(taken, "rikn", f, r));
        b.loadRefused(r.text);
        CHECK_FALSE(b.dropPane());
        CHECK(b.modal()->isOpen());
        CHECK(b.messageIsError());
        return b.message();
    };
    CHECK(load("load0") == "not loaded: this state is from another disc or data release and cannot be loaded");
    CHECK(load("load1") == "not loaded: this is a state of another game (rikwa)");
    // a dropped state's refusal stays a pane of its own
    std::string taken;
    b.dropped(stateZip("rikn", "packed", 1762950000, "Z"), dropzip::Where{true, "rikn", "packed", {"rikn", "rikwa"}}, 2000, 10, 10);
    b.key(SDLK_RETURN);
    REQUIRE(b.takeState(taken));
    b.loadRefused("the game data changed: x");
    REQUIRE(b.dropPane());
    CHECK(b.dropPane()->rows()[0].value() == "the game data changed: x");
    b.key(SDLK_ESCAPE);
    CHECK_FALSE(b.isOpen());

    // a save that is not possible now waits, the last reason said when the page's wait runs out
    b.open(5000, 10, 10);
    b.press("saveState");
    b.notSaved("the game is loading", true);
    CHECK(b.wantSave());
    b.tick(5000 + GameBox::kSaveWaitMs);
    b.notSaved("the game is loading", true);
    CHECK_FALSE(b.wantSave());
    CHECK(b.message() == "no state saved: the game is loading");
    CHECK(b.messageIsError());
    b.press("saveState");
    b.notSaved("not yet serialized: CXFoo\nCXBar", false);
    CHECK(b.message() == "no state saved: this part of the game cannot be saved yet (CXFoo)");
    b.close();

    // it fits the picture
    b.open(9000, 10, 10);
    CHECK(b.modal()->layout().pane.y >= 0);
    CHECK(b.modal()->layout().pane.y + b.modal()->layout().pane.h <= 600);
    b.close();
    // the five finger tap's: the states alone, the page's box a touch opened
    b.open(9500, 10, 10, true);
    CHECK(b.statesOnly());
    CHECK(b.modal()->rows()[0].label == "save state");
    CHECK(rowOf(*b.modal(), "load state") < 0);
    CHECK(rowOf(*b.modal(), "download save") < 0);
    b.close();
    b.open(9600, 10, 10);
    CHECK(b.modal()->rows()[0].label == "download save");
    b.close();
    engine::state::setRunRelease(std::string());
    fs::remove_all(root);
}

TEST_CASE("game box: the launcher's hover and click sounds on every button of the box and its panes, by the launcher's rules") {
    GameBox::forgetKept();
    const Game* g = findGame("rikn");
    if (!g) return;
    std::string root = tmpDir("sound");
    engine::state::setRunRelease("packed");
    LauncherLook l = look();
    l.hoverSound = toneWav(2205);
    l.clickSound = toneWav(1323);
    GameBox b(*g, l, 800, 600);
    REQUIRE(b.ready());
    // the box's own mixer (app_main.cpp gives it a device of its own, ownSound); the game's is not touched
    audio::Mixer snd, game;
    snd.setDeviceless();
    snd.setManual(true);
    game.setDeviceless();
    game.setManual(true);
    game.setMuted(true);
    b.setSound(&snd);
    int hooks = 0, clickHooks = 0;
    b.onHover = [&] { hooks++; };
    b.onClick = [&] { clickHooks++; };
    b.setSaveDir(root + "/save/");
    b.setStateDir(root + "/states-rikn/");
    std::string why;
    ss::Slot sl;
    for (int i = 0; i < 7; i++) REQUIRE(ss::put(root + "/states-rikn/", stateZip("rikn", "packed", 1762950000 + i, "S" + std::to_string(i)), sl, why));
    int heard = 0, clicked = 0;
    auto sounded = [&](int more) {
        heard += more;
        CHECK(b.soundsPlayed() == heard);
        CHECK(hooks == heard);
        CHECK(b.clicksPlayed() == clicked);
        CHECK(clickHooks == clicked);
        CHECK(voices(snd) == heard + clicked);
    };
    // a press: the click sound (the hover's only when the press is on a button not hovered yet)
    auto clicks = [&](int more) {
        clicked += more;
        sounded(0);
    };
    // opened with the pointer outside the pane: nothing
    b.open(1000, 0, 0);
    sounded(0);
    const Modal* m = b.modal();
    auto mid = [&](const PickerRect& r) { return std::pair<int, int>{r.x + r.w / 2, r.y + r.h / 2}; };
    // a list row brought whole into view by the wheel, the pointer off the buttons first: no sound
    auto show = [&](size_t i) {
        b.pointer(0, 0, 0);
        auto in = [&] {
            const PickerRect r = b.modal()->rowAt(i), l = b.modal()->listRect();
            return !b.modal()->inList(i) || (r.y >= l.y && r.y + r.h <= l.y + l.h);
        };
        for (int k = 0; k < 100 && !in(); k++) b.wheel(b.modal()->rowAt(i).y < b.modal()->listRect().y ? 0.25f : -0.25f);
        REQUIRE(in());
        sounded(0);
    };
    // every button of the box (the saves, the states, each slot's load, download and delete): once as the pointer
    // goes onto it, not again while it moves on it; a row that only tells something (a slot's line) none
    int buttons = 0, lines = 0;
    for (size_t i = 0; i < m->rows().size(); i++) {
        show(i);
        auto [x, y] = mid(m->rowAt(i));
        b.pointer(0, x, y);
        if (m->rows()[i].act) {
            sounded(1);
            buttons++;
            CHECK(m->hover() == (int)i);
        } else {
            sounded(0);
            lines++;
            CHECK(m->hover() == -1);
        }
        b.pointer(0, x + 1, y);
        sounded(0);
    }
    // download save, load save, save state, seven slots of three
    CHECK(buttons == 2 + 1 + 7 * 3);
    CHECK(lines == 7);
    // the x, once
    auto [cx, cy] = mid(m->layout().close);
    b.pointer(0, cx, cy);
    sounded(1);
    b.pointer(0, cx + 1, cy);
    sounded(0);
    // the arrows: a sound for each button they move onto, past the rows that only tell something
    b.pointer(0, 0, 0);
    b.key(SDLK_DOWN);
    sounded(1);
    CHECK(m->hover() == 0);
    for (int i = 0; i < 3; i++) b.key(SDLK_DOWN);
    sounded(3);
    CHECK(m->rows()[(size_t)m->hover()].value() == "load");
    b.key(SDLK_UP);
    sounded(1);
    // pressing: the click, the button stays hovered through the box's rebuild with no hover again
    CHECK(m->hover() == 2);
    const int del = rowOf(*m, ss::line("S6", 1762950006)) + 3;
    REQUIRE(del > 0);
    REQUIRE(m->rows()[(size_t)del].value() == "delete");
    show((size_t)del);
    auto [dx, dy] = mid(m->rowAt((size_t)del));
    b.pointer(0, dx, dy);
    sounded(1);
    // one press deletes (the page's one tap)
    b.pointer(1, dx, dy);
    sounded(0);
    b.pointer(2, dx, dy);
    clicks(1);
    b.tick(1100);
    m = b.modal();
    CHECK(b.slots().size() == 6);
    CHECK(m->hover() == del);
    sounded(0);
    // the wheel and a drag scroll with no sound and no click, wherever the pointer is: a drag's lift on a button presses nothing
    b.pointer(0, dx, dy);
    b.wheel(-1);
    b.wheel(1);
    sounded(0);
    b.pointer(1, dx, dy);
    b.pointer(0, dx, dy - 20);
    b.pointer(0, dx, dy - 40);
    b.pointer(2, dx, dy - 40);
    CHECK(b.slots().size() == 6);
    sounded(0);
    // a slot's download: sdl's dialog (cancelled here), no sound
    const int dl = rowOf(*m, ss::line("S0", 1762950000)) + 2;
    REQUIRE(m->rows()[(size_t)dl].value() == "download");
    show((size_t)dl);
    setDialogHook([&](bool, const std::string&) { return std::string(); });
    auto [wx, wy] = mid(m->rowAt((size_t)dl));
    b.pointer(0, wx, wy);
    sounded(1);
    b.pointer(1, wx, wy);
    b.pointer(2, wx, wy);
    clicks(1);
    b.tick(1400);
    setDialogHook(nullptr);
    sounded(0);
    // a slot's load: at once (the game takes it), no sound
    const int ld = dl - 1;
    auto [lx, ly] = mid(b.modal()->rowAt((size_t)ld));
    b.pointer(0, lx, ly);
    sounded(1);
    b.pointer(1, lx, ly);
    b.pointer(2, lx, ly);
    clicks(1);
    std::string taken;
    CHECK(b.takeState(taken));
    sounded(0);
    // a tap on a button not hovered yet (save state): its hover at the press, its click at the lift
    m = b.modal();
    auto [sx, sy] = mid(m->rowAt((size_t)rowOf(*m, "save state")));
    b.pointer(0, 0, 0);
    b.pointer(1, sx, sy);
    sounded(1);
    b.pointer(2, sx, sy);
    clicks(1);
    CHECK(b.wantSave());
    // escape closes with no click
    b.close();
    b.open(1500, 0, 0);
    b.key(SDLK_ESCAPE);
    CHECK_FALSE(b.isOpen());
    sounded(0);

    // a dropped state's pane (the confirm): it opens on load, the arrows and the pointer sound as in the box
    b.dropped(stateZip("rikn", "packed", 1762950000, "Z"), dropzip::Where{true, "rikn", "packed", {"rikn"}}, 2000, 0, 0);
    const Modal* d = b.dropPane();
    REQUIRE(d);
    sounded(0);
    const int yes = d->hover();
    REQUIRE(yes >= 0);
    b.key(SDLK_DOWN);
    sounded(1);
    CHECK(d->hover() != yes);
    auto [yx, yy] = mid(d->rowAt((size_t)yes));
    b.pointer(0, yx, yy);
    sounded(1);
    b.pointer(0, yx, yy + 1);
    sounded(0);
    auto [px, py] = mid(d->layout().close);
    b.pointer(0, px, py);
    sounded(1);
    b.key(SDLK_ESCAPE);
    CHECK_FALSE(b.isOpen());
    sounded(0);
    // the same pane confirmed by enter on load: a click, the state handed to the game
    b.dropped(stateZip("rikn", "packed", 1762950000, "Z"), dropzip::Where{true, "rikn", "packed", {"rikn"}}, 2500, 0, 0);
    REQUIRE(b.dropPane());
    b.key(SDLK_RETURN);
    clicks(1);
    CHECK(b.takeState(taken));
    b.close();
    // a file that is no zip of ours (a disc image over a game): the refusal's pane, its close button sounds
    b.dropped("not a zip at all", dropzip::Where{true, "rikn", "packed", {"rikn"}}, 3000, 0, 0);
    d = b.dropPane();
    REQUIRE(d);
    const int close = (int)d->rows().size() - 1;
    REQUIRE(d->rows()[(size_t)close].act);
    b.pointer(0, 0, 0);
    auto [rx, ry] = mid(d->rowAt((size_t)close));
    b.pointer(0, rx, ry);
    sounded(1);
    b.pointer(1, rx, ry);
    b.pointer(2, rx, ry);
    clicks(1);
    CHECK_FALSE(b.isOpen());

    // the sounds are the look's, at the launcher's volume and pan, heard on the box's mixer; the game's has none
    CHECK(snd.describe().find("vol 0 pan 0 loops 0 loop 0 paused 0 frames 2205") != std::string::npos);
    CHECK(snd.describe().find("vol 0 pan 0 loops 0 loop 0 paused 0 frames 1323") != std::string::npos);
    std::vector<int16_t> out;
    snd.advance(64, &out);
    bool loud = false;
    for (int16_t v : out) loud = loud || v != 0;
    CHECK(loud);
    CHECK(voices(game) == 0);
    CHECK(game.muted());

    // no mixer, or a look without the sound: the hook still, no sound
    b.setSound(nullptr);
    b.open(4000, 0, 0);
    // onto save state (asked already: its press does nothing more)
    for (int i = 0; i < 3; i++) b.key(SDLK_DOWN);
    REQUIRE(b.modal()->rows()[(size_t)b.modal()->hover()].label == "save state");
    CHECK(hooks == heard + 3);
    CHECK(b.soundsPlayed() == heard);
    b.key(SDLK_RETURN);
    CHECK(clickHooks == clicked + 1);
    CHECK(b.clicksPlayed() == clicked);
    b.close();
    engine::state::setRunRelease(std::string());
    fs::remove_all(root);
}

// tests/web/statezip_cross_test.js: STATEZIP_CROSS=DIR, this side's zip written first (cpp-state.zip), the page's
// read after it (web-state.zip, made by web/saves.js writeZip of its entries and a state.json of the page's own)
TEST_CASE("stateslots: across, this side's state zip for the page") {
    const char* dir = std::getenv("STATEZIP_CROSS");
    if (!dir || std::getenv("STATEZIP_CROSS_READ")) return;
    // with the cursor as the game showed it (cursor.webp, state.json cursorX...): a 3 x 2 one, its corners see through
    engine::state::File f;
    f.meta.game = "rikwa";
    f.meta.release = "packed";
    f.meta.savedAt = 1762950000;
    f.meta.scene = "S01_START";
    f.thumb = engine::state::thumbOf(halves());
    f.meta.hasCursor = true;
    f.meta.cursorX = 300, f.meta.cursorY = 200, f.meta.cursorHotX = 1, f.meta.cursorHotY = 0;
    f.cursor = engine::state::cursorWebp({0, 0, 0, 0, 255, 0, 0, 255, 0, 0, 0, 0, 0, 255, 0, 128, 0, 0, 255, 255, 0, 255, 0, 128}, 3, 2);
    REQUIRE(!f.cursor.empty());
    // and the picture without it (screenshot.webp): a 4 x 3 one
    std::vector<uint8_t> shotRgb;
    for (int i = 0; i < 12; i++) shotRgb.insert(shotRgb.end(), {(uint8_t)(i * 20), (uint8_t)(255 - i * 20), (uint8_t)(i * 8)});
    f.screenshot = engine::state::screenshotWebp(shotRgb, 4, 3);
    REQUIRE(!f.screenshot.empty());
    put(std::string(dir) + "/cpp-state.zip", engine::state::packZip(f));
}

TEST_CASE("stateslots: across, the page's state zip here") {
    const char* dir = std::getenv("STATEZIP_CROSS");
    if (!dir || !std::getenv("STATEZIP_CROSS_READ")) return;
    const std::string d = dir, zip = get(d + "/web-state.zip");
    // what it is by its content: a state of rikwa, of the page's scene and time
    dropzip::Found f = dropzip::classify(zip, {"rikn", "rikwa"});
    CHECK(f.kind == dropzip::Kind::State);
    CHECK(f.why.empty());
    CHECK(f.game == "rikwa");
    CHECK(f.scene == "S02_WEB");
    CHECK(f.savedAt == 1762950600);
    CHECK(f.release == "packed");
    dropzip::Where w;
    w.inGame = true;
    w.game = "rikwa";
    w.release = "packed";
    w.built = {"rikn", "rikwa"};
    CHECK(dropzip::decide(f, w).act == dropzip::Act::LoadState);
    w.game = "rikn";
    CHECK(dropzip::decide(f, w).act == dropzip::Act::None);
    // into a slot as the box keeps it: listed, its picture the one the page shows
    std::string why;
    ss::Slot s;
    REQUIRE(ss::put(d + "/states-rikwa/", zip, s, why));
    auto l = ss::list(d + "/states-rikwa/");
    REQUIRE(l.size() == 1);
    CHECK(l[0].scene == "S02_WEB");
    CHECK(l[0].thumb == get(d + "/thumb.webp"));
    formats::Bitmap p = ss::picture(l[0].thumb);
    REQUIRE(p.w == 64);
    REQUIRE(p.h == 48);
    CHECK(red(p.px[(size_t)24 * 64 + 8]) > 24);
    CHECK(blue(p.px[(size_t)24 * 64 + 56]) > 24);
    // the cursor the page's zip carries, as this side wrote it: its place, hot point and pixels
    engine::state::File st;
    engine::state::Refusal r;
    REQUIRE(engine::state::readZip(zip, "rikwa", st, r));
    REQUIRE(st.meta.hasCursor);
    CHECK(st.meta.cursorX == 300);
    CHECK(st.meta.cursorY == 200);
    CHECK(st.meta.cursorHotX == 1);
    CHECK(st.meta.cursorHotY == 0);
    std::vector<uint8_t> rgba;
    int cw = 0, ch = 0;
    REQUIRE(engine::state::cursorPixels(st.cursor, rgba, cw, ch));
    CHECK(cw == 3);
    CHECK(ch == 2);
    CHECK(rgba[4 * 1 + 0] == 255);
    CHECK(rgba[4 * 1 + 3] == 255);
    CHECK(rgba[4 * 0 + 3] == 0);
    CHECK(rgba[4 * 5 + 3] == 128);
    // the picture, the very bytes this side wrote, back pixel for pixel
    std::vector<uint8_t> rgb;
    int sw = 0, sh = 0;
    REQUIRE(engine::state::screenshotPixels(st.screenshot, rgb, sw, sh));
    CHECK(sw == 4);
    CHECK(sh == 3);
    for (int i = 0; i < 12; i++) {
        CHECK(rgb[i * 3] == (uint8_t)(i * 20));
        CHECK(rgb[i * 3 + 1] == (uint8_t)(255 - i * 20));
        CHECK(rgb[i * 3 + 2] == (uint8_t)(i * 8));
    }
}

TEST_CASE("game box: the slots in a list that scrolls, three and a half high: wheel, drag, keys, cut at its edges") {
    GameBox::forgetKept();
    const Game* g = findGame("rikn");
    if (!g) return;
    // a press that went onto "download save" or "load save" never shows sdl's real dialog (it waits for a person)
    setDialogHook([](bool, const std::string&) { return std::string(); });
    std::string root = tmpDir("scroll");
    engine::state::setRunRelease("packed");
    GameBox b(*g, look(), 800, 600);
    b.setSaveDir(root + "/save/");
    b.setStateDir(root + "/states-rikn/");
    std::string why;
    ss::Slot sl;
    for (int i = 0; i < 7; i++) REQUIRE(ss::put(root + "/states-rikn/", stateZip("rikn", "packed", 1762950000 + i, "S" + std::to_string(i)), sl, why));
    b.open(1000, 0, 0);
    const Modal* m = b.modal();
    REQUIRE(m->hasList());
    CHECK(rowOf(*m, "more states") < 0);
    const PickerRect list = m->listRect();
    // three and a half slots of two lines
    CHECK(list.h == GameBox::kSlotsShownPx);
    CHECK(list.h == 7 * kSettingsRowH);
    CHECK(m->maxScroll() == 7 * GameBox::kSlotH - list.h);
    const int first = rowOf(*m, ss::line("S6", 1762950006));
    REQUIRE(first == 3);
    CHECK(m->inList((size_t)first));
    CHECK_FALSE(m->inList(2));
    // the fourth slot: its line in view, its buttons cut off (the half that says there is more)
    const size_t fourth = (size_t)first + 3 * 4;
    CHECK(m->rows()[fourth].label == ss::line("S3", 1762950003));
    CHECK(m->visible(fourth));
    CHECK_FALSE(m->visible(fourth + 1));
    CHECK(m->layout().pane.y + m->layout().pane.h <= 600);

    // drawn: the region's rows only. under the list the pane's own colour, the bar at its right
    gfx::Surface pic;
    pic.resize(800, 600);
    const uint16_t paneBg = (uint16_t)((0x19 >> 3) << 11 | (0x21 >> 2) << 5 | 0x30 >> 3);
    {
        const gfx::Surface& shown = b.compose(pic);
        for (int x = list.x + 2; x < list.x + list.w - 8; x += 7) CHECK(shown.px[(size_t)(list.y + list.h + 2) * 800 + x] == paneBg);
        CHECK(shown.px[(size_t)(list.y + 4) * 800 + list.x + list.w - 4] != paneBg);
    }
    // scrolled 15 px: the first slot's picture cut at the list's top, nothing of it over the line above
    b.wheel(-0.5f);
    CHECK(m->scroll() == 15);
    {
        const gfx::Surface& shown = b.compose(pic);
        const int px = m->layout().pane.x + 12 + 8;
        CHECK(shown.px[(size_t)(list.y - 2) * 800 + px] == paneBg);
        CHECK(red(shown.px[(size_t)(list.y + 1) * 800 + px]) > 24);
        // BLOOMOO_STATEBOX_SHOT=FILE: the scrolled box, for a look
        if (const char* f = std::getenv("BLOOMOO_STATEBOX_SHOT")) put(f, formats::encodePng(shown.w, shown.h, formats::toRgba(shown.px, {})));
    }
    // the wheel: a line a turn, a trackpad's small turns add up, held at both ends
    b.wheel(-0.25f);
    b.wheel(-0.25f);
    CHECK(m->scroll() == 30);
    b.wheel(100);
    CHECK(m->scroll() == 0);
    b.wheel(-100);
    CHECK(m->scroll() == m->maxScroll());
    b.wheel(100);

    // the keys: the hovered button scrolled whole into view, a slot's buttons a line at a time, down to the last
    // slot's load and back up
    auto whole = [&](int i) {
        const PickerRect r = m->rowAt((size_t)i);
        return !m->inList((size_t)i) || (r.y >= list.y && r.y + r.h <= list.y + list.h);
    };
    for (int k = 0; k < 3 + 7; k++) {
        b.key(SDLK_DOWN);
        CHECK(whole(m->hover()));
    }
    CHECK(m->hover() == (int)m->rows().size() - 3);
    CHECK(m->rows()[(size_t)m->hover()].value() == "load");
    CHECK(m->scroll() == m->maxScroll());
    // right onto its delete, then up keeps that column
    b.key(SDLK_RIGHT);
    b.key(SDLK_RIGHT);
    CHECK(m->hover() == (int)m->rows().size() - 1);
    b.key(SDLK_UP);
    CHECK(m->hover() == (int)m->rows().size() - 5);
    CHECK(m->rows()[(size_t)m->hover()].value() == "delete");
    b.key(SDLK_LEFT);
    b.key(SDLK_LEFT);
    b.key(SDLK_DOWN);
    CHECK(m->hover() == (int)m->rows().size() - 3);
    for (int k = 0; k < 7; k++) {
        b.key(SDLK_UP);
        CHECK(whole(m->hover()));
    }
    CHECK(m->hover() == 2);
    CHECK(m->scroll() == 0);

    // a drag: a press on a button moved past kDragPx scrolls, its lift presses nothing
    auto mid = [&](const PickerRect& r) { return std::pair<int, int>{r.x + r.w / 2, r.y + r.h / 2}; };
    auto [lx, ly] = mid(m->rowAt((size_t)first + 1));
    REQUIRE(m->rows()[(size_t)first + 1].value() == "load");
    b.pointer(0, lx, ly);
    b.pointer(1, lx, ly);
    b.pointer(0, lx, ly - 20);
    CHECK(m->dragging());
    CHECK(m->hover() == -1);
    b.pointer(0, lx, ly - 40);
    CHECK(m->scroll() == 40);
    b.pointer(2, lx, ly - 40);
    CHECK_FALSE(m->dragging());
    std::string taken;
    CHECK_FALSE(b.takeState(taken));
    CHECK(b.modal()->isOpen());
    // dragged back down past the top: held there
    b.pointer(1, lx, ly);
    b.pointer(0, lx, ly + 200);
    b.pointer(2, lx, ly + 200);
    CHECK(m->scroll() == 0);
    CHECK_FALSE(b.takeState(taken));
    // a tap after a drag presses; a press that moves less than kDragPx is a tap too
    b.pointer(0, lx, ly);
    b.pointer(1, lx, ly);
    b.pointer(2, lx, ly);
    CHECK(b.takeState(taken));
    // (the box anew: no message row, the list where it was)
    m = b.modal();
    std::tie(lx, ly) = mid(m->rowAt((size_t)first + 1));
    // (the slot's button says what it does meanwhile: no restart here)
    REQUIRE(m->rows()[(size_t)first + 1].value() == "loading...");
    b.pointer(1, lx, ly);
    b.pointer(0, lx, ly - Modal::kDragPx);
    b.pointer(2, lx, ly - Modal::kDragPx);
    CHECK_FALSE(m->dragging());
    CHECK(b.takeState(taken));
    m = b.modal();
    // a button cut off by the list's edge is not hit outside it: the fourth slot's load under the list's bottom
    const PickerRect lst = m->listRect();
    const PickerRect cut = m->rowAt(fourth + 1);
    REQUIRE(m->rows()[fourth + 1].value() == "load");
    REQUIRE(cut.y >= lst.y + lst.h);
    b.pointer(0, cut.x + 4, cut.y + 4);
    CHECK(m->hover() == -1);
    // a press outside the list moved far is no drag (in the pane's margin left of the rows: no button under it, the
    // lift presses nothing; on "load save" it would open sdl's real dialog)
    b.pointer(0, 0, 0);
    const int margin = m->layout().pane.x + 4;
    b.pointer(1, margin, lst.y - 10);
    b.pointer(0, margin, lst.y - 60);
    CHECK_FALSE(m->dragging());
    CHECK(m->scroll() == 0);
    b.pointer(2, margin, lst.y - 60);
    CHECK(m->hover() == -1);
    b.close();

    // the bar: drawn 3 px wide, grabbed in a strip of kBarHitW right of the rows; its thumb dragged moves the list
    // as far as the thumb goes over its travel, a press on the track puts the thumb's middle there; no hover, the
    // lift presses nothing
    b.open(1500, 0, 0);
    m = b.modal();
    const PickerRect strip = m->barStrip(), thumb = m->barThumb(), l2 = m->listRect();
    CHECK(thumb.w == 3);
    CHECK(strip.w == Modal::kBarHitW);
    CHECK(strip.x == m->rowAt((size_t)first).x + m->rowAt((size_t)first).w);
    CHECK(strip.x + strip.w == l2.x + l2.w);
    CHECK(thumb.x >= strip.x);
    CHECK(thumb.x + thumb.w <= strip.x + strip.w);
    const int travel = l2.h - thumb.h, grabX = strip.x + 1, grabY = thumb.y + 5;
    b.pointer(0, grabX, grabY);
    CHECK(m->hover() == -1);
    b.pointer(1, grabX, grabY);
    CHECK(m->dragging());
    b.pointer(0, grabX - 200, grabY + travel / 2);
    CHECK(m->scroll() == (int)std::lround((double)(travel / 2) * m->maxScroll() / travel));
    CHECK(m->hover() == -1);
    b.pointer(0, grabX, grabY + travel + 50);
    CHECK(m->scroll() == m->maxScroll());
    b.pointer(2, grabX, grabY + travel + 50);
    CHECK_FALSE(m->dragging());
    CHECK_FALSE(b.takeState(taken));
    // the track above the thumb (now at the bottom): its middle under the pointer
    b.pointer(1, grabX, l2.y + 2);
    CHECK(m->scroll() == 0);
    b.pointer(2, grabX, l2.y + 2);
    b.close();

    // a trackpad's fingers are not the box's pointer (sdl on macos sends them beside the mouse's events); a screen's are
    CHECK_FALSE(GameBox::takesFinger(SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE));
    CHECK_FALSE(GameBox::takesFinger(SDL_TOUCH_DEVICE_INDIRECT_RELATIVE));
    CHECK(GameBox::takesFinger(SDL_TOUCH_DEVICE_DIRECT));
    CHECK(GameBox::takesFinger(SDL_TOUCH_DEVICE_INVALID));

    // a long message leaves the list less room: the box still fits the picture
    b.open(2000, 0, 0);
    b.press("saveState");
    std::string longWhy;
    for (int i = 0; i < 70; i++) longWhy += "because ";
    b.notSaved(longWhy, false);
    m = b.modal();
    CHECK(m->listRect().h < GameBox::kSlotsShownPx);
    CHECK(m->listRect().h >= kSettingsRowH);
    CHECK(m->layout().pane.y >= 0);
    CHECK(m->layout().pane.y + m->layout().pane.h <= 600);
    // two slots: the list as high as they are, nothing to scroll
    b.close();
    for (int i = 0; i < 5; i++) REQUIRE(ss::remove(b.slots()[(size_t)i]));
    b.open(3000, 0, 0);
    m = b.modal();
    CHECK(m->listRect().h == 2 * GameBox::kSlotH);
    CHECK(m->maxScroll() == 0);
    b.close();
    setDialogHook(nullptr);
    engine::state::setRunRelease(std::string());
    fs::remove_all(root);
}

TEST_CASE("game box: a state loading shows the picture 20% darker with \"loading save state...\" in its middle") {
    gfx::Surface s;
    s.resize(800, 600);
    // a white picture, and one pixel of each colour at full
    s.px.assign(s.px.size(), 0xffff);
    s.px[0] = 0xf800, s.px[1] = 0x07e0, s.px[2] = 0x001f;
    gfx::Surface d = s;
    drawLoadingState(d);
    // each channel at 80%, rounded: 31 -> 25, 63 -> 50
    CHECK(d.px[10] == (uint16_t)(25 << 11 | 50 << 5 | 25));
    CHECK(d.px[0] == (uint16_t)(25 << 11));
    CHECK(d.px[1] == (uint16_t)(50 << 5));
    CHECK(d.px[2] == (uint16_t)25);
    // the note in the middle: its box as the overlay's mode note has it, centred on 400, 300
    const gfx::Rect box = noteBox(kLoadingStateText, 400, 300);
    CHECK(box.x1 - box.x0 == (int)std::string(kLoadingStateText).size() * 6 + 12);
    CHECK(box.y1 - box.y0 == 18);
    CHECK((box.x0 + box.x1) / 2 == 400);
    CHECK((box.y0 + box.y1) / 2 == 300);
    int dark = 0, white = 0;
    for (int y = box.y0; y < box.y1; y++)
        for (int x = box.x0; x < box.x1; x++) {
            const uint16_t p = d.px[(size_t)y * 800 + x];
            dark += p == 0x2104;
            white += p == 0xffff;
        }
    CHECK(dark > (box.x1 - box.x0) * 18 / 2);
    CHECK(white > 100);
    // nothing white outside the box: the rest is all darkened
    for (int y = 0; y < 600; y += 7)
        for (int x = 0; x < 800; x += 7)
            if (!box.contains(x, y)) CHECK_FALSE(d.px[(size_t)y * 800 + x] == 0xffff);
}

TEST_CASE("stateslots: the cursor kept with a state: its layer as rgba and back over a picture, a state of before has none") {
    // a thing drawn: a solid 565 pixel and a half see-through one, on black and on white
    gfx::Surface b, w;
    b.resize(4, 1);
    w.resize(4, 1);
    b.px = {0, 0xf800, 0x0008, 0};
    w.px = {0xffff, 0xf800, 0x7bef | 0x0008, 0xffff};
    const std::vector<uint8_t> rgba = layerRgba(b, w, {0, 0, 4, 1});
    CHECK(rgba[3] == 0);
    CHECK(rgba[4 + 3] == 255);
    CHECK(rgba[12 + 3] == 0);
    CHECK(rgba[8 + 3] > 0);
    CHECK(rgba[8 + 3] < 255);
    // a solid pixel goes back to the very 565 colour it was drawn in
    gfx::Surface d;
    d.resize(4, 1);
    d.px.assign(4, 0x1234);
    blitRgba(d, rgba, 4, 1, 0, 0);
    CHECK(d.px[0] == 0x1234);
    CHECK(d.px[1] == 0xf800);
    CHECK(d.px[3] == 0x1234);
    // every 565 colour solid round trips
    for (int c = 0; c < 65536; c += 7) {
        b.px[1] = w.px[1] = (uint16_t)c;
        const std::vector<uint8_t> one = layerRgba(b, w, {1, 0, 2, 1});
        d.px[0] = 0;
        blitRgba(d, one, 1, 1, 0, 0);
        if (d.px[0] != (uint16_t)c) {
            CHECK(d.px[0] == (uint16_t)c);
            break;
        }
    }
    // a state of before: no cursor in the zip, none read
    engine::state::File f, g;
    f.meta.game = "rikn";
    engine::state::Refusal r;
    REQUIRE(engine::state::readZip(engine::state::packZip(f), "", g, r));
    CHECK_FALSE(g.meta.hasCursor);
    CHECK(g.cursor.empty());
    // fields without the picture, or the picture without the fields: none
    f.meta.hasCursor = true;
    REQUIRE(engine::state::readZip(engine::state::packZip(f), "", g, r));
    CHECK_FALSE(g.meta.hasCursor);
    f.cursor = engine::state::cursorWebp(std::vector<uint8_t>(4, 255), 1, 1);
    REQUIRE(engine::state::readZip(engine::state::packZip(f), "", g, r));
    CHECK(g.meta.hasCursor);
    CHECK(g.cursor == f.cursor);
}

TEST_CASE("game box: the list where it was left over the game's end and start again, clamped; the hover only under the pointer") {
    GameBox::forgetKept();
    const Game* g = findGame("rikn");
    if (!g) return;
    std::string root = tmpDir("kept");
    engine::state::setRunRelease("packed");
    std::string why;
    ss::Slot sl;
    for (int i = 0; i < 7; i++) REQUIRE(ss::put(root + "/states-rikn/", stateZip("rikn", "packed", 1762950000 + i, "S" + std::to_string(i)), sl, why));
    int lowLoad = -1;
    {
        GameBox a(*g, look(), 800, 600);
        a.setStateDir(root + "/states-rikn/");
        a.open(1000, 0, 0);
        // down the list, and a plain close and open keeps it
        a.wheel(-4);
        REQUIRE(a.modal()->scroll() == 120);
        a.close();
        a.open(1100, 0, 0);
        CHECK(a.modal()->scroll() == 120);
        // a lower slot's load: the box goes down, the game ends (this box with it)
        lowLoad = rowOf(*a.modal(), ss::line("S2", 1762950002)) + 1;
        REQUIRE(a.modal()->rows()[(size_t)lowLoad].value() == "load");
        const PickerRect r = a.modal()->rowAt((size_t)lowLoad);
        a.pointer(0, r.x + r.w / 2, r.y + r.h / 2);
        a.pointer(1, r.x + r.w / 2, r.y + r.h / 2);
        a.pointer(2, r.x + r.w / 2, r.y + r.h / 2);
        std::string taken;
        REQUIRE(a.takeState(taken));
        a.close();
    }
    CHECK(GameBox::kept("rikn").scroll == 120);
    // the game started again: its new box opens where the one before was left
    {
        GameBox b(*g, look(), 800, 600);
        b.setStateDir(root + "/states-rikn/");
        b.open(2000, 0, 0);
        CHECK(b.modal()->scroll() == 120);
        // the pointer on nothing: nothing lit, not the button the load was pressed on (it stayed lit
        // with the pointer elsewhere until a move)
        CHECK(b.modal()->hover() == -1);
        CHECK_FALSE(b.modal()->closeHover());
        b.close();
        // the pointer on that button as the box opens: lit at once, no move needed
        const PickerRect r = b.modal()->rowAt((size_t)lowLoad);
        b.open(2050, r.x + r.w / 2, r.y + r.h / 2);
        CHECK(b.modal()->hover() == lowLoad);
        b.close();
        // and off it again at the next open: nothing
        b.open(2060, 5, 5);
        CHECK(b.modal()->hover() == -1);
        b.close();
    }
    // fewer slots by then: clamped to the list there is
    for (int i = 0; i < 4; i++) REQUIRE(ss::remove(ss::list(root + "/states-rikn/")[0]));
    {
        GameBox c(*g, look(), 800, 600);
        c.setStateDir(root + "/states-rikn/");
        c.open(3000, 0, 0);
        // (three slots: no scroll at all)
        CHECK(c.modal()->maxScroll() == 0);
        CHECK(c.modal()->scroll() == 0);
        c.close();
    }
    // another game's box is its own
    if (const Game* w = findGame("rikwa")) {
        GameBox d(*w, look(), 800, 600);
        d.setStateDir(root + "/states-rikwa/");
        d.open(4000, 0, 0);
        CHECK_FALSE(d.modal()->hasList());
        d.close();
    }
    engine::state::setRunRelease(std::string());
    fs::remove_all(root);
}

TEST_CASE("stateslots: the picture kept with a state, lossless: every 565 colour back, a state of before has none") {
    // a 800 x 600 picture of every 565 colour (and more), widened as the presenter does
    std::vector<uint16_t> px(800 * 600);
    for (size_t i = 0; i < px.size(); i++) px[i] = (uint16_t)(i * 7919u);
    const std::vector<uint8_t> rgba = formats::toRgba(px, {});
    std::vector<uint8_t> rgb(px.size() * 3);
    for (size_t i = 0; i < px.size(); i++) rgb[i * 3] = rgba[i * 4], rgb[i * 3 + 1] = rgba[i * 4 + 1], rgb[i * 3 + 2] = rgba[i * 4 + 2];
    const std::string webp = engine::state::screenshotWebp(rgb, 800, 600);
    REQUIRE(!webp.empty());
    CHECK(webp.compare(12, 4, "VP8L") == 0);
    std::vector<uint8_t> back;
    int w = 0, h = 0;
    REQUIRE(engine::state::screenshotPixels(webp, back, w, h));
    CHECK(w == 800);
    CHECK(h == 600);
    CHECK(back == rgb);
    engine::state::File f, g;
    f.meta.game = "rikn";
    engine::state::Refusal r;
    REQUIRE(engine::state::readZip(engine::state::packZip(f), "", g, r));
    CHECK(g.screenshot.empty());
    f.screenshot = webp;
    REQUIRE(engine::state::readZip(engine::state::packZip(f), "", g, r));
    CHECK(g.screenshot == webp);
}

// a folder's slots for a zip and back: each under its game's and saved time's name, a numbered and a
// bare dated one of before too (the same second twice: _2), the oldest first, the folder's files keep their names;
// replaceAll puts a zip's in place of the folder's under the zip's names, the rest stays
TEST_CASE("stateslots: a folder's slots as a zip's files, and back") {
    std::string d = tmpDir("files") + "/states-rikn/";
    ss::Slot a, b;
    std::string why;
    REQUIRE(ss::put(d, stateZip("rikn", "packed", 1762950000, "A"), a, why));
    put(d + "3.zip", stateZip("rikn", "packed", 1762950000, "OLD"));
    REQUIRE(ss::put(d, stateZip("rikn", "packed", 1762960000, "B"), b, why));
    const std::string bare = ss::stamp(1762970000) + ".zip";
    put(d + bare, stateZip("rikn", "packed", 1762970000, "BARE"));
    put(d + "notes.txt", "kept");
    auto f = ss::files(d);
    REQUIRE(f.size() == 4);
    const std::string t0 = "rikn-state-" + ss::stamp(1762950000);
    CHECK((f[0].path == t0 + ".zip" || f[0].path == t0 + "_2.zip"));
    CHECK((f[1].path == t0 + ".zip" || f[1].path == t0 + "_2.zip"));
    CHECK(f[0].path != f[1].path);
    CHECK(f[2].path == "rikn-state-" + ss::stamp(1762960000) + ".zip");
    CHECK(f[2].data == get(d + b.name));
    CHECK(f[3].path == "rikn-state-" + bare);
    CHECK(f[3].data == get(d + bare));
    // the folder's own files keep their names
    CHECK(fs::exists(d + "3.zip"));
    CHECK(fs::exists(d + bare));
    // in place of another folder's: its slots go, its other files stay, the names as the zip has them
    std::string e = tmpDir("files2") + "/states-rikn/";
    put(e + "1.zip", stateZip("rikn", "packed", 5, "GONE"));
    put(e + "keep.txt", "x");
    REQUIRE(ss::replaceAll(e, f, why));
    auto l = ss::list(e);
    REQUIRE(l.size() == 4);
    CHECK(l[0].scene == "BARE");
    CHECK(l[1].scene == "B");
    for (auto& x : f) CHECK(get(e + x.path) == x.data);
    CHECK_FALSE(fs::exists(e + "1.zip"));
    // and round again: the same names, the same bytes
    auto f2 = ss::files(e);
    REQUIRE(f2.size() == f.size());
    for (size_t i = 0; i < f.size(); i++) CHECK(std::tie(f2[i].path, f2[i].data) == std::tie(f[i].path, f[i].data));
    CHECK(get(e + "keep.txt") == "x");
    // none: the slots emptied
    REQUIRE(ss::replaceAll(e, {}, why));
    CHECK(ss::list(e).empty());
    // a name with a folder in it, a dot first: refused, the slots as they were
    REQUIRE(ss::replaceAll(e, f, why));
    CHECK_FALSE(ss::replaceAll(e, {{"../x.zip", "z", 0}}, why));
    CHECK_FALSE(ss::replaceAll(e, {{".x.zip", "z", 0}}, why));
    CHECK(ss::list(e).size() == 4);
    // a zip of before: its old names are written as the zip has them, not renamed, and sort by their saved time
    std::string o = tmpDir("files3") + "/states-rikn/";
    const std::vector<savezip::File> old{{"1.zip", stateZip("rikn", "packed", 1762960000, "ONE"), 0},
                                         {bare, stateZip("rikn", "packed", 1762950000, "TWO"), 0}};
    REQUIRE(ss::replaceAll(o, old, why));
    CHECK(fs::exists(o + "1.zip"));
    CHECK(fs::exists(o + bare));
    auto lo = ss::list(o);
    REQUIRE(lo.size() == 2);
    CHECK(lo[0].name == "1.zip");
    CHECK(lo[1].name == bare);
    fs::remove_all(fs::path(d).parent_path().parent_path());
    fs::remove_all(fs::path(e).parent_path().parent_path());
    fs::remove_all(fs::path(o).parent_path().parent_path());
}

TEST_CASE("game box: \"exit to launcher\" under the slots' list, in place while it scrolls; the keys go a slot's buttons at a time") {
    GameBox::forgetKept();
    const Game* g = findGame("rikn");
    if (!g) return;
    setDialogHook([](bool, const std::string&) { return std::string(); });
    std::string root = tmpDir("exitrow");
    engine::state::setRunRelease("packed");
    GameBox b(*g, look(), 800, 600);
    b.setLauncherBack(true);
    b.setSaveDir(root + "/save/");
    b.setStateDir(root + "/states-rikn/");
    std::string why;
    ss::Slot sl;
    for (int i = 0; i < 7; i++) REQUIRE(ss::put(root + "/states-rikn/", stateZip("rikn", "packed", 1762950000 + i, "S" + std::to_string(i)), sl, why));
    b.open(1000, 0, 0);
    const Modal* m = b.modal();
    REQUIRE(m->hasList());
    const size_t exit = m->rows().size() - 1;
    REQUIRE(m->rows()[exit].label == "exit to launcher");
    CHECK_FALSE(m->inList(exit));
    CHECK(m->inList(exit - 1));
    const PickerRect list = m->listRect(), r = m->rowAt(exit);
    // 5 px lower than its line, the pane as high
    CHECK(r.y == list.y + list.h + 5);
    CHECK(r.y + r.h <= m->layout().pane.y + m->layout().pane.h);
    CHECK(m->layout().pane.y + m->layout().pane.h <= 600);
    // the list as high as without it, and as far to scroll
    CHECK(list.h == GameBox::kSlotsShownPx);
    CHECK(m->maxScroll() == 7 * GameBox::kSlotH - list.h);
    b.wheel(-100);
    CHECK(m->scroll() == m->maxScroll());
    CHECK(m->rowAt(exit).y == r.y);
    // the keys: down from save state onto the first slot's load, right to its delete, down a slot keeps delete
    b.wheel(100);
    b.pointer(0, 1, 1);
    for (int k = 0; k < 4; k++) b.key(SDLK_DOWN);
    CHECK(m->rows()[(size_t)m->hover()].value() == "load");
    const int load0 = m->hover();
    b.key(SDLK_RIGHT);
    CHECK(m->rows()[(size_t)m->hover()].value() == "download");
    b.key(SDLK_RIGHT);
    CHECK(m->hover() == load0 + 2);
    b.key(SDLK_DOWN);
    CHECK(m->hover() == load0 + 2 + 4);
    // to the last slot, then down: exit to launcher, up: back on that slot's delete
    for (int k = 0; k < 5; k++) b.key(SDLK_DOWN);
    CHECK(m->hover() == (int)exit - 1);
    b.key(SDLK_DOWN);
    CHECK(m->hover() == (int)exit);
    b.key(SDLK_UP);
    CHECK(m->hover() == (int)exit - 1);
    // a move to the same point leaves the keys' hover, a real one takes it
    b.key(SDLK_DOWN);
    b.pointer(0, 1, 1);
    CHECK(b.modal()->hover() == (int)exit);
    b.pointer(0, 2, 1);
    CHECK(b.modal()->hover() == -1);
    b.close();
    engine::state::setRunRelease(std::string());
    fs::remove_all(root);
}
