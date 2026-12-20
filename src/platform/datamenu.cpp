#include "platform/datamenu.h"

#include "platform/hostpath.h"
#include "platform/settings.h"
#include "platform/stateslots.h"
#include "platform/tilemenu.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <sstream>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace bloomoo::platform {

#ifdef __EMSCRIPTEN__
// web/tilemenu.js Module.dataMenu: games is "<key> <save folder>" lines
EM_JS(void, dataPageOpen, (const char* games), { if (Module.dataMenu) Module.dataMenu.open(UTF8ToString(games)); });
EM_JS(char*, dataPageState, (), {
    var s = Module.dataMenu ? Module.dataMenu.state() : '';
    return stringToNewUTF8(s);
});
EM_JS(void, dataPageAct, (const char* op), { if (Module.dataMenu) Module.dataMenu.act(UTF8ToString(op)); });
EM_JS(void, dataPageClose, (), { if (Module.dataMenu) Module.dataMenu.close(); });
#endif

DataMenu::DataMenu(std::vector<const Game*> games) : games_(std::move(games)) {}

DataMenu::~DataMenu() { closed(); }

void DataMenu::opened() {
    status_.clear();
    // the page counts its answers from 0 again at each open
    seq_ = settingsSeq_ = 0;
#ifdef __EMSCRIPTEN__
    // the page's copy with every key, for the zip's settings.ini (the page keeps only what was ever written)
    saveSettings(false);
    std::string t;
    for (const Game* g : games_) t += g->key + " " + g->webSaveDir + "\n";
    dataPageOpen(t.c_str());
#endif
}

void DataMenu::closed() {
    saveAsk_.reset();
    openAsk_.reset();
    pending_ = {};
    pendingUp_ = false;
    pendingOnly_.clear();
    packed_.clear();
#ifdef __EMSCRIPTEN__
    dataPageClose();
#endif
}

std::string DataMenu::valueOf(const std::string& key, const std::string& normal) const {
    auto it = status_.find(key);
    if (it != status_.end() && now_ < it->second.second) return it->second.first;
    return normal;
}

std::vector<ModalRow> DataMenu::rows() {
    std::vector<ModalRow> r;
    r.push_back({"save all data", [this] { return valueOf("saveAll", "save"); }, [this] { press("saveAll"); }});
    r.back().tip = "all saves, settings and play times in one zip";
    r.push_back({"load all data", [this] { return valueOf("loadAll", pendingText()); }, [this] { press("loadAll"); }});
    r.back().tip = "restores a save all data zip (press twice)\na single game's zip replaces only that game's saves";
    return r;
}

std::string DataMenu::pendingText() const {
    if (!pendingUp_) return "load";
    return pendingOnly_.empty() ? "press again to replace" : onlyText(pendingOnly_);
}

std::string DataMenu::onlyText(const std::string& game) { return "replace " + game + "'s saves only"; }

std::string DataMenu::pack(std::time_t now) const {
    std::vector<std::pair<std::string, std::vector<savezip::File>>> games, discs;
    for (const Game* g : games_) games.push_back({g->key, savezip::folderFiles(packedSaveDir(*g))});
    // and each disc's own folder
    for (const Game* g : games_)
        for (const std::string& tag : discSaveTags(*g)) discs.push_back({g->key + "-disc-" + tag, savezip::folderFiles(discSaveDirOf(*g, tag))});
    // every game's and disc's state slots
    std::map<std::string, std::vector<savezip::File>> states;
    for (const Game* g : games_) {
        states[g->key] = stateslots::files(packedStateDir(*g));
        for (const std::string& tag : discSaveTags(*g)) states[g->key + "-disc-" + tag] = stateslots::files(discStateDirOf(*g, tag));
    }
    std::string set, stats;
    savezip::splitSettings(settingsText(settings()), set, stats);
    return savezip::packData(games, set, stats, now, discs, states);
}

bool DataMenu::apply(const savezip::Data& d, std::string& why) {
    // every game's folder in turn; one that cannot be written puts back those done before it
    std::vector<std::pair<std::string, std::vector<savezip::File>>> done;
    for (auto& [key, files] : d.games) {
        auto g = std::find_if(games_.begin(), games_.end(), [&](const Game* x) { return x->key == key; });
        if (g == games_.end()) continue;
        // the packed game's folder, also while a disc of it runs (a load over a game, dropzip.h)
        std::string dir = packedSaveDir(**g);
        auto old = savezip::folderFiles(dir);
        if (!savezip::replaceFolder(dir, files, why)) {
            std::string ignored;
            for (auto& [dir2, files2] : done) savezip::replaceFolder(dir2, files2, ignored);
            return false;
        }
        done.push_back({dir, std::move(old)});
    }
    // the discs' folders the same way, made where they are not yet
    for (auto& [name, files] : d.discs) {
        std::string key, tag;
        if (!savezip::discFolder(name, key, tag)) continue;
        auto g = std::find_if(games_.begin(), games_.end(), [&](const Game* x) { return x->key == key; });
        if (g == games_.end()) continue;
        std::string dir = discSaveDirOf(**g, tag);
        auto old = savezip::folderFiles(dir);
        if (!savezip::replaceFolder(dir, files, why)) {
            std::string ignored;
            for (auto& [dir2, files2] : done) savezip::replaceFolder(dir2, files2, ignored);
            return false;
        }
        done.push_back({dir, std::move(old)});
    }
    // the state slots of each game and disc the zip covers (a zip of before covers none)
    for (auto& [name, files] : d.states) {
        std::string key, tag;
        if (!savezip::discFolder(name, key, tag)) key = name, tag.clear();
        auto g = std::find_if(games_.begin(), games_.end(), [&](const Game* x) { return x->key == key; });
        if (g == games_.end()) continue;
        const std::string dir = tag.empty() ? packedStateDir(**g) : discStateDirOf(**g, tag);
        if (!stateslots::replaceAll(dir, files, why)) {
            std::string ignored;
            for (auto& [dir2, files2] : done) savezip::replaceFolder(dir2, files2, ignored);
            return false;
        }
    }
    // a game's own zip: that game's play time from it, the rest of the settings as they are
    if (!d.only.empty() && d.play.has && !d.hasSettings) {
        settings().play[d.only] = {d.play.seconds, d.play.last};
        saveSettings();
    }
    if (d.hasSettings) {
        Settings s = settingsFromText(d.settings + d.stats);
        // the window as it is now: fullscreen is where the last run ended, not a choice
        s.fullscreen = settings().fullscreen;
        settings() = s;
        saveSettings();
    }
    return true;
}

void DataMenu::settingsLoaded() {
    if (onSettingsLoaded) onSettingsLoaded();
}

static size_t fileCount(const savezip::Data& d) {
    size_t n = 0;
    for (auto& [k, f] : d.games) n += f.size();
    for (auto& [k, f] : d.discs) n += f.size();
    return n;
}

void DataMenu::press(const std::string& key) {
    status_.erase(key);
#ifdef __EMSCRIPTEN__
    dataPageAct(key.c_str());
#else
    if (saveAsk_ || openAsk_) return;
    if (key == "saveAll") {
        std::time_t t = std::time(nullptr);
        packed_ = pack(t);
        saveAsk_ = askSaveZip(savezip::dataName(t));
    } else if (key == "loadAll") {
        if (pendingUp_) {
            pendingUp_ = false;
            pendingOnly_.clear();
            std::string why;
            savezip::Data d = std::move(pending_);
            pending_ = {};
            int threads = settings().threads;
            if (!apply(d, why)) return say(key, savezip::shortWhy(why));
            if (d.hasSettings) settingsLoaded();
            size_t n = fileCount(d);
            say(key, settings().threads != threads ? "loaded, reloads on close" : "loaded " + std::to_string(n) + (n == 1 ? " file" : " files"));
            return;
        }
        openAsk_ = askOpenZip();
    }
    desktopTick();
#endif
}

[[maybe_unused]] static std::string zipPath(std::string p) {
    std::string l = p;
    for (auto& c : l) c = (char)std::tolower((unsigned char)c);
    if (l.size() < 4 || l.compare(l.size() - 4, 4, ".zip") != 0) p += ".zip";
    return p;
}

void DataMenu::desktopTick() {
    if (saveAsk_)
        if (auto path = saveAsk_->take()) {
            saveAsk_.reset();
            if (!path->empty()) say("saveAll", savezip::writeFile(zipPath(*path), packed_) ? "saved" : "could not write it");
            packed_.clear();
        }
    if (openAsk_)
        if (auto path = openAsk_->take()) {
            openAsk_.reset();
            if (path->empty()) return;
            std::string buf, why;
            if (!savezip::readFile(*path, buf, savezip::kMaxTotal)) return say("loadAll", "could not read it");
            if (onPicked) return onPicked(buf);
            std::vector<std::string> known;
            for (const Game* g : games_) known.push_back(g->key);
            savezip::Data d;
            if (!savezip::readData(buf, hostPathText(hostFsPath(*path).filename()), known, d, why)) return say("loadAll", savezip::shortWhy(why));
            // checked whole: written only at the second press
            pendingOnly_ = d.oldRikn ? std::string("RiKN") : d.only;
            pending_ = std::move(d);
            pendingUp_ = true;
        }
}

void DataMenu::tick(uint64_t nowMs) {
    now_ = nowMs;
#ifndef __EMSCRIPTEN__
    desktopTick();
#else
    char* t = dataPageState();
    std::istringstream in(t);
    std::free(t);
    std::string line;
    std::vector<std::string> l;
    while (std::getline(in, line)) l.push_back(line);
    if (l.size() < 7) return;
    pendingUp_ = std::atoi(l[1].c_str()) != 0;
    // a game's own zip waiting: its name (the page's eighth line: the key, "RiKN" for an old rikn zip)
    pendingOnly_ = pendingUp_ && l.size() > 7 ? l[7] : std::string();
    int seq = std::atoi(l[2].c_str()), sseq = std::atoi(l[6].c_str());
    // the page wrote the settings: the engine reads them again and the window takes them
    std::string text = l[4];
    if (sseq != settingsSeq_) {
        settingsSeq_ = sseq;
        int threads = settings().threads;
        loadSettings();
        settingsLoaded();
        // the page's own share of them (mix, haptics) at once
        saveSettings();
        if (settings().threads != threads) text = "loaded, reloads on close";
    }
    if (seq != seq_) {
        seq_ = seq;
        if (!l[3].empty()) say(l[3], text);
    }
#endif
}

}
