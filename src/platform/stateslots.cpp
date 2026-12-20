#include "platform/stateslots.h"

#include "engine/state/container.h"
#include "platform/dropzip.h"
#include "platform/gamepicker.h"
#include "platform/hostpath.h"
#include "platform/savezip.h"
#include "platform/tilemenu.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <system_error>

namespace bloomoo::platform::stateslots {

namespace fs = std::filesystem;

// "<n>.zip" -> n, 0 for any other name
static int numberOf(const std::string& name) {
    if (name.size() < 5 || name.compare(name.size() - 4, 4, ".zip") != 0) return 0;
    const std::string n = name.substr(0, name.size() - 4);
    if (n.empty() || n.size() > 9 || n.find_first_not_of("0123456789") != std::string::npos || n[0] == '0') return 0;
    return std::atoi(n.c_str());
}
static bool zipNamed(const std::string& name) {
    return name.size() > 4 && name.compare(name.size() - 4, 4, ".zip") == 0 && name.find_first_of("/\\") == std::string::npos && name[0] != '.';
}
// a slot's id: n of "<n>.zip", else its name's fnv (positive, past the numbers a folder of before has)
static int idOf(const std::string& name) {
    if (int n = numberOf(name)) return n;
    uint32_t h = 2166136261u;
    for (unsigned char c : name) h = (h ^ c) * 16777619u;
    return (int)(1000000000u + h % 1000000000u);
}

std::string stamp(int64_t unixTime) {
    std::time_t t = (std::time_t)unixTime;
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char b[32];
    std::strftime(b, sizeof b, "%Y-%m-%d_%H-%M-%S", &tm);
    return b;
}

std::string freeName(const std::string& dir, const std::string& game, int64_t savedAt, const std::vector<std::string>& taken) {
    // the game's key in front, as the download's name has it
    const std::string base = (game.empty() ? "rikn" : game) + "-state-" + stamp(savedAt > 0 ? savedAt : (int64_t)std::time(nullptr));
    std::error_code ec;
    for (int k = 1;; k++) {
        const std::string n = base + (k == 1 ? std::string() : "_" + std::to_string(k)) + ".zip";
        if (std::find(taken.begin(), taken.end(), n) != taken.end()) continue;
        if (!dir.empty() && fs::exists(hostFsPath(dir) / hostFsPath(n), ec)) continue;
        return n;
    }
}

std::vector<Slot> list(const std::string& dir) {
    std::vector<Slot> out;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(hostFsPath(dir), ec)) {
        const std::string name = hostPathText(e.path().filename());
        if (!zipNamed(name) || !e.is_regular_file(ec)) continue;
        Slot s;
        s.id = idOf(name);
        s.name = name;
        s.path = hostPathText(e.path());
        std::string zip;
        if (!savezip::readFile(s.path, zip, savezip::kMaxTotal)) continue;
        // the json and the stream checked as a load's first step does, any game (the folder is the game's)
        engine::state::File f;
        engine::state::Refusal why;
        if (!engine::state::readZip(zip, std::string(), f, why)) continue;
        s.game = f.meta.game;
        s.scene = f.meta.scene;
        s.release = f.meta.release;
        s.savedAt = f.meta.savedAt;
        s.size = zip.size();
        s.thumb = f.thumb;
        out.push_back(std::move(s));
    }
    std::sort(out.begin(), out.end(), [](const Slot& a, const Slot& b) { return a.savedAt != b.savedAt ? a.savedAt > b.savedAt : a.name > b.name; });
    return out;
}

bool put(const std::string& dir, const std::string& zip, Slot& out, std::string& why) {
    engine::state::File f;
    engine::state::Refusal r;
    if (!engine::state::readZip(zip, std::string(), f, r)) {
        why = r.text;
        return false;
    }
    std::error_code ec;
    fs::create_directories(hostFsPath(dir), ec);
    const std::string name = freeName(dir, f.meta.game, f.meta.savedAt);
    const fs::path p = hostFsPath(dir) / hostFsPath(name);
    if (!savezip::writeFile(hostPathText(p), zip)) {
        why = "could not write the state";
        return false;
    }
    out = Slot();
    out.id = idOf(name);
    out.name = name;
    out.path = hostPathText(p);
    out.game = f.meta.game;
    out.scene = f.meta.scene;
    out.release = f.meta.release;
    out.savedAt = f.meta.savedAt;
    out.size = zip.size();
    out.thumb = f.thumb;
    return true;
}

std::vector<savezip::File> files(const std::string& dir) {
    std::vector<Slot> l = list(dir);
    std::reverse(l.begin(), l.end());
    std::vector<savezip::File> out;
    std::vector<std::string> taken;
    for (const Slot& s : l) {
        savezip::File f;
        if (!zipOf(s, f.data)) continue;
        // its game's and saved time's name, a numbered or bare dated one of before too (the zip's names are unique
        // among themselves); the file in the folder keeps its own name
        f.path = freeName(std::string(), s.game, s.savedAt, taken);
        taken.push_back(f.path);
        f.date = (std::time_t)s.savedAt;
        out.push_back(std::move(f));
    }
    return out;
}

bool replaceAll(const std::string& dir, const std::vector<savezip::File>& in, std::string& why) {
    for (const savezip::File& f : in)
        if (!zipNamed(f.path)) {
            why = "not a state's name: \"" + f.path + "\"";
            return false;
        }
    // the old slots read first: they come back when the new ones cannot be written
    std::vector<std::pair<std::string, std::string>> old;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(hostFsPath(dir), ec)) {
        const std::string name = hostPathText(e.path().filename());
        if (!zipNamed(name) || !e.is_regular_file(ec)) continue;
        std::string z;
        if (!savezip::readFile(hostPathText(e.path()), z, savezip::kMaxTotal)) {
            why = "could not read the states";
            return false;
        }
        old.push_back({name, std::move(z)});
    }
    fs::create_directories(hostFsPath(dir), ec);
    for (auto& [name, z] : old) fs::remove(hostFsPath(dir) / hostFsPath(name), ec);
    for (const savezip::File& f : in)
        if (!savezip::writeFile(hostPathText(hostFsPath(dir) / hostFsPath(f.path)), f.data)) {
            for (const savezip::File& g : in) fs::remove(hostFsPath(dir) / hostFsPath(g.path), ec);
            for (auto& [name, z] : old) savezip::writeFile(hostPathText(hostFsPath(dir) / hostFsPath(name)), z);
            why = "could not write the states";
            return false;
        }
    return true;
}

bool zipOf(const Slot& s, std::string& zip) { return savezip::readFile(s.path, zip, savezip::kMaxTotal); }

bool remove(const Slot& s) {
    std::error_code ec;
    return fs::remove(hostFsPath(s.path), ec);
}

std::string tasDir(const Game& g, const std::string& saveDir) {
    std::filesystem::path states = hostFsPath(dirBeside(g, saveDir));
    if (states.filename().empty()) states = states.parent_path();
    std::filesystem::path dir = states.parent_path() / ("tas-" + g.key);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return hostPathText(dir);
}

std::string dirBeside(const Game& g, const std::string& saveDir) {
    if (saveDir.empty()) return desktopStateDir(g);
    // the save folder's text with its last name replaced, in the separator that text uses, as prefDir
    // (tilemenu.cpp) and desktopStateDir build theirs: "<root>/save/" gives "<root>/states-rikn/" and a windows
    // pref path's backslashed one keeps its backslashes. fs::path's operator/ put a backslash after the
    // "/"-built root on windows, a mixed path
#ifdef _WIN32
    const std::string seps = "/\\";
#else
    const std::string seps = "/";
#endif
    std::string s = saveDir;
    // "dir/" names dir itself
    while (s.size() > 1 && seps.find(s.back()) != std::string::npos) s.pop_back();
    const size_t at = s.find_last_of(seps);
    if (at == std::string::npos) return stateFolderName(g) + "/";
    const char sep = s[at];
    return s.substr(0, at + 1) + stateFolderName(g) + sep;
}

std::string line(const std::string& scene, int64_t savedAt) {
    // web/saves.js semStateLine: no date for a state of no time
    const std::string when = savedAt > 0 ? dropzip::dateOf(savedAt) : std::string();
    // " - " between them, not the page's middle dot
    return (scene.empty() ? "?" : scene) + (when.empty() ? "" : " - " + when);
}

std::string whyText(const std::string& engineWhy) {
    std::string t = engineWhy.substr(0, engineWhy.find('\n'));
    const std::string head = "not yet serialized: ";
    if (t.rfind(head, 0) == 0) return "this part of the game cannot be saved yet (" + t.substr(head.size()) + ")";
    return t;
}

std::string sizeText(size_t n) {
    char b[32];
    if (n < 1048576) std::snprintf(b, sizeof b, "%d kB", std::max(1, (int)((n + 512) / 1024)));
    else std::snprintf(b, sizeof b, "%.1f MB", (double)n / 1048576.0);
    return b;
}

std::string zipName(std::time_t t, const std::string& game) { return (game.empty() ? "rikn" : game) + "-state-" + stamp((int64_t)t) + ".zip"; }

formats::Bitmap picture(const std::string& thumbWebp) {
    if (thumbWebp.empty()) return {};
    formats::Bitmap full = webpPicture(thumbWebp);
    if (full.px.empty()) return {};
    return scaledPicture(full, kPicW, kPicH);
}

}
