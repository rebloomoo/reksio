// rikn_cnv.bin: the script texts decoded ahead must read exactly like the coded files
#include <doctest.h>

#include "engine/runtime.h"
#include "engine/scene.h"
#include "formats/bundle.h"
#include "formats/cnvpack.h"
#include "formats/textcoder.h"
#include "platform/games.h"
#include "platform/vfs.h"
#include "script/cnv.h"

#include <filesystem>
#include <fstream>
#include <sstream>

using namespace bloomoo;
using namespace bloomoo::formats;
namespace fs = std::filesystem;

static std::string slurpFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

TEST_CASE("cnvpack: plain text reads back to the decoded lines") {
    std::vector<std::string> lines = {"OBJECT=X", "", "X:TYPE=INTEGER", "X:VALUE=1", ""};
    std::string coded = encodeText(lines, 3);
    auto plain = plainText(coded);
    REQUIRE(plain);
    CHECK(readTextLines(*plain) == readTextLines(coded));
    CHECK(plainText("")->empty());
    // a decoded line that holds a newline has no plain form, nor one ending in \r: the crt's text
    // mode would take it off
    CHECK(!plainText(encodeText({"A\r", "B"}, 2)));
    CHECK(!plainText(encodeText({"A\nB"}, 2)));
    // nor one whose first line would read as a header
    CHECK(!plainText(encodeText({"{<C:2>}", "X"}, 2)));
    CHECK(cnvPackable("dane/Game/GAME.CNV"));
    CHECK(cnvPackable("common/classes/x.Class"));
    CHECK(cnvPackable("dane/application.def"));
    CHECK(cnvPackable("dane/x.seq"));
    CHECK(cnvPackRaw("dane/x.SEQ"));
    CHECK(!cnvPackRaw("dane/x.cnv"));
    CHECK(!cnvPackable("dane/x.ann"));
    CHECK(!cnvPackable("dane.cnv/x"));
}

TEST_CASE("cnvpack: pack and unpack") {
    std::vector<CnvPackEntry> in = {{"dane/A.cnv", "OBJECT=A\n"}, {"b.def", ""}, {"c/C.class", std::string(70000, 'x')}};
    std::string blob = packCnv(in, "0123456789abcdef");
    CHECK(cnvPackKey(blob) == "0123456789abcdef");
    std::vector<CnvPackEntry> out;
    REQUIRE(unpackCnv(blob, out));
    REQUIRE(out.size() == in.size());
    for (size_t i = 0; i < in.size(); i++) {
        CHECK(out[i].name == in[i].name);
        CHECK(out[i].data == in[i].data);
    }
    CHECK(!unpackCnv(blob.substr(0, blob.size() - 3), out));
    CHECK(!unpackCnv("BMZ1", out));
}

#ifdef BLOOMOO_GAME_DIR
namespace {
// every file the test's own blob holds: scripts and small data files
size_t gameFilesPacked() {
    size_t n = 0;
    for (auto& e : fs::recursive_directory_iterator(fs::path(BLOOMOO_GAME_DIR)))
        if (e.is_regular_file() && cnvPackable(e.path().generic_string())) n++;
    return n;
}

std::vector<std::pair<std::string, fs::path>> gameScripts() {
    std::vector<std::pair<std::string, fs::path>> out;
    fs::path root(BLOOMOO_GAME_DIR);
    for (auto& e : fs::recursive_directory_iterator(root))
        if (e.is_regular_file() && cnvPackable(e.path().generic_string()) && !cnvPackRaw(e.path().generic_string()))
            out.push_back({fs::relative(e.path(), root).generic_string(), e.path()});
    std::sort(out.begin(), out.end());
    return out;
}

// the game's files through a packed data folder: symlinks to its folders, an index.txt that
// leaves the scripts out and the blob with them; or the game folder itself
struct Data {
    fs::path dir;
    explicit Data(bool blob) {
        fs::path game(BLOOMOO_GAME_DIR);
        dir = fs::temp_directory_path() / (blob ? "bloomoo_cnvpack_blob" : "bloomoo_cnvpack_none");
        fs::remove_all(dir);
        fs::create_directories(dir);
        for (auto& e : fs::directory_iterator(game)) fs::create_symlink(e.path(), dir / e.path().filename());
        std::ostringstream idx;
        std::vector<CnvPackEntry> files;
        for (auto& e : fs::recursive_directory_iterator(game)) {
            if (!e.is_regular_file()) continue;
            std::string rel = fs::relative(e.path(), game).generic_string();
            if (blob && cnvPackable(rel)) {
                auto plain = plainText(slurpFile(e.path()));
                REQUIRE(plain);
                files.push_back({rel, *plain});
                continue;
            }
            idx << rel << '\t' << rel << '\t' << e.file_size() << '\n';
        }
        if (blob) {
            std::ofstream(dir / platform::currentGame().cnvPack(), std::ios::binary) << packCnv(files, "test");
            idx << platform::currentGame().cnvPack() << '\t' << platform::currentGame().cnvPack() << "\t0\n";
        }
        std::ofstream(dir / "index.txt") << idx.str();
    }
};

// what a run shows: the scene and the screen, frame by frame
std::vector<std::string> trace(const char* scene, int frames) {
    engine::ManualClock clk;
    engine::Runtime rt{&clk};
    auto save = fs::temp_directory_path() / "bloomoo_cnvpack_save";
    fs::remove_all(save);
    platform::vfs().setSaveDir(save.string());
    if (scene) rt.startScene = scene;
    REQUIRE(rt.boot());
    std::vector<std::string> out;
    for (int i = 0; i < frames; i++) {
        clk.t += 17;
        REQUIRE(rt.frame());
        std::string_view px((const char*)rt.screen.px.data(), rt.screen.px.size() * sizeof(rt.screen.px[0]));
        out.push_back((rt.currentScene() ? rt.currentScene()->name() : "-") + " " + contentHash(px));
    }
    return out;
}
}

TEST_CASE("cnvpack: every script in the blob is the decoded original") {
    auto scripts = gameScripts();
    CHECK(scripts.size() == 48);
    std::vector<CnvPackEntry> files;
    for (auto& [rel, path] : scripts) {
        std::string raw = slurpFile(path);
        auto plain = plainText(raw);
        REQUIRE_MESSAGE(plain, rel);
        CHECK_MESSAGE(readTextLines(*plain) == readTextLines(raw), rel);
        files.push_back({rel, *plain});
    }
    std::vector<CnvPackEntry> back;
    REQUIRE(unpackCnv(packCnv(files, "k"), back));
    REQUIRE(back.size() == scripts.size());
    for (size_t i = 0; i < back.size(); i++) {
        CHECK(back[i].name == scripts[i].first);
        CHECK_MESSAGE(readTextLines(back[i].data) == readTextLines(slurpFile(scripts[i].second)), back[i].name);
    }
#ifdef BLOOMOO_DATA_DIR
    // and the one build.sh staged, when there is one: rikn's (BLOOMOO_GAME_DIR is RiKN's folder), so only when rikn
    // is the running game (a build without rikn stages another game's blob)
    std::string staged = platform::currentGame().key == "rikn"
                             ? slurpFile(fs::path(BLOOMOO_DATA_DIR) / platform::currentGame().dataDir /
                                         platform::currentGame().cnvPack())
                             : std::string();
    if (!staged.empty()) {
        REQUIRE(unpackCnv(staged, back));
        // the scripts decoded, the small data files byte for byte
        size_t n = 0;
        for (auto& e : back) {
            std::string raw = slurpFile(fs::path(BLOOMOO_GAME_DIR) / e.name);
            if (cnvPackRaw(e.name)) {
                CHECK_MESSAGE(e.data == raw, e.name);
                continue;
            }
            n++;
            CHECK_MESSAGE(e.data == *plainText(raw), e.name);
            CHECK_MESSAGE(readTextLines(e.data) == readTextLines(raw), e.name);
        }
        CHECK(n == scripts.size());
    }
#endif
}

// symlinks: an administrator's right on windows
#ifndef _WIN32
TEST_CASE("cnvpack: the vfs serves the blob, a run reads the same with or without it") {
    Data with(true), without(false);
    // scenes whose runs repeat frame for frame. not the save slots (a second run in the same
    // process differs from the first even on the same data) nor the market and hanoi (random)
    const char* scenes[] = {nullptr, "KONTROLA", "EIFELTOWER", "MAPA", "ZAJEZDNIA", "DZUNGLA"};
    std::vector<std::vector<std::string>> a, b;
    REQUIRE(platform::vfs().mount(with.dir.string()));
    // the 48 scripts and the game's small data files
        CHECK(platform::vfs().packedCount() == gameFilesPacked());
    CHECK(platform::vfs().exists("DANE\\APPLICATION.DEF"));
    auto def = platform::vfs().read("dane/application.def");
    REQUIRE(def);
    CHECK(script::parseCnv(*def).elements.size() ==
          script::parseCnv(slurpFile(fs::path(BLOOMOO_GAME_DIR) / "dane/application.def")).elements.size());
    for (const char* s : scenes) a.push_back(trace(s, 150));
    REQUIRE(platform::vfs().mount(without.dir.string()));
    CHECK(platform::vfs().packedCount() == 0);
    for (const char* s : scenes) b.push_back(trace(s, 150));
    for (size_t i = 0; i < a.size(); i++) {
        std::string name = scenes[i] ? scenes[i] : "start";
        CHECK_MESSAGE(a[i] == b[i], name);
    }
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    fs::remove_all(with.dir);
    fs::remove_all(without.dir);
}
#endif
#endif
