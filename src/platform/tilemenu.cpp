#include "platform/tilemenu.h"

#include "platform/hostpath.h"
#include "platform/playtime.h"
#include "platform/settings.h"
#include "platform/stateslots.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <sstream>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace bloomoo::platform {

std::string playedText(int64_t s) {
    if (s < 0) s = 0;
    char b[48];
    if (s < 60) std::snprintf(b, sizeof b, "%llds", (long long)s);
    else if (s < 3600) std::snprintf(b, sizeof b, "%lldm %02llds", (long long)(s / 60), (long long)(s % 60));
    else std::snprintf(b, sizeof b, "%lldh %02lldm %02llds", (long long)(s / 3600), (long long)(s / 60 % 60), (long long)(s % 60));
    return b;
}

std::string dateText(int64_t t) {
    if (t <= 0) return "-";
    std::time_t tt = (std::time_t)t;
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif
    char b[32];
    std::strftime(b, sizeof b, "%Y-%m-%d %H:%M", &tm);
    return b;
}

std::string mbText(int64_t n) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f MB", (n < 0 ? 0 : n) / 1048576.0);
    return b;
}

std::string clearText(int64_t cacheGame, bool counting) {
    // mbText puts what is not counted yet (-1) and no cache (-2) at 0.0
    std::string mb = mbText(cacheGame);
    if (counting && mb == "0.0 MB") return "calculating...";
    return "clear " + mb;
}

static std::string& saveRoot() {
    static std::string r;
    return r;
}
void setDesktopSaveRoot(const std::string& root) { saveRoot() = root; }
const std::string& desktopSaveRoot() { return saveRoot(); }
static std::pair<std::string, std::string>& namedSaveDir() {
    static std::pair<std::string, std::string> d;
    return d;
}
void setDesktopSaveDirOf(const std::string& key, const std::string& dir) { namedSaveDir() = {key, dir}; }

static std::pair<std::string, std::string>& discTag() {
    static std::pair<std::string, std::string> t;
    return t;
}
void setDiscSaveTag(const std::string& key, const std::string& tag) { discTag() = {key, tag}; }
const std::string& discSaveTag() { return discTag().second; }
static std::string discPart(const Game& g) {
    return !discTag().second.empty() && discTag().first == g.key ? "-disc-" + discTag().second : std::string();
}

std::string webSaveDirOf(const Game& g) { return g.webSaveDir + discPart(g); }
std::string webStateStore(const Game& g) { return g.key + discPart(g); }

// <pref path>/rebloomoo/<name>/ (made when it is not there), or under the checks' root
static std::string prefDir(const std::string& name) {
    if (!saveRoot().empty()) return saveRoot() + "/" + name + "/";
    std::string s = prefPath(name.c_str());
    return s.empty() ? name : s;
}

static bool named(const Game& g) { return !namedSaveDir().second.empty() && namedSaveDir().first == g.key; }
std::string desktopSaveDir(const Game& g) { return named(g) ? namedSaveDir().second : prefDir("save-" + g.key + discPart(g)); }
std::string packedSaveDir(const Game& g) { return named(g) && discPart(g).empty() ? namedSaveDir().second : prefDir("save-" + g.key); }
std::string packedStateDir(const Game& g) { return prefDir("states-" + g.key); }
std::string discStateDirOf(const Game& g, const std::string& tag) { return prefDir("states-" + g.key + "-disc-" + tag); }

#ifdef __EMSCRIPTEN__
// web/tilemenu.js Module.discStores: the tags of a game's disc stores the page knows, a line each
EM_JS(char*, discStoresOf, (const char* key), {
    var s = Module.discStores ? Module.discStores(UTF8ToString(key)) : '';
    return stringToNewUTF8(s);
});
#endif

std::vector<std::string> discSaveTags(const Game& g) {
    std::vector<std::string> out;
#ifdef __EMSCRIPTEN__
    char* t = discStoresOf(g.key.c_str());
    std::istringstream in(t);
    std::free(t);
    for (std::string l; std::getline(in, l);)
        if (!l.empty()) out.push_back(l);
#else
    // the folders beside the packed game's own: save-<key>-disc-<tag>
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path base = hostFsPath(prefDir("save-" + g.key)).parent_path().parent_path();
    const std::string head = "save-" + g.key + "-disc-";
    for (auto& e : fs::directory_iterator(base, ec)) {
        const std::string n = hostPathText(e.path().filename());
        if (e.is_directory(ec) && n.size() > head.size() && n.compare(0, head.size(), head) == 0) out.push_back(n.substr(head.size()));
    }
#endif
    std::sort(out.begin(), out.end());
    return out;
}

std::string discSaveDirOf(const Game& g, const std::string& tag) {
#ifdef __EMSCRIPTEN__
    return g.webSaveDir + "-disc-" + tag;
#else
    return prefDir("save-" + g.key + "-disc-" + tag);
#endif
}

std::string discLabel(const std::string& tag) {
    // "<stamp>-<print>": the engine dll's link day and the data print's first letters
    std::string day = "?";
    if (tag.size() >= 8) {
        const std::time_t t = (std::time_t)std::strtoul(tag.substr(0, 8).c_str(), nullptr, 16);
        std::tm tm{};
#ifdef _WIN32
        gmtime_s(&tm, &t);
#else
        gmtime_r(&t, &tm);
#endif
        char b[16];
        std::strftime(b, sizeof b, "%Y-%m-%d", &tm);
        day = b;
    }
    const size_t dash = tag.find('-');
    return "disc " + day + (dash == std::string::npos ? std::string() : " " + tag.substr(dash + 1, 4));
}

// the desktop's save states: states-<game> beside save-<game>, a zip per slot (engine/state/savestate.h)
std::string stateFolderName(const Game& g) { return "states-" + g.key + discPart(g); }
std::string desktopStateDir(const Game& g) {
    std::string now = stateFolderName(g);
    if (!saveRoot().empty()) return saveRoot() + "/" + now + "/";
    std::string s = prefPath(now.c_str());
    return s.empty() ? now : s;
}
std::string desktopStateFile(const Game& g, const std::string& slot) { return desktopStateDir(g) + slot + ".zip"; }

#ifdef __EMSCRIPTEN__
// web/tilemenu.js: the game's saves read from its store, its data in the cache, the save box's ways
EM_JS(void, tilePageOpen, (const char* id, const char* save, const char* dir), {
    if (Module.tileMenu) Module.tileMenu.open({ id: UTF8ToString(id), save: UTF8ToString(save), dir: UTF8ToString(dir) });
});
EM_JS(char*, tilePageState, (), {
    var s = Module.tileMenu ? Module.tileMenu.state() : '';
    return stringToNewUTF8(s);
});
EM_JS(void, tilePageAct, (const char* op), { if (Module.tileMenu) Module.tileMenu.act(UTF8ToString(op)); });
EM_JS(void, tilePageClose, (), { if (Module.tileMenu) Module.tileMenu.close(); });
#endif

TileMenu::TileMenu(const Game& g) : game_(g) {
    discTags_ = discSaveTags(g);
#ifndef __EMSCRIPTEN__
    saveDir_ = desktopSaveDir(g);
    for (const std::string& t : discTags_) discCount_[t] = (int)savezip::folderFiles(discSaveDirOf(g, t)).size();
#endif
#ifdef __EMSCRIPTEN__
    tilePageOpen(g.key.c_str(), g.webSaveDir.c_str(), g.dataDir.c_str());
#endif
}

TileMenu::~TileMenu() { closed(); }

void TileMenu::closed() {
    armedKey_.clear();
    // a dialog still up answers into nothing
    saveAsk_.reset();
    openAsk_.reset();
    pending_.clear();
    page_.importPending = false;
#ifdef __EMSCRIPTEN__
    tilePageClose();
#endif
}

bool TileMenu::armed(const std::string& key) const { return armedKey_ == key && now_ - armedAt_ < kConfirmMs; }

std::string TileMenu::valueOf(const std::string& key, const std::string& normal) const {
    auto it = status_.find(key);
    if (it != status_.end() && now_ < it->second.second) return it->second.first;
    if (armed(key)) return "press again to clear";
    return normal;
}

void TileMenu::press(const std::string& key) {
    // the clearing takes a second press (a load over saves there are has the page's own, web/tilemenu.js)
    bool confirm = key == "clearGame";
    if (confirm && !armed(key)) {
        armedKey_ = key;
        armedAt_ = now_;
        status_.erase(key);
        return;
    }
    armedKey_.clear();
    status_.erase(key);
#ifdef __EMSCRIPTEN__
    tilePageAct(key.c_str());
    // what the page said at the press ("clearing...") shows with it, not a frame later
    readPage();
#else
    // the desktop: one dialog at a time
    if (saveAsk_ || openAsk_) return;
    if (key == "export") {
        auto files = savezip::folderFiles(saveDir_);
        if (files.empty()) return say(key, "no saves");
        std::time_t t = std::time(nullptr);
        // the game's play record with them: the running game's clock written down first
        flushPlayClock();
        savezip::GamePlay play;
        if (auto it = settings().play.find(game_.key); it != settings().play.end()) play = {true, it->second.seconds, it->second.last};
        // and its state slots, beside its save folder
        const savezip::GameStates states{true, stateslots::files(stateslots::dirBeside(game_, saveDir_))};
        packed_ = savezip::packGame(files, game_.key, t, play, &states);
        saveAsk_ = askSaveZip(savezip::zipName(t, game_.key));
    } else if (key == "import") {
        if (!pending_.empty()) return desktopReplace();
        openAsk_ = askOpenZip();
    }
    desktopTick();
#endif
}

// a path from the save dialog with .zip at its end
[[maybe_unused]] static std::string zipPath(std::string p) {
    std::string l = p;
    for (auto& c : l) c = (char)std::tolower((unsigned char)c);
    if (l.size() < 4 || l.compare(l.size() - 4, 4, ".zip") != 0) p += ".zip";
    return p;
}

void TileMenu::desktopTick() {
    if (saveAsk_)
        if (auto path = saveAsk_->take()) {
            saveAsk_.reset();
            // a cancel says nothing
            if (!path->empty()) say("export", savezip::writeFile(zipPath(*path), packed_) ? "downloaded" : "could not write it");
            packed_.clear();
        }
    if (openAsk_)
        if (auto path = openAsk_->take()) {
            openAsk_.reset();
            if (!path->empty()) openPicked(*path);
        }
}

void TileMenu::openPicked(const std::string& path) {
    std::string buf, why;
    std::vector<savezip::File> files;
    if (!savezip::readFile(path, buf, savezip::kMaxTotal)) return say("import", "could not read it");
    if (onPicked) return onPicked(buf);
    std::string name = hostPathText(hostFsPath(path).filename());
    savezip::GamePlay play;
    savezip::GameStates states;
    if (!savezip::readGame(buf, name, game_.key, files, why, &play, &states)) return say("import", savezip::shortWhy(why));
    pending_ = std::move(files);
    pendingPlay_ = play;
    pendingStates_ = std::move(states);
    page_.importPending = true;
    // nothing there to lose: in at once; else the row asks for a second press
    if (savezip::folderFiles(saveDir_).empty()) desktopReplace();
}

void TileMenu::desktopReplace() {
    std::vector<savezip::File> files = std::move(pending_);
    const savezip::GamePlay play = pendingPlay_;
    const savezip::GameStates states = std::move(pendingStates_);
    pending_.clear();
    pendingPlay_ = {};
    pendingStates_ = {};
    page_.importPending = false;
    std::string why;
    if (!savezip::replaceFolder(saveDir_, files, why)) return say("import", savezip::shortWhy(why));
    say("import", "loaded " + std::to_string(files.size()) + (files.size() == 1 ? " file" : " files"));
    if (onReplaced) return onReplaced(files, play, states);
    // the launcher: its state slots from the zip (one of before leaves them)
    if (states.has && !stateslots::replaceAll(stateslots::dirBeside(game_, saveDir_), states.files, why)) return say("import", "could not write the states");
    // the launcher: the game's play time from the zip (one without leaves it as it is)
    if (play.has) {
        settings().play[game_.key] = {play.seconds, play.last};
        saveSettings();
    }
}

void TileMenu::tick(uint64_t nowMs) {
    now_ = nowMs;
#ifndef __EMSCRIPTEN__
    desktopTick();
#else
    readPage();
#endif
}

void TileMenu::readPage() {
#ifdef __EMSCRIPTEN__
    char* t = tilePageState();
    std::istringstream in(t);
    std::free(t);
    std::string line;
    std::vector<std::string> l;
    while (std::getline(in, line)) l.push_back(line);
    if (l.size() < 11) return;
    auto num = [&](size_t i) { return (int64_t)std::strtoll(l[i].c_str(), nullptr, 10); };
    page_.files = (int)num(0);
    page_.bytes = num(1);
    page_.newest = num(2);
    page_.cacheGame = num(3);
    page_.cacheAll = num(4);
    page_.importPending = num(5) != 0;
    page_.busy = num(9) != 0;
    page_.counting = num(10) != 0;
    // "<tag>:<files>,..." of the disc stores, when the page has counted them
    page_.discFiles.clear();
    if (l.size() > 11) {
        std::istringstream ds(l[11]);
        for (std::string d; std::getline(ds, d, ',');)
            if (size_t c = d.rfind(':'); c != std::string::npos) page_.discFiles[d.substr(0, c)] = std::atoi(d.c_str() + c + 1);
    }
    // the page wrote the settings (a loaded zip's play time): read again, the menu's playtime rows with them
    if (l.size() > 12) {
        const int sseq = std::atoi(l[12].c_str());
        if (sseq != settingsSeq_) {
            settingsSeq_ = sseq;
            loadSettings();
        }
    }
    int seq = (int)num(6);
    if (seq != page_.statusSeq) {
        page_.statusSeq = seq;
        if (!l[7].empty()) status_[l[7]] = {l[8], now_ + kStatusMs};
        // said while the page works ("clearing..."): it stays until the page is done, however long that takes
        working_ = page_.busy ? l[7] : "";
    }
    if (!page_.busy) working_.clear();
    auto it = status_.find(working_);
    if (it != status_.end()) it->second.second = now_ + kStatusMs;
#endif
}

std::vector<ModalRow> TileMenu::rows() {
    std::vector<ModalRow> r;
    const std::string key = game_.key;
    r.push_back({"playtime", [key] {
        auto& p = settings().play;
        auto it = p.find(key);
        return playedText(it == p.end() ? 0 : it->second.seconds);
    }, nullptr});
    r.push_back({"last played", [key] {
        auto& p = settings().play;
        auto it = p.find(key);
        return dateText(it == p.end() ? 0 : it->second.last);
    }, nullptr});
    // the desktop has no downloaded data: no clear row there
    r.push_back({"download save", [this] { return valueOf("export", "save"); }, [this] { press("export"); }});
    r.push_back({"load save", [this] { return valueOf("import", page_.importPending ? "press again to replace" : "load"); }, [this] { press("import"); }});
    // a disc's own saves: a row each, its files; "save all data" carries them
    for (const std::string& tag : discTags_)
        r.push_back({discLabel(tag), [this, tag] {
#ifdef __EMSCRIPTEN__
            auto it = page_.discFiles.find(tag);
            const int n = it == page_.discFiles.end() ? -1 : it->second;
#else
            const int n = discCount_.count(tag) ? discCount_.at(tag) : 0;
#endif
            if (n < 0) return std::string("reading...");
            return n == 0 ? std::string("no saves") : std::to_string(n) + (n == 1 ? " file" : " files");
        }, nullptr});
#ifdef __EMSCRIPTEN__
    r.push_back({"clear downloaded data", [this] { return valueOf("clearGame", clearText(page_.cacheGame, page_.counting)); },
                 [this] { press("clearGame"); }});
#endif
    return r;
}

}
