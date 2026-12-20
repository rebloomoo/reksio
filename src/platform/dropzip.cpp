#include "platform/dropzip.h"

#include "engine/state/container.h"
#include "platform/datamenu.h"
#include "platform/isofs.h"
#include "platform/tilemenu.h"

#include <algorithm>
#include <cstdio>
#include <ctime>

namespace bloomoo::platform::dropzip {

static const char* const kNotOurs = "not a bloomoo save or state zip";

bool looksLikeZip(const std::string& head) {
    return head.size() >= 4 && head[0] == 'P' && head[1] == 'K' && ((head[2] == 3 && head[3] == 4) || (head[2] == 5 && head[3] == 6));
}

Found classify(const std::string& buf, const std::vector<std::string>& known) {
    Found f;
    std::vector<savezip::Entry> e;
    std::string why;
    if (buf.size() > savezip::kMaxTotal || !savezip::readZip(buf, e, why)) {
        f.why = kNotOurs;
        return f;
    }
    if (savezip::isDataZip(e)) {
        f.kind = Kind::AllData;
        if (!savezip::readData(buf, std::string(), known, f.data, why)) f.why = why;
        return f;
    }
    if (savezip::isStateZip(e)) {
        engine::state::File st;
        engine::state::Refusal r;
        // the game and the release are the decision's (decide): read here as any game's
        engine::state::readZip(buf, std::string(), st, r);
        f.kind = r.kind == engine::state::Refusal::OldImage ? Kind::OldImage : Kind::State;
        f.why = r.text;
        f.game = st.meta.game;
        f.scene = st.meta.scene;
        f.release = st.meta.release;
        f.savedAt = st.meta.savedAt;
        if (f.kind == Kind::State) f.zip = buf;
        return f;
    }
    if (savezip::isGameZip(e)) {
        f.kind = Kind::GameSaves;
        f.game = savezip::markedGame(e);
        f.oldRikn = savezip::isOldRiknZip(e);
        savezip::saveFiles(e, f.files, why);
        f.play = savezip::playOf(e);
        f.states = savezip::statesOf(e, "");
        return f;
    }
    std::vector<std::string> names;
    for (const savezip::Entry& x : e)
        if (!x.dir) names.push_back(x.name);
    if (isGameData(names)) {
        f.kind = Kind::GameData;
        return f;
    }
    f.why = kNotOurs;
    return f;
}

static std::string lowerOf(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return s;
}

bool isGameData(const std::vector<std::string>& names) {
    bool game = false;
    for (const std::string& n : names) {
        std::string l = lowerOf(n);
        std::replace(l.begin(), l.end(), '\\', '/');
        const size_t slash = l.rfind('/');
        const std::string base = slash == std::string::npos ? l : l.substr(slash + 1);
        const size_t depth = (size_t)std::count(l.begin(), l.end(), '/');
        // a saves zip, a state, all data: their marks at the top or in the one folder around them
        if (depth <= 1 && (base == ".bloomoo-game" || base == "bloomoo-data.json" || base == "state.json")) return false;
        if (savezip::junk(n)) continue;
        if (l == "dane/application.def" || (l.size() > 21 && l.compare(l.size() - 21, 21, "/dane/application.def") == 0)) game = true;
        if (base == "bloomoodll.dll" || base == "dpiklib.dll" ||
            (base.rfind("piklib", 0) == 0 && base.size() > 10 && base.compare(base.size() - 4, 4, ".dll") == 0))
            game = true;
        if (base.size() > 4 && base.compare(base.size() - 4, 4, ".ann") == 0) game = true;
    }
    return game;
}

bool isGameDataFile(const std::string& path) {
    std::string why;
    auto src = iso::openFile(path, why);
    if (!src) return false;
    std::string head(4, '\0');
    if (src->size() < 4 || !src->readAt(0, head.data(), 4) || !looksLikeZip(head)) return false;
    std::vector<std::string> names;
    if (!iso::zipNames(*src, names, why)) {
        std::fprintf(stderr, "drop: %s: %s\n", path.c_str(), why.c_str());
        return false;
    }
    return isGameData(names);
}

std::string dateOf(int64_t savedAt) {
    if (savedAt <= 0) return {};
    std::time_t t = (std::time_t)savedAt;
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char b[32];
    std::strftime(b, sizeof b, "%Y-%m-%d %H:%M", &tm);
    return b;
}

std::string releaseText(const std::string& release) {
    if (release.empty()) return "any";
    if (release == "packed") return "packed game";
    if (release.rfind("disc-", 0) == 0) return discLabel(release.substr(5));
    return release;
}

static std::string count(size_t n, const char* one, const char* many) { return std::to_string(n) + " " + (n == 1 ? one : many); }

std::vector<std::string> wrap(const std::string& text, size_t width) {
    std::vector<std::string> out;
    std::string line;
    size_t i = 0;
    while (i < text.size()) {
        size_t j = text.find(' ', i);
        if (j == std::string::npos) j = text.size();
        std::string word = text.substr(i, j - i);
        if (!line.empty() && line.size() + 1 + word.size() > width) {
            out.push_back(line);
            line.clear();
        }
        line += (line.empty() ? "" : " ") + word;
        i = j + 1;
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

const char* const kReplacedTitle = "saves replaced";

std::vector<ModalRow> replacedRows(std::function<std::string()> text) { return {{"saves", std::move(text), nullptr}}; }

std::string countText(size_t saves, long states) {
    return count(saves, "save", "saves") + (states < 0 ? std::string() : ", " + count((size_t)states, "state", "states"));
}
// the games as the launcher lists them (launcherEntries); a key
// it does not know after them, by name
int gameRank(const std::string& key) {
    const auto& rows = launcherEntries();
    for (size_t i = 0; i < rows.size(); i++)
        if (key == rows[i].game) return (int)i;
    return (int)rows.size();
}

std::vector<std::string> inGameOrder(const std::map<std::string, std::vector<savezip::File>>& games) {
    std::vector<std::string> keys;
    for (auto& [k, l] : games) keys.push_back(k);
    std::stable_sort(keys.begin(), keys.end(), [](const std::string& a, const std::string& b) { return gameRank(a) < gameRank(b); });
    return keys;
}

std::string loadedText(size_t files, long states) {
    return "loaded " + count(files, "file", "files") + (states < 0 ? std::string() : ", " + count((size_t)states, "state", "states"));
}

Found forButton(Found f, const Where& w) {
    if (w.mode != Where::GameLoad || f.kind != Kind::AllData || !f.why.empty()) return f;
    // that game's part of all data, as its own load takes it (savezip kGameLoadTakesAllData)
    Found g;
    g.kind = Kind::GameSaves;
    g.game = w.forGame;
    auto it = f.data.games.find(w.forGame);
    if (it == f.data.games.end() || it->second.empty()) {
        g.kind = Kind::NotOurs;
        g.why = "that zip has no saves of this game.";
        return g;
    }
    g.files = it->second;
    if (auto st = f.data.states.find(w.forGame); st != f.data.states.end()) g.states = {true, st->second};
    return g;
}

std::vector<ModalRow> askRows(const Ask& a, std::function<void()> yes, std::function<void()> cancel, int* yesRow) {
    std::vector<ModalRow> r;
    for (auto& [label, value] : a.lines) r.push_back({label, [v = value] { return v; }, nullptr});
    // light red, as the close button's x (gamepicker.cpp Modal::draw)
    const uint16_t red = (uint16_t)((0xff >> 3) << 11 | (0x80 >> 2) << 5 | 0x80 >> 3);
    bool first = true;
    for (auto& l : wrap(a.note, 46)) {
        r.push_back({first ? "why" : "", [l] { return l; }, nullptr, red});
        first = false;
    }
    if (yesRow) *yesRow = -1;
    if (!a.yes.empty() && a.act != Act::None) {
        if (yesRow) *yesRow = (int)r.size();
        r.push_back({a.yes, [y = a.yes] { return y; }, std::move(yes)});
    }
    r.push_back({a.act == Act::None ? "close" : "cancel", [n = std::string(a.act == Act::None ? "close" : "cancel")] { return n; }, std::move(cancel)});
    return r;
}

Ask decide(const Found& f, const Where& w) {
    Ask a;
    auto has = [&](const std::string& g) { return std::find(w.built.begin(), w.built.end(), g) != w.built.end(); };
    auto refuse = [&](const std::string& why) {
        a.act = Act::None;
        a.yes.clear();
        a.note = why;
        return a;
    };
    // a button's file: what that button takes only, refused in its own load's words (savezip readGame, readData)
    if (w.mode == Where::GameLoad) {
        if (f.kind == Kind::State || f.kind == Kind::OldImage) {
            a.title = "load save";
            return refuse("that is a state: hold \"Load state\" to load it.");
        }
        if (f.kind == Kind::NotOurs || f.kind == Kind::GameData) {
            a.title = "load save";
            return refuse(f.why.empty() || f.kind == Kind::GameData ? kNotOurs : f.why);
        }
        if (f.kind == Kind::GameSaves && f.game != w.forGame) {
            a.title = "replace " + f.game + "'s saves?";
            return refuse("that is a save of another game.");
        }
    }
    if (w.mode == Where::DataLoad && (f.kind == Kind::State || f.kind == Kind::OldImage || f.kind == Kind::NotOurs || f.kind == Kind::GameData)) {
        a.title = "load all data";
        return refuse("that is not an all-data save: its manifest is missing.");
    }
    switch (f.kind) {
    case Kind::NotOurs:
        a.title = "dropped file";
        return refuse(kNotOurs);
    case Kind::OldImage:
        a.title = "save state";
        a.lines.push_back({"kind", "old image state"});
        return refuse(f.why);
    case Kind::State: {
        a.title = w.inGame ? "load this state?" : "start from this state?";
        a.lines.push_back({"kind", "save state"});
        a.lines.push_back({"game", f.game.empty() ? "?" : f.game});
        a.lines.push_back({"release", releaseText(f.release)});
        a.lines.push_back({"saved", f.savedAt > 0 ? dateOf(f.savedAt) : "-"});
        a.lines.push_back({"scene", f.scene.empty() ? "-" : f.scene});
        if (!f.why.empty()) return refuse(f.why);
        if (w.inGame && f.game != w.game) return refuse("this is a state of another game (" + f.game + ")");
        if (!w.inGame && !has(f.game)) return refuse("this build has no game " + f.game);
        engine::state::Refusal r;
        if (!engine::state::checkRelease(f.release, w.release, r)) return refuse(r.text);
        a.lines.push_back({"replaces", w.inGame ? "the running game" : "starts " + f.game + " from it"});
        a.act = w.inGame ? Act::LoadState : Act::StartState;
        a.game = f.game;
        a.yes = "load";
        return a;
    }
    case Kind::GameSaves: {
        // an old rikn zip by its own name, as the game's title has it
        const std::string who = f.oldRikn ? "RiKN" : f.game;
        a.title = "replace " + who + "'s saves?";
        a.lines.push_back({"kind", f.oldRikn ? "RiKN saves" : "game saves"});
        a.lines.push_back({"game", f.game});
        // its saves and, when the zip has them, its state slots (a zip of before: no states said)
        a.lines.push_back({"files", countText(f.files.size(), f.states.has ? (long)f.states.files.size() : -1)});
        if (!has(f.game)) return refuse("that is a save of a game this build does not have.");
        // over a game: its own saves only, as its "load save" takes them
        if (w.inGame && f.game != w.game) return refuse("that is a save of another game.");
        a.lines.push_back({"replaces", DataMenu::onlyText(who)});
        if (w.inGame) a.lines.push_back({"then", "the game starts again"});
        a.act = Act::ReplaceGame;
        a.game = f.game;
        a.yes = "import";
        return a;
    }
    case Kind::GameData:
        // a game's data opens from the launcher's pane (gamepicker.cpp discChosen); over a game it would end the run
        // unasked and the desktop's game has no way back to the launcher: refused, saying where it goes
        a.title = "game data";
        a.lines.push_back({"kind", "game data"});
        if (w.inGame) return refuse("a game's data opens in the launcher: leave the game, then drop the zip there.");
        a.act = Act::OpenDisc;
        a.yes = "open";
        return a;
    case Kind::AllData: {
        a.title = "load all data?";
        a.lines.push_back({"kind", "all data"});
        if (!f.why.empty()) return refuse(f.why);
        // each game's saves and state slots (no states said for a game
        // the zip has none of); the discs' go with the load, no line of their own
        for (const std::string& k : inGameOrder(f.data.games)) {
            const auto& l = f.data.games.at(k);
            auto st = f.data.states.find(k);
            a.lines.push_back({k, countText(l.size(), st == f.data.states.end() ? -1 : (long)st->second.size())});
        }
        a.lines.push_back({"replaces", "all saves, settings, play records"});
        if (w.inGame) a.lines.push_back({"then", "the game starts again"});
        a.act = Act::LoadAll;
        a.yes = "load";
        return a;
    }
    }
    return a;
}

}
